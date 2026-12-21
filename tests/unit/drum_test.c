/* SPDX-License-Identifier: MPL-2.0 */
/* 드럼 엔진 시험: 레인마다 소리가 나고 클리핑 없고, 무게중심·길이가 그 악기답고, 닫힌 햇이 열린 햇을 끊고, 틀(kit)이 소리를 바꾼다. */
#include <math.h>
#include <string.h>
#include "t.h"
#include "drum.c"

#define FS 44100
#define N (2 * FS)                          /* 2 초 */
static double y[N];
static drum_t D;

static void hit_render(int lane, int vel, int kit)
{
    int32_t buf[2 * 128];
    int done = 0;
    drum_init(&D);
    drum_set_kit(&D, kit);
    drum_hit(&D, lane, vel);
    while (done < N) {
        int k, m = N - done < 128 ? N - done : 128;
        drum_render(&D, buf, (uint32_t)m);
        for (k = 0; k < m; k++)
            y[done + k] = (double)buf[2 * k] / 8388608.0;
        done += m;
    }
}

static double centroid(int from, int n)               /* 무게중심(Hz): 직접 DFT(n 점, 이 시험에서만) */
{
    double num = 0, den = 0;
    int k, i;
    for (k = 1; k < n / 2; k++) {
        double re = 0, im = 0, w;
        for (i = 0; i < n; i++) {
            double a = 6.283185307179586 * k * i / n, h = 0.5 - 0.5 * cos(6.283185307179586 * i / n);
            re += y[from + i] * h * cos(a);
            im -= y[from + i] * h * sin(a);
        }
        w = re * re + im * im;
        num += w * k * (double)FS / n;
        den += w;
    }
    return den > 0 ? num / den : 0;
}

static double peak(void)
{
    double p = 0;
    int i;
    for (i = 0; i < N; i++)
        if (fabs(y[i]) > p)
            p = fabs(y[i]);
    return p;
}

static double time_below_db(double db)                 /* 최대의 db 아래로 20 ms 창 RMS 가 내려가 다시 안 올라오는 시간(s) */
{
    int w = 882, i, last = 0;
    double pk = 0, lim;
    for (i = 0; i + w < N; i += 441) {
        double s = 0;
        int k;
        for (k = 0; k < w; k++)
            s += y[i + k] * y[i + k];
        s = sqrt(s / w);
        if (s > pk)
            pk = s;
    }
    lim = pk * pow(10.0, db / 20.0);
    for (i = 0; i + w < N; i += 441) {
        double s = 0;
        int k;
        for (k = 0; k < w; k++)
            s += y[i + k] * y[i + k];
        if (sqrt(s / w) > lim)
            last = i;
    }
    return (double)(last + w) / FS;
}

int main(void)
{
    static const char *const NM[DRUM_LANES] = {"킥", "스네어", "닫힌 햇", "열린 햇", "클랩", "탐"};
    static const double CLO[DRUM_LANES] = {20, 600, 3500, 3500, 700, 60};
    static const double CHI[DRUM_LANES] = {450, 5000, 14000, 14000, 4500, 600};
    int l;
    double c[DRUM_LANES], len[DRUM_LANES];
    for (l = 0; l < DRUM_LANES; l++) {
        double p, cen;
        hit_render(l, 100, 0);
        p = peak();
        cen = centroid(0, 2048);
        c[l] = cen;
        len[l] = time_below_db(-30.0);
        printf("%-6s 최대 %.2f 무게중심 %5.0f Hz 길이(-30 dB) %.0f ms\n", NM[l], p, cen, len[l] * 1000.0);
        CHECK(p > 0.18 && p < 0.97);
        CHECK(cen >= CLO[l] && cen <= CHI[l]);
        CHECK(drum_active(&D) == 0);                    /* 2 초 안에 끝난다 */
    }
    CHECK(len[DR_HAT_C] < 0.12);
    CHECK(len[DR_HAT_O] > 0.12 && len[DR_HAT_O] < 0.7);
    CHECK(len[DR_KICK] > 0.1 && len[DR_KICK] < 0.7);
    /* 세기: 64 는 127 의 대략 절반 */
    hit_render(DR_SNARE, 127, 0);
    {
        double hi = peak(), lo;
        hit_render(DR_SNARE, 64, 0);
        lo = peak();
        printf("스네어 세기 127 대 64: %.2f / %.2f\n", hi, lo);
        CHECK(lo / hi > 0.4 && lo / hi < 0.6);
    }
    /* 닫힌 햇이 열린 햇을 끊는다 */
    {
        int32_t buf[2 * 128];
        int k, i;
        drum_init(&D);
        drum_hit(&D, DR_HAT_O, 100);
        for (k = 0; k < 20; k++)
            drum_render(&D, buf, 128);
        CHECK(D.v[DR_HAT_O].active);
        drum_hit(&D, DR_HAT_C, 100);
        CHECK(!D.v[DR_HAT_O].active);
        for (k = 0; k < 120; k++)
            drum_render(&D, buf, 128);
        (void)i;
        CHECK(drum_active(&D) == 0);                          /* 닫힌 햇도 짧게 끝났다 */
    }
    /* 틀: 딥은 킥이 낮다, 하이는 높다 */
    {
        double k0, k1, k2;
        hit_render(DR_TOM, 100, 0); k0 = centroid(441, 4096);
        hit_render(DR_TOM, 100, 1); k1 = centroid(441, 4096);
        hit_render(DR_TOM, 100, 2); k2 = centroid(441, 4096);
        printf("탐 무게중심 표준/딥/하이: %.0f %.0f %.0f Hz\n", k0, k1, k2);
        CHECK(k1 < k0 && k0 < k2);
    }
    /* 같은 입력은 같은 소리(결정적) */
    {
        static double a[2048];
        hit_render(DR_SNARE, 100, 0);
        memcpy(a, y, sizeof a);
        hit_render(DR_SNARE, 100, 0);
        CHECK(memcmp(a, y, sizeof a) == 0);
    }
    return t_done("drum_test");
}
