/* SPDX-License-Identifier: MPL-2.0 */
/* FM 엔진 시험: 주파수, FFT 측파대, 변조 지수, 엔벨로프 시간, 알고리즘, 피드백, 동시 발음, 클리핑, 블록 시간. */
#define _POSIX_C_SOURCE 199309L
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "t.h"
#include "fm_engine.h"

#define M_PI 3.14159265358979323846
#define NFFT 16384
#define FS 44100.0

/* ---- 도구 ---- */
static void fft(double *re, double *im, int n)
{
    int i, j = 0, k;
    for (i = 1; i < n; i++) {
        int bit = n >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j) {
            double t = re[i]; re[i] = re[j]; re[j] = t;
            t = im[i]; im[i] = im[j]; im[j] = t;
        }
    }
    for (k = 2; k <= n; k <<= 1) {
        double a = -2.0 * M_PI / k;
        for (i = 0; i < n; i += k)
            for (j = 0; j < k / 2; j++) {
                double wr = cos(a * j), wi = sin(a * j);
                double xr = re[i + j + k / 2] * wr - im[i + j + k / 2] * wi;
                double xi = re[i + j + k / 2] * wi + im[i + j + k / 2] * wr;
                re[i + j + k / 2] = re[i + j] - xr;
                im[i + j + k / 2] = im[i + j] - xi;
                re[i + j] += xr;
                im[i + j] += xi;
            }
    }
}

static double spec[NFFT / 2];            /* 파워 스펙트럼(한 변) */
static double total_power;
static void analyze(const double *x)
{
    static double re[NFFT], im[NFFT];
    int i;
    for (i = 0; i < NFFT; i++) {
        re[i] = x[i] * (0.5 - 0.5 * cos(2.0 * M_PI * i / NFFT));
        im[i] = 0;
    }
    fft(re, im, NFFT);
    total_power = 0;
    for (i = 0; i < NFFT / 2; i++) {
        spec[i] = re[i] * re[i] + im[i] * im[i];
        total_power += spec[i];
    }
}
static double hz2bin(double f) { return f * NFFT / FS; }
static double lobe_power(double f)       /* f 주위 +-8칸의 힘(창의 옆 봉우리까지 모아, 위치가 어긋나도 거의 일정) */
{
    int c = (int)floor(hz2bin(f) + 0.5), i;
    double p = 0;
    for (i = c - 8; i <= c + 8; i++)
        if (i >= 0 && i < NFFT / 2)
            p += spec[i];
    return p;
}
static double peak_freq(void)            /* 가장 센 봉우리의 주파수(포물선 보간) */
{
    int i, m = 1;
    double a, b, c, d;
    for (i = 1; i < NFFT / 2 - 1; i++)
        if (spec[i] > spec[m])
            m = i;
    a = log(spec[m - 1] + 1e-30);
    b = log(spec[m] + 1e-30);
    c = log(spec[m + 1] + 1e-30);
    d = 0.5 * (a - c) / (a - 2 * b + c);
    return (m + d) * FS / NFFT;
}
static double db(double ratio) { return 10.0 * log10(ratio + 1e-30); }

static fm_engine_t E;
static void render_mono(const fm_patch_t *p, int note, int vel, double *x, int n, int warm)
{
    int32_t buf[2 * 256];
    int done = 0, w = warm;
    fm_engine_init(&E);
    fm_set_patch(&E, p);
    fm_note_on(&E, (uint8_t)note, (uint8_t)vel);
    while (w > 0) {
        int m = w > 256 ? 256 : w;
        fm_render(&E, buf, (uint32_t)m);
        w -= m;
    }
    while (done < n) {
        int m = n - done > 256 ? 256 : n - done, i;
        fm_render(&E, buf, (uint32_t)m);
        for (i = 0; i < m; i++)
            x[done + i] = (double)buf[2 * i] / 8388608.0;
        done += m;
    }
}

/* 소리 하나가 안 끊기고 나는 기본 패치: 오퍼레이터 1(비율 r1)만 반송파(알고리즘 32) */
static void pure(fm_patch_t *p, int ratio_x100)
{
    int i;
    fm_patch_init(p);
    p->algo = 31;
    for (i = 0; i < 6; i++) {
        p->op[i].ratio_x100 = 100;
        p->op[i].level = 0;
        p->op[i].vel_sens = 0;
        p->op[i].eg = (fm_eg_t){{99, 99, 99, 99}, {99, 99, 99, 0}};
    }
    p->op[0].level = 99;
    p->op[0].ratio_x100 = (uint16_t)ratio_x100;
}
/* 오퍼레이터 2 가 오퍼레이터 1 을 변조하는 두 오퍼레이터 패치(알고리즘 1) */
static void pair(fm_patch_t *p, int c_x100, int m_x100, int mod_level)
{
    pure(p, c_x100);
    p->algo = 0;
    p->op[1].ratio_x100 = (uint16_t)m_x100;
    p->op[1].level = (uint8_t)mod_level;
}

static double x[NFFT];

/* ---- 시험 ---- */
static void test_algorithms(void)
{
    /* DX7 알고리즘 도표의 반송파 수(출력으로 나가는 오퍼레이터 수) */
    static const uint8_t NCAR[32] = {2, 2, 2, 2, 3, 3, 2, 2, 2, 2, 2, 2, 2, 2, 2, 1, 1, 1, 3, 3, 4, 4, 4, 5, 5, 3, 3, 3, 4, 4, 5, 6};
    int a, k;
    for (a = 0; a < 32; a++) {
        int n = 0;
        for (k = 0; k < 6; k++)
            n += (fm_alg_carriers(a) >> k) & 1;
        if (n != NCAR[a])
            printf("알고리즘 %d: 반송파 %d개(기대 %d)\n", a + 1, n, NCAR[a]);
        CHECK_EQ(n, NCAR[a]);
        CHECK(fm_alg_carriers(a) & 1);                 /* 오퍼레이터 1 은 항상 소리로 나간다 */
    }
    /* 알고리즘 1: 6->5->4->3(반송), 2->1(반송), 6 에 피드백 */
    CHECK_EQ(fm_alg_carriers(0), 0x05);
    CHECK_EQ(fm_alg_sources(0, 0), 0x02);
    CHECK_EQ(fm_alg_sources(0, 2), 0x08);
    CHECK_EQ(fm_alg_sources(0, 5), 0x00);
    CHECK_EQ(fm_alg_feedback_op(0), 5);
    /* 알고리즘 32: 여섯 개가 모두 반송파, 변조 없음 */
    CHECK_EQ(fm_alg_carriers(31), 0x3F);
    for (k = 0; k < 6; k++)
        CHECK_EQ(fm_alg_sources(31, k), 0);
    /* 알고리즘 5: 6->5(반송), 4->3(반송), 2->1(반송) */
    CHECK_EQ(fm_alg_carriers(4), 0x15);
}

static void test_pure_frequency(void)
{
    static const int notes[] = {45, 57, 69, 81, 93};
    static const int ratios[] = {100, 200, 50, 300, 150};
    int i, r;
    double worst = 0;
    fm_patch_t p;
    for (r = 0; r < 5; r++)
        for (i = 0; i < 5; i++) {
            double want = 440.0 * pow(2.0, (notes[i] - 69) / 12.0) * ratios[r] / 100.0, got, err;
            if (want > 9000.0)
                continue;
            pure(&p, ratios[r]);
            render_mono(&p, notes[i], 100, x, NFFT, 2048);
            analyze(x);
            got = peak_freq();
            err = fabs(got - want) / want * 100.0;
            if (err > worst)
                worst = err;
            CHECK(err < 0.5);
        }
    printf("사인 반송파 주파수 오차 최대 %.4f %% (기준 0.5 %%)\n", worst);
    CHECK(worst < 0.1);
}

static void test_pure_purity(void)       /* 군더더기 소리(왜곡)가 낮은지 */
{
    fm_patch_t p;
    double sig, rest;
    pure(&p, 100);
    render_mono(&p, 69, 100, x, NFFT, 2048);
    analyze(x);
    sig = lobe_power(440.0);
    rest = total_power - sig;
    printf("사인파 순도: 기본음 대비 나머지 %.1f dB\n", db(rest / sig));
    CHECK(db(rest / sig) < -60.0);
}

static void test_sidebands(void)
{
    fm_patch_t p;
    int k;
    /* 반송파 440 Hz(비율 1), 변조파 660 Hz(비율 1.5): 440 + k*660 의 거울상까지 */
    pair(&p, 100, 150, 70);              /* 지수 약 1.02 rad */
    render_mono(&p, 69, 127, x, NFFT, 2048);
    analyze(x);
    {
        double c = lobe_power(440.0), s1 = lobe_power(1100.0), sm1 = lobe_power(220.0);
        double j0 = 0.7567, j1 = 0.4463;                /* 베셀 J0, J1 (지수 1.02) */
        printf("측파대: 1100 Hz / 반송파 = %.1f dB (이론 %.1f), 220 Hz = %.1f dB\n", db(s1 / c), db((j1 * j1) / (j0 * j0)),
               db(sm1 / c));
        CHECK_NEAR(db(s1 / c), db((j1 * j1) / (j0 * j0)), 1.0);
        CHECK_NEAR(db(sm1 / c), db((j1 * j1) / (j0 * j0)), 1.0);   /* 거울상: 440 - 660 = -220 -> 220 */
        CHECK(db(lobe_power(660.0) / c) < -50.0);       /* 격자 밖(변조파 자신)에는 없다 */
        CHECK(db(lobe_power(770.0) / c) < -50.0);
        CHECK_NEAR(db(lobe_power(880.0) / c), db(0.1187 * 0.1187 / (j0 * j0)), 1.5);   /* k=-2 의 거울상(J2) */
    }
    /* 더 센 변조: 모든 측파대 f ± k·r·f 가 격자 위에 나타난다 */
    pair(&p, 100, 150, 79);              /* 지수 약 2.2 rad */
    render_mono(&p, 69, 127, x, NFFT, 2048);
    analyze(x);
    {
        double top = 0;
        for (k = -1; k <= 3; k++) {
            double pw = lobe_power(fabs(440.0 + k * 660.0));
            if (pw > top)
                top = pw;
        }
        for (k = -1; k <= 3; k++)
            CHECK(db(lobe_power(fabs(440.0 + k * 660.0)) / top) > -28.0);
        CHECK(db(lobe_power(550.0) / top) < -50.0);
        CHECK(db(lobe_power(990.0) / top) < -50.0);
    }
}

static void test_index_energy(void)
{
    static const int lv[] = {40, 50, 60, 70, 79};
    fm_patch_t p;
    double prev = -1, frac[5];
    int i;
    for (i = 0; i < 5; i++) {
        double c;
        pair(&p, 100, 100, lv[i]);
        render_mono(&p, 69, 127, x, NFFT, 2048);
        analyze(x);
        c = lobe_power(440.0);
        frac[i] = 1.0 - c / total_power;           /* 반송파 밖 에너지 비율 = 고조파 에너지 */
        CHECK(frac[i] > prev);
        prev = frac[i];
    }
    printf("변조 레벨 40/50/60/70/79 의 고조파 에너지 비율: %.4f %.4f %.4f %.4f %.4f\n", frac[0], frac[1], frac[2], frac[3], frac[4]);
    CHECK_NEAR(frac[0], 0.0014, 0.0004);          /* 지수 0.075 rad: J1^2 = (b/2)^2 */
    CHECK(frac[4] > 0.5);
}

static void test_feedback(void)
{
    fm_patch_t p;
    double f0, f7, prev;
    int fb;
    pure(&p, 100);
    p.op[0].level = 0;
    p.op[5].level = 99;                    /* 알고리즘 32 에서 피드백이 걸린 것은 오퍼레이터 6 */
    p.feedback = 0;
    render_mono(&p, 69, 100, x, NFFT, 2048);
    analyze(x);
    f0 = 1.0 - lobe_power(440.0) / total_power;
    p.feedback = 7;
    render_mono(&p, 69, 100, x, NFFT, 2048);
    analyze(x);
    f7 = 1.0 - lobe_power(440.0) / total_power;
    printf("피드백 0 / 7 의 고조파 에너지 비율: %.5f / %.3f\n", f0, f7);
    CHECK(f0 < 0.001);
    CHECK(f7 > 0.1);
    prev = f0;                             /* 피드백이 올라갈수록 늘어난다 */
    for (fb = 1; fb <= 7; fb++) {
        p.feedback = (uint8_t)fb;
        render_mono(&p, 69, 100, x, NFFT, 2048);
        analyze(x);
        f7 = 1.0 - lobe_power(440.0) / total_power;
        CHECK(f7 >= prev);
        prev = f7;
    }
}

/* 64 표본 창의 평균 진폭 */
#define WIN 64
static double env_at(const double *y, int win_index)
{
    double s = 0;
    int i;
    for (i = 0; i < WIN; i++)
        s += y[win_index * WIN + i] * y[win_index * WIN + i];
    return sqrt(s / WIN);
}

static void render_note(fm_patch_t *p, double secs_on, double secs_total, double *y, int *n)
{
    int32_t buf[2 * 128];
    int total = (int)(secs_total * FS), on = (int)(secs_on * FS), done = 0;
    fm_engine_init(&E);
    fm_set_patch(&E, p);
    fm_note_on(&E, 69, 127);
    while (done < total) {
        int m = 128, i;
        if (done < on && on - done < m)
            m = on - done;
        if (done == on)
            fm_note_off(&E, 69);
        fm_render(&E, buf, (uint32_t)m);
        for (i = 0; i < m; i++)
            y[done + i] = (double)buf[2 * i] / 8388608.0;
        done += m;
    }
    *n = total;
}

static double time_to_cross(const double *y, int from_win, int nwin, double target, int rising)
{
    int w;
    for (w = from_win; w < nwin; w++) {
        double v = env_at(y, w);
        if (rising ? v >= target : v <= target)
            return (w + 0.5) * WIN / FS;
    }
    return -1.0;
}

static void test_envelope(void)
{
    static double y[44100 * 3];
    fm_patch_t p;
    int n, nwin, w;
    double peak, t, want;
    /* 속도표 자체: R 이 8 오르면 두 배 빠르다 */
    CHECK_NEAR(fm_rate_speed(58) / fm_rate_speed(50), 2.0, 0.01);
    /* 어택: L4=0 에서 L1=99 로, R1=60. 레벨 91(진폭 절반)에 닿는 시간 */
    pure(&p, 100);
    p.op[0].eg = (fm_eg_t){{60, 99, 99, 99}, {99, 99, 99, 0}};
    render_note(&p, 2.5, 2.9, y, &n);
    nwin = n / WIN;
    peak = 0;
    for (w = nwin / 2; w < nwin / 2 + 50; w++)
        if (env_at(y, w) > peak)
            peak = env_at(y, w);
    t = time_to_cross(y, 0, nwin, peak * 0.5, 1);
    want = 91.0 / (double)fm_rate_speed(60);
    printf("어택 R1=60: 측정 %.1f ms, 기대 %.1f ms\n", t * 1000, want * 1000);
    CHECK_NEAR(t, want, want * 0.05 + 0.003);
    /* 감쇠: R1=99 로 99 까지 올라간 뒤 L2=40 을 향해 R2=50. 레벨 70(진폭 2^(-29/8))에 닿는 시간 */
    pure(&p, 100);
    p.op[0].eg = (fm_eg_t){{99, 50, 99, 99}, {99, 40, 40, 0}};
    render_note(&p, 2.8, 2.9, y, &n);
    nwin = n / WIN;
    peak = 0;
    for (w = 0; w < 40; w++)
        if (env_at(y, w) > peak)
            peak = env_at(y, w);
    {
        int pw = 0;                                 /* 꼭대기 창부터 찾는다(어택 중에는 아직 작다) */
        for (w = 0; w < 40; w++)
            if (env_at(y, w) >= peak * 0.999)
                pw = w;
        t = time_to_cross(y, pw, nwin, peak * pow(2.0, -29.0 / 8.0), 0);
    }
    want = 99.0 / (double)fm_rate_speed(99) + 29.0 / (double)fm_rate_speed(50);
    printf("감쇠 R2=50: 측정 %.1f ms, 기대 %.1f ms\n", t * 1000, want * 1000);
    CHECK_NEAR(t, want, want * 0.05 + 0.004);
    /* 놓기: 유지 레벨 80 에서 키를 떼면 R4=55 로 L4=0 을 향한다. 레벨 40 = 유지 진폭의 2^-5 */
    pure(&p, 100);
    p.op[0].eg = (fm_eg_t){{99, 99, 99, 55}, {80, 80, 80, 0}};
    render_note(&p, 0.5, 2.0, y, &n);
    nwin = n / WIN;
    {
        double sus = env_at(y, (int)(0.4 * FS / WIN));
        int off_win = (int)(0.5 * FS / WIN);
        t = time_to_cross(y, off_win, nwin, sus * pow(2.0, -5.0), 0) - 0.5;
        want = 40.0 / (double)fm_rate_speed(55);
        printf("놓기 R4=55: 측정 %.1f ms, 기대 %.1f ms\n", t * 1000, want * 1000);
        CHECK_NEAR(t, want, want * 0.05 + 0.004);
    }
}

static void test_velocity(void)
{
    fm_patch_t p;
    double hi, lo, lo0, hi0;
    pure(&p, 100);
    p.op[0].vel_sens = 7;
    render_mono(&p, 69, 127, x, 4096, 1024);
    hi = env_at(x, 10);
    render_mono(&p, 69, 32, x, 4096, 1024);
    lo = env_at(x, 10);
    CHECK(lo < hi * 0.5);
    p.op[0].vel_sens = 0;
    render_mono(&p, 69, 127, x, 4096, 1024);
    hi0 = env_at(x, 10);
    render_mono(&p, 69, 32, x, 4096, 1024);
    lo0 = env_at(x, 10);
    CHECK_NEAR(lo0 / hi0, 1.0, 0.01);
    printf("건반 세기: 민감도 7 에서 32/127 = %.2f, 민감도 0 에서 %.2f\n", lo / hi, lo0 / hi0);
}

static void test_voices_and_clipping(void)
{
    fm_patch_t p;
    int32_t buf[2 * 128];
    int i, k, peak = 0, run = 0, maxrun = 0;
    pure(&p, 100);
    for (k = 0; k < 6; k++) {
        p.op[k].level = 99;
        p.op[k].ratio_x100 = (uint16_t)(100 * (k + 1));
    }
    fm_engine_init(&E);
    fm_set_patch(&E, &p);
    for (k = 0; k < FM_NVOICE; k++)
        fm_note_on(&E, (uint8_t)(48 + 4 * k), 127);
    CHECK_EQ(fm_active_voices(&E), FM_NVOICE);
    for (i = 0; i < 400; i++) {
        int j;
        fm_render(&E, buf, 128);
        for (j = 0; j < 256; j++) {
            int a = abs(buf[j]);
            if (a > peak)
                peak = a;
            if (a >= 8388607) {
                if (++run > maxrun)
                    maxrun = run;
            } else {
                run = 0;
            }
        }
    }
    printf("여덟 소리·반송파 여섯 개씩·최대 세기: 최대값 %d (%.3f FS), 천장에 붙은 연속 표본 %d\n", peak, peak / 8388607.0, maxrun);
    CHECK(peak <= 8388607);
    CHECK(maxrun < 3);
    CHECK(peak > 2000000);
    /* 9번째 음: 가장 오래된 소리를 부드럽게 넘겨받는다(소리 수는 그대로) */
    fm_note_on(&E, 90, 100);
    for (i = 0; i < 4; i++)
        fm_render(&E, buf, 128);
    CHECK_EQ(fm_active_voices(&E), FM_NVOICE);
    fm_panic(&E);
    CHECK_EQ(fm_active_voices(&E), 0);
    /* 놓으면 끝까지 사라진다 */
    pure(&p, 100);
    p.op[0].eg = (fm_eg_t){{99, 99, 99, 80}, {99, 99, 99, 0}};
    fm_engine_init(&E);
    fm_set_patch(&E, &p);
    fm_note_on(&E, 60, 100);
    fm_note_on(&E, 64, 100);
    for (i = 0; i < 10; i++)
        fm_render(&E, buf, 128);
    CHECK_EQ(fm_active_voices(&E), 2);
    fm_note_off(&E, 60);
    fm_note_off(&E, 64);
    for (i = 0; i < 400; i++)
        fm_render(&E, buf, 128);
    CHECK_EQ(fm_active_voices(&E), 0);
    fm_render(&E, buf, 128);
    for (i = 0; i < 256; i++)
        CHECK_EQ(buf[i], 0);
}

static void test_deterministic(void)
{
    fm_patch_t p;
    static double a[2048], b[2048];
    pair(&p, 100, 150, 70);
    p.feedback = 5;
    render_mono(&p, 60, 100, a, 2048, 0);
    render_mono(&p, 60, 100, b, 2048, 0);
    CHECK(memcmp(a, b, sizeof a) == 0);
}

static void test_dx7_import(void)
{
    uint8_t v[128];
    fm_patch_t p;
    int i;
    memset(v, 0, sizeof v);
    for (i = 0; i < 6; i++) {            /* 오퍼레이터 6 이 먼저 들어 있다 */
        uint8_t *o = v + 17 * i;
        o[0] = (uint8_t)(90 - i); o[1] = 50; o[2] = 40; o[3] = 30;
        o[4] = 99; o[5] = 80; o[6] = 70; o[7] = 0;
        o[12] = (uint8_t)(10 << 3);                /* 디튠 10 -> +3 */
        o[13] = (uint8_t)(5 << 2);                 /* 건반 세기 민감도 5 */
        o[14] = (uint8_t)(90 - i);                 /* 출력 레벨 */
        o[15] = (uint8_t)((3 + i) << 1);           /* 코어스 3.. */
        o[16] = 50;                                /* 파인 50 -> x1.5 */
    }
    v[110] = 3;                                    /* 알고리즘 4 */
    v[111] = 6;                                    /* 피드백 6 */
    v[117] = 24;                                   /* 트랜스포즈 C3 -> 0 */
    CHECK_EQ(fm_patch_from_dx7(&p, v), 0);
    CHECK_EQ(p.algo, 3);
    CHECK_EQ(p.feedback, 6);
    CHECK_EQ(p.transpose, 0);
    CHECK_EQ(p.op[5].eg.r[0], 90);                 /* 먼저 들어 있던 것이 오퍼레이터 6 */
    CHECK_EQ(p.op[0].eg.r[0], 85);
    CHECK_EQ(p.op[0].ratio_x100, 8 * 150);         /* 코어스 8 x 1.5 */
    CHECK_EQ(p.op[5].ratio_x100, 3 * 150);
    CHECK_EQ(p.op[2].detune, 3);
    CHECK_EQ(p.op[0].vel_sens, 5);
    CHECK_EQ(p.op[0].level, 85);
    v[15] = 0;                                     /* 코어스 0 = 0.5배 */
    v[16] = 0;
    fm_patch_from_dx7(&p, v);
    CHECK_EQ(p.op[5].ratio_x100, 50);
    v[15] = 1;                                     /* 고정 주파수 모드는 지원하지 않는다고 알려 준다 */
    CHECK_EQ(fm_patch_from_dx7(&p, v), 1);
    v[110] = 40;                                   /* 알고리즘 범위 밖 */
    CHECK_EQ(fm_patch_from_dx7(&p, v), -1);
}

static void test_cpu_budget(void)
{
    fm_patch_t p;
    int32_t buf[2 * 128];
    struct timespec t0, t1;
    int i, k, blocks = 3000;
    double ns_block, pct, ns_voice_frame;
    pure(&p, 100);
    p.algo = 0;                           /* 알고리즘 1: 오퍼레이터 6개 전부 쓰는 가장 무거운 쪽 */
    p.feedback = 7;
    for (k = 0; k < 6; k++) {
        p.op[k].level = 90;
        p.op[k].ratio_x100 = (uint16_t)(100 + 50 * k);
        p.op[k].eg = (fm_eg_t){{99, 99, 99, 50}, {99, 99, 99, 0}};
    }
    fm_engine_init(&E);
    fm_set_patch(&E, &p);
    for (k = 0; k < FM_NVOICE; k++)
        fm_note_on(&E, (uint8_t)(50 + 3 * k), 100);
    for (i = 0; i < 100; i++)
        fm_render(&E, buf, 128);
    clock_gettime(CLOCK_MONOTONIC, &t0);
    for (i = 0; i < blocks; i++)
        fm_render(&E, buf, 128);
    clock_gettime(CLOCK_MONOTONIC, &t1);
    ns_block = ((double)(t1.tv_sec - t0.tv_sec) * 1e9 + (double)(t1.tv_nsec - t0.tv_nsec)) / blocks;
    pct = ns_block / (128.0 / FS * 1e9) * 100.0;
    ns_voice_frame = ns_block / 128.0 / FM_NVOICE;
    printf("블록(128 표본, 2.90 ms)당 %.1f us = 실시간의 %.2f %% (호스트), 소리·표본당 %.1f ns, 동시 발음 %d\n", ns_block / 1000.0, pct,
           ns_voice_frame, fm_active_voices(&E));
    CHECK_EQ(fm_active_voices(&E), FM_NVOICE);
    CHECK(pct < 5.0);                     /* 호스트에서 5 % 미만이어야 실기기에서 여유가 있다(결정 기록 D10) */
}

/* ---- 노브를 돌릴 때 소리가 계단처럼 뛰지 않는다(파라미터 보간) ---- */
static void render_into(double *y, int n)       /* 이미 켜 둔 엔진 E 에서 n 표본(모노) */
{
    int32_t buf[2 * 32];
    int i, done = 0;
    while (done < n) {
        int m = n - done > 32 ? 32 : n - done;
        fm_render(&E, buf, (uint32_t)m);
        for (i = 0; i < m; i++)
            y[done + i] = (double)buf[2 * i] / 8388608.0;
        done += m;
    }
}

static double peak_of(const double *y, int n)
{
    double m = 0;
    int i;
    for (i = 0; i < n; i++)
        if (fabs(y[i]) > m)
            m = fabs(y[i]);
    return m;
}

/* 위로 올라가는 0 교차 사이를 주기로 보고, 이어지는 두 주기의 주파수 비(1 이상)의 최대값을 돌려준다. last_f 는 마지막 주기의 주파수 */
static double max_cycle_ratio(const double *y, int n, double *last_f)
{
    double prev_t = -1, prev_f = 0, worst = 1.0;
    int i;
    for (i = 1; i < n; i++)
        if (y[i - 1] < 0 && y[i] >= 0) {
            double t = (i - 1) + (-y[i - 1]) / (y[i] - y[i - 1]);
            if (prev_t >= 0) {
                double f = FS / (t - prev_t), r = prev_f > 0 ? (f > prev_f ? f / prev_f : prev_f / f) : 1.0;
                if (r > worst)
                    worst = r;
                prev_f = f;
                *last_f = f;
            } else {
                prev_f = 0;
            }
            if (prev_t >= 0 && prev_f == 0)
                prev_f = FS / (t - prev_t);
            prev_t = t;
        }
    return worst;
}

static void test_param_smoothing(void)
{
    static double y1[8192 + 22050];
    fm_patch_t p, q;
    int dir, i, nb;
    double worst, last_f = 0, before, after;

    /* (1) 레벨: 소리 나는 중에 99<->40 로 바꿔도 64표본 구간의 크기(피크)는 구간마다 8 dB 넘게 뛰지 않고, 결국 목표 크기에 닿는다
     * (보간이 없으면 한 구간에 44 dB 가 뛴다). 1046 Hz 사인파라서 64표본 안에 한 주기 이상이 들어 피크가 정확하다 */
    for (dir = 0; dir < 2; dir++) {
        pure(&p, 100);
        p.op[0].level = dir ? 40 : 99;
        q = p;
        q.op[0].level = dir ? 99 : 40;
        fm_engine_init(&E);
        fm_set_patch(&E, &p);
        fm_note_on(&E, 84, 100);
        render_into(y1, 8192);
        before = peak_of(y1 + 8192 - 128, 128);
        fm_set_patch(&E, &q);
        render_into(y1 + 8192, 22050);          /* 바꾸는 순간이 y1 안에 들어 있다 */
        nb = (8192 + 22050) / 64;
        worst = 0;
        for (i = 8192 / 64 - 8; i + 1 < nb; i++) {
            double a = peak_of(y1 + i * 64, 64), b = peak_of(y1 + (i + 1) * 64, 64);
            double d = fabs(20.0 * log10((b + 1e-9) / (a + 1e-9)));
            if (d > worst)
                worst = d;
        }
        after = peak_of(y1 + 8192 + 22050 - 128, 128);
        printf("레벨 %d -> %d: 구간 사이 크기 변화 최대 %.2f dB (상한 8 dB), 최종 크기 %.1f dB (기대 %+.1f dB)\n", p.op[0].level, q.op[0].level, worst,
               20.0 * log10(after / before), 0.75 * (q.op[0].level - p.op[0].level));
        CHECK(worst < 8.0);
        CHECK_NEAR(20.0 * log10(after / before), 0.75 * (q.op[0].level - p.op[0].level), 1.0);
    }

    /* (2) 비율: 1.0 -> 2.0 로 바꾸면 이어지는 두 주기의 주파수 비가 1.25 를 넘지 않고(보간이 없으면 한 주기 만에 옥타브가 뛴다), 결국 880 Hz */
    pure(&p, 100);
    q = p;
    q.op[0].ratio_x100 = 200;
    fm_engine_init(&E);
    fm_set_patch(&E, &p);
    fm_note_on(&E, 69, 100);
    render_into(y1, 8192);
    fm_set_patch(&E, &q);
    render_into(y1 + 8192, 22050);
    worst = max_cycle_ratio(y1 + 8192 - 1024, 22050 + 1024, &last_f);
    printf("비율 1.0 -> 2.0: 이어지는 두 주기의 주파수 비 최대 %.3f (상한 1.25), 최종 %.1f Hz\n", worst, last_f);
    CHECK(worst < 1.25);
    CHECK_NEAR(last_f, 880.0, 880.0 * 0.01);

#ifndef NO_STATE_TESTS      /* 내부 값(옛 엔진에 시험을 돌려 보기 위한 스위치) */
    /* (3) 내부 값: 구간(32표본)마다 목표와의 거리의 7 % 넘게 움직이지 않고, 400 ms 안에 1 % 안으로 들어온다 */
    {
        const char *name[4] = {"비율 곱셈 계수", "출력 레벨", "피드백 계수", "반송파 진폭 합"};
        int what;
        for (what = 0; what < 4; what++) {
            double start, target, dist, prev, maxstep = 0, cur = 0;
            int blk;
            int32_t buf[2 * 32];
            pure(&p, 100);
            p.op[5].level = 99;               /* 알고리즘 32: 반송파 둘(1, 6) -> 진폭 합 2 */
            p.feedback = what == 2 ? 0 : 3;
            q = p;
            if (what == 0)
                q.op[0].ratio_x100 = 350;
            else if (what == 1)
                q.op[0].level = 30;
            else if (what == 2)
                q.feedback = 7;
            else
                q.op[5].level = 20, q.op[0].level = 20;
            fm_engine_init(&E);
            fm_set_patch(&E, &p);
            fm_note_on(&E, 60, 100);
            for (blk = 0; blk < 64; blk++)
                fm_render(&E, buf, 32);
            fm_set_patch(&E, &q);
            start = what == 0 ? E.opf_cur[0] : what == 1 ? E.lvl_cur[0] : what == 2 ? E.fb_cur : E.den;
            target = what == 0 ? 3.5 : what == 1 ? 30.0 : what == 2 ? 256.0 * 128.0 : fm_level_gain(20) * 2.0;
            dist = fabs(target - start);
            prev = start;
            for (blk = 0; blk < 560; blk++) {      /* 560 구간 = 406 ms */
                fm_render(&E, buf, 32);
                cur = what == 0 ? E.opf_cur[0] : what == 1 ? E.lvl_cur[0] : what == 2 ? E.fb_cur : E.den;
                {
                    double st = what == 3 ? fabs(20.0 * log10((cur + 1e-9) / (prev + 1e-9))) : fabs(cur - prev);   /* 진폭 합은 dB 로 */
                    if (st > maxstep)
                        maxstep = st;
                }
                prev = cur;
            }
            if (what == 3) {                       /* 레벨이 dB 로 직선이므로 진폭 합은 구간당 4.5 dB 넘게 움직이지 않는다 */
                printf("%s: 구간당 최대 변화 %.2f dB (상한 4.5 dB), 400 ms 뒤 남은 거리 %.2f %%\n", name[what], maxstep, 100.0 * fabs(cur - target) / dist);
                CHECK(maxstep <= 4.5);
            } else {
                printf("%s: 구간당 최대 변화 %.1f %% (상한 7 %%), 400 ms 뒤 남은 거리 %.2f %%\n", name[what], 100.0 * maxstep / dist, 100.0 * fabs(cur - target) / dist);
                CHECK(maxstep <= 0.07 * dist + 1e-6);
            }
            CHECK(fabs(cur - target) <= 0.01 * dist + 1e-6);
            CHECK(dist > 0.0);
        }
    }

    /* (4) 소리 나는 음이 없을 때 패치를 바꾸거나 새 음을 시작하면 바로 목표 값이다(보간이 새 음의 음색을 흐리지 않는다) */
    pure(&p, 100);
    q = p;
    q.op[0].ratio_x100 = 350;
    fm_engine_init(&E);
    fm_set_patch(&E, &p);
    fm_set_patch(&E, &q);
    CHECK(E.opf_cur[0] == E.opf[0]);
    fm_set_patch(&E, &p);
    fm_note_on(&E, 60, 100);
    fm_set_patch(&E, &q);                     /* 소리 나는 중: 따라간다 */
    CHECK(E.opf_cur[0] < E.opf[0]);
    fm_note_off(&E, 60);
    fm_note_on(&E, 64, 100);                  /* 누른 음이 없고 여운만 있다 -> 새 음은 바로 목표 */
    CHECK(E.opf_cur[0] == E.opf[0]);
#endif
}

/* 단계를 넘길 때 쓰는 fm_hush: 아주 느린 놓기(R4=10)도 20 ms 안에 끝나고, all_notes_off 는 그대로 여운이 남는다 */
static void test_hush(void)
{
    fm_patch_t p;
    int32_t buf[2 * 256];
    int i, n;
    fm_patch_init(&p);
    p.op[0].eg.r[3] = 10;
    fm_engine_init(&E);
    fm_set_patch(&E, &p);
    fm_note_on(&E, 69, 100);
    for (i = 0; i < 40; i++)
        fm_render(&E, buf, 256);
    fm_all_notes_off(&E);
    for (i = 0; i < 40; i++)
        fm_render(&E, buf, 256);
    CHECK(fm_active_voices(&E) == 1);                      /* 느린 놓기: 0.2 초 뒤에도 울린다 */
    fm_hush(&E);
    for (n = 0; n < 4 && fm_active_voices(&E); n++)
        fm_render(&E, buf, 256);                           /* 4 x 256 표본 = 23 ms */
    CHECK_EQ(fm_active_voices(&E), 0);
    fm_note_on(&E, 69, 100);                               /* 끊은 뒤 새 음은 정상 엔벨로프 */
    fm_hush(&E);
    fm_note_on(&E, 71, 100);
    fm_render(&E, buf, 256);
    CHECK(fm_active_voices(&E) >= 1);
}

int main(void)
{
    test_algorithms();
    test_pure_frequency();
    test_pure_purity();
    test_sidebands();
    test_index_energy();
    test_feedback();
    test_envelope();
    test_velocity();
    test_voices_and_clipping();
    test_deterministic();
    test_dx7_import();
    test_param_smoothing();
    test_cpu_budget();
    test_hush();
    return t_done("engine_test");
}
