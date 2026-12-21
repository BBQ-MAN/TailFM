/* SPDX-License-Identifier: MPL-2.0 */
/* 그루브박스 시퀀서 시험: 박자(120 BPM 에서 ±2 ms, WAV 시작점 검출)·스윙 비율·음 길이/코드/뮤트/솔로·패턴 이어붙이기·녹음 양자화·MIDI 클록 보내기/받기. */
#include <math.h>
#include <string.h>
#include "t.h"
#include "drum.c"
#include "../../app/groove/groove.c"

#define FS 44100
#define MAXN (FS * 12)
static float wav[MAXN];
static int wavn;
static drum_t D;
static groove_t G;

typedef struct { int pos; gev_t e; } logev_t;
static logev_t LOG[4096];
static int nlog, now_pos;

static void sink(void *ctx, const gev_t *e)
{
    (void)ctx;
    if (nlog < 4096) { LOG[nlog].pos = now_pos; LOG[nlog].e = *e; nlog++; }
    if (e->type == GE_DRUM) drum_hit(&D, e->a, e->b);
}

static void reset(void)
{
    groove_init(&G); drum_init(&D);
    memset(wav, 0, sizeof wav); wavn = 0; nlog = 0; now_pos = 0;
}

/* 표본 n 개를 그린다. 블록은 `blk` 표본 단위(오디오 스레드처럼), 블록 안에서는 사건 경계로 쪼갠다.
 * ext_gap > 0 이면 그 간격(표본)마다 바깥 클록(0xF8)이 오는데, 실제처럼 다음 블록 시작에 처리된다. */
static void render(int n, int blk, double ext_gap)
{
    double next_ext = ext_gap;
    int done = 0;
    while (done < n) {
        int m = n - done < blk ? n - done : blk, left = m;
        int32_t buf[2 * 256];
        while (ext_gap > 0 && next_ext <= (double)(now_pos + 0.5)) { groove_ext_clock(&G, 0xF8, sink, 0); next_ext += ext_gap; }
        while (left > 0) {
            int c = groove_until(&G, left), k;
            if (c > 0) {
                drum_render(&D, buf, (uint32_t)c);
                for (k = 0; k < c; k++) wav[now_pos + k] = (float)buf[2 * k] / 8388608.0f;
            }
            now_pos += c; left -= c;
            groove_advance(&G, c, sink, 0);
            if (c == 0 && groove_until(&G, left) == 0 && left > 0) {      /* 방금 사건이 쳐졌는지 확인 후에도 0 이면 무한루프 방지 */
                groove_advance(&G, 0, sink, 0);
                if (groove_until(&G, left) == 0) break;
            }
        }
        done += m;
    }
    wavn = now_pos;
}

/* 시작점 검출: 짧은 창 에너지가 문턱을 넘고, 직전 40 ms 가 조용했던 자리 */
static int onsets(int *out, int max)
{
    int n = 0, i, quiet = 1800, w = 16;
    double peak = 0;
    for (i = 0; i < wavn; i++) if (fabsf(wav[i]) > peak) peak = fabsf(wav[i]);
    for (i = 0; i + w < wavn && n < max; i++) {
        double e = 0, pe = 0;
        int k;
        for (k = 0; k < w; k++) e += fabsf(wav[i + k]);
        if (e / w < 0.08 * peak) continue;
        for (k = 1; k <= quiet && k <= i; k += 8) pe += fabsf(wav[i - k]);
        if (pe / (quiet / 8) < 0.01 * peak) {
            int j = i;
            while (j > 0 && i - j < w && fabsf(wav[j - 1]) > 0.02 * peak) j--;     /* 문턱 못 미친 앞자락까지 */
            out[n++] = j;
            i += quiet;
        }
    }
    return n;
}

static void hats_every_step(int bpm, int swing)
{
    int s;
    reset();
    G.pat[0].tempo = (uint8_t)bpm; G.pat[0].swing = (uint8_t)swing; G.pat[0].len = 16;
    for (s = 0; s < 16; s++) G.pat[0].drum[s] = 1 << DR_HAT_C;
}

int main(void)
{
    /* 1) 박자: 120 BPM, 블록 크기가 달라도(64·37·256) 시작점이 이상값에서 ±2 ms 안 */
    {
        static const int blks[] = { 64, 37, 256 };
        int bi, bpm_list[] = { 120, 97, 133 }, bj;
        for (bj = 0; bj < 3; bj++)
            for (bi = 0; bi < 3; bi++) {
                int on[64], n, k;
                double step = FS * 15.0 / bpm_list[bj], worst = 0;
                hats_every_step(bpm_list[bj], 50);
                groove_start(&G, sink, 0);
                render((int)(step * 20), blks[bi], 0);
                n = onsets(on, 64);
                CHECK(n >= 18);
                for (k = 0; k < n && k < 18; k++) {
                    double err = fabs(on[k] - k * step) * 1000.0 / FS;
                    if (err > worst) worst = err;
                }
                printf("박자 %d BPM 블록 %d: 시작점 %d개, 최대 오차 %.3f ms\n", bpm_list[bj], blks[bi], n, worst);
                CHECK(worst <= 2.0);
            }
    }
    /* 2) 스윙: 짝-홀 간격 비율이 스윙 %: (홀수 시작 - 짝수 시작) : (다음 짝수 - 홀수) */
    {
        int sw_list[] = { 50, 58, 66, 75 }, si;
        for (si = 0; si < 4; si++) {
            int on[64], n, k;
            double r = 0, cnt = 0;
            hats_every_step(70, sw_list[si]);                         /* 느리게: 하이햇 꼬리가 다음 소리 전에 끝나야 시작점이 보인다 */
            drum_set_kit(&D, 2);
            groove_start(&G, sink, 0);
            render(FS * 7, 64, 0);
            n = onsets(on, 64);
            for (k = 0; k + 2 < n && k < 14; k += 2) { r += (double)(on[k + 1] - on[k]) / (on[k + 2] - on[k]); cnt++; }
            r = r / cnt * 100.0;
            printf("스윙 %d%% → 측정 %.1f%%\n", sw_list[si], r);
            CHECK_NEAR(r, sw_list[si], 1.0);
        }
    }
    /* 3) 음 길이·코드·같은 트랙 앞 음 자르기·뮤트/솔로 */
    {
        int i, c_on = 0, c_off = 0;
        reset();
        G.pat[0].len = 8;
        G.pat[0].n[0][0] = (gstep_t){ 36, 100, 2 };            /* 베이스: 단계 0 에서 2 단계 */
        G.pat[0].n[0][2] = (gstep_t){ 38, 100, 1 };
        G.pat[0].chord_type = CH_SEVENTH;
        G.pat[0].n[1][0] = (gstep_t){ 60, 90, 4 };             /* 코드: 4 화음, 4 단계 */
        G.pat[0].n[2][4] = (gstep_t){ 72, 100, 1 };
        groove_start(&G, sink, 0);
        render(FS * 2, 64, 0);
        for (i = 0; i < nlog; i++) {
            if (LOG[i].e.type == GE_ON && LOG[i].e.track == GT_BASS && LOG[i].e.a == 36 && i == 0) CHECK(LOG[i].pos < 64);
            if (LOG[i].e.type == GE_OFF && LOG[i].e.track == GT_BASS && LOG[i].e.a == 36 && LOG[i].pos < 30000)
                CHECK_NEAR(LOG[i].pos, 2 * FS * 15.0 / 120, 2);
            if (LOG[i].e.type == GE_ON && LOG[i].e.track == GT_CHORD) c_on++;
            if (LOG[i].e.type == GE_OFF && LOG[i].e.track == GT_CHORD) c_off++;
        }
        CHECK(c_on >= 4 && c_on % 4 == 0);
        CHECK(c_off >= 4);
        /* 켜진 음 수와 꺼진 음 수의 차이는 지금 울리는 것(≤ 4+1+1)뿐 */
        {
            int on_all = 0, off_all = 0;
            for (i = 0; i < nlog; i++) { on_all += LOG[i].e.type == GE_ON; off_all += LOG[i].e.type == GE_OFF; }
            CHECK(on_all - off_all >= 0 && on_all - off_all <= 6);
        }
        /* 정지하면 모두 꺼진다 */
        groove_stop(&G, sink, 0);
        { int on_all = 0, off_all = 0;
          for (i = 0; i < nlog; i++) { on_all += LOG[i].e.type == GE_ON; off_all += LOG[i].e.type == GE_OFF; }
          CHECK_EQ(on_all, off_all); }
        /* 뮤트: 베이스 뮤트면 베이스 음이 나가지 않는다 */
        reset();
        G.pat[0].n[0][0] = (gstep_t){ 36, 100, 1 };
        G.pat[0].n[2][1] = (gstep_t){ 72, 100, 1 };
        G.pat[0].drum[0] = 1;
        G.mute = 1 << GT_BASS;
        groove_start(&G, sink, 0);
        render(FS, 64, 0);
        { int b = 0, l = 0, d = 0;
          for (i = 0; i < nlog; i++) { b += LOG[i].e.type == GE_ON && LOG[i].e.track == GT_BASS; l += LOG[i].e.type == GE_ON && LOG[i].e.track == GT_LEAD; d += LOG[i].e.type == GE_DRUM; }
          CHECK_EQ(b, 0); CHECK(l >= 1); CHECK(d >= 1); }
        /* 솔로: 솔로가 있으면 솔로 트랙만 */
        reset();
        G.pat[0].n[0][0] = (gstep_t){ 36, 100, 1 };
        G.pat[0].n[2][1] = (gstep_t){ 72, 100, 1 };
        G.pat[0].drum[0] = 1;
        G.solo = 1 << GT_LEAD;
        groove_start(&G, sink, 0);
        render(FS, 64, 0);
        { int b = 0, l = 0, d = 0;
          for (i = 0; i < nlog; i++) { b += LOG[i].e.type == GE_ON && LOG[i].e.track == GT_BASS; l += LOG[i].e.type == GE_ON && LOG[i].e.track == GT_LEAD; d += LOG[i].e.type == GE_DRUM; }
          CHECK_EQ(b, 0); CHECK_EQ(d, 0); CHECK(l >= 1); }
    }
    /* 4) 패턴 바꾸기는 패턴 끝에서, 이어붙이기는 순서대로 */
    {
        int i, firsts[8], nf = 0;
        reset();
        G.pat[0].len = 8; G.pat[1].len = 8; G.pat[2].len = 8;
        G.pat[0].n[2][0] = (gstep_t){ 60, 100, 1 };
        G.pat[1].n[2][0] = (gstep_t){ 62, 100, 1 };
        G.pat[2].n[2][0] = (gstep_t){ 64, 100, 1 };
        G.chain_on = 1; G.chain_len = 3; G.chain[0] = 0; G.chain[1] = 2; G.chain[2] = 1;
        groove_start(&G, sink, 0);
        render((int)(FS * 15.0 / 120 * 8 * 7) + 100, 64, 0);
        for (i = 0; i < nlog && nf < 8; i++) if (LOG[i].e.type == GE_ON && LOG[i].e.track == GT_LEAD) firsts[nf++] = LOG[i].e.a;
        CHECK(nf >= 7);
        { int want[7] = { 60, 64, 62, 60, 64, 62, 60 }, k;
          for (k = 0; k < 7 && k < nf; k++) CHECK_EQ(firsts[k], want[k]); }
        /* 돌고 있을 때 고른 패턴은 끝에서 바뀐다 */
        reset();
        G.pat[0].len = 8; G.pat[1].len = 8;
        G.pat[0].n[2][0] = (gstep_t){ 60, 100, 1 };
        G.pat[1].n[2][0] = (gstep_t){ 62, 100, 1 };
        groove_start(&G, sink, 0);
        render(FS / 4, 64, 0);
        groove_set_pattern(&G, 1, sink, 0);
        CHECK_EQ(G.cur, 0);
        render((int)(FS * 15.0 / 120 * 8), 64, 0);
        CHECK_EQ(G.cur, 1);
    }
    /* 5) 녹음 양자화: 막 친 단계에서 반 단계 안이면 그 단계, 넘으면 다음 단계 */
    {
        int step_samples = (int)(FS * 15.0 / 120);
        reset();
        groove_start(&G, sink, 0);
        render(step_samples * 3 + step_samples / 4, 64, 0);         /* 단계 3 을 막 지난 뒤 1/4 */
        CHECK_EQ(groove_rec_step(&G), 3);
        render(step_samples / 2, 64, 0);                            /* 3/4 지점 → 다음(4) */
        CHECK_EQ(groove_rec_step(&G), 4);
        groove_rec_note(&G, GT_LEAD, 67, 100);
        CHECK_EQ(G.pat[0].n[2][4].note, 67);
        CHECK_EQ(G.pat[0].n[2][4].len, 1);
        groove_rec_drum(&G, DR_SNARE, 120);
        CHECK_EQ(G.pat[0].drum[4], (1 << DR_SNARE) | GV_ACCENT);
    }
    /* 6) 보내는 MIDI 클록: 시작 → 4분음표당 24개 → 정지, 간격 일정 */
    {
        int i, n = 0, first = -1, last = -1, startpos = -1, stoppos = -1;
        double gap_max = 0, gap_min = 1e9;
        reset();
        G.clock_out = 1;
        groove_start(&G, sink, 0);
        render(FS * 2 - 1, 100, 0);                                   /* 120 BPM 2 초 = 4 박 */
        groove_stop(&G, sink, 0);
        for (i = 0; i < nlog; i++) {
            if (LOG[i].e.type == GE_START) startpos = LOG[i].pos;
            if (LOG[i].e.type == GE_STOP) stoppos = LOG[i].pos;
            if (LOG[i].e.type == GE_CLOCK) {
                if (last >= 0) { double g = LOG[i].pos - last; if (g > gap_max) gap_max = g; if (g < gap_min) gap_min = g; }
                if (first < 0) first = LOG[i].pos;
                last = LOG[i].pos; n++;
            }
        }
        printf("클록: %d 개, 간격 %.0f~%.0f 표본(이상 %.1f)\n", n, gap_min, gap_max, FS / 48.0);
        CHECK_EQ(startpos, 0);
        CHECK(stoppos > 0);
        CHECK_EQ(n, 96);                                              /* 4 박 × 24 */
        CHECK(gap_max - gap_min <= 100 + 1);                          /* 블록(100) 안에서 쪼개므로 사실상 같다 */
        CHECK_NEAR(gap_max, FS / 48.0, 2);
    }
    /* 7) 받는 MIDI 클록: 130 BPM 으로 들어오는 시계에 맞춰 단계가 나가고, 시작/정지가 먹는다 */
    {
        int on[64], n, k, bpm = 130;
        double tick = FS * 60.0 / bpm / 24.0, step = tick * 6, worst = 0, off0 = 0;
        hats_every_step(120, 50);                                     /* 내부 템포 120 은 무시되어야 한다 */
        G.clock_src = CLK_EXT;
        groove_start(&G, sink, 0);
        CHECK(!G.running);                                            /* 바깥 시계일 땐 버튼 시작이 먹지 않는다 */
        groove_ext_clock(&G, 0xFA, sink, 0);
        CHECK(G.running);
        render((int)(step * 20), 64, tick);
        n = onsets(on, 64);
        CHECK(n >= 18);
        off0 = on[0];
        for (k = 0; k < n && k < 18; k++) {
            double err = fabs((on[k] - off0) - k * step) * 1000.0 / FS;
            if (err > worst) worst = err;
        }
        printf("받는 클록 %d BPM: 시작점 %d개, 최대 오차 %.3f ms(첫 시작 %.2f ms 늦음)\n", bpm, n, worst, off0 * 1000.0 / FS);
        CHECK(worst <= 2.0);
        CHECK(off0 * 1000.0 / FS <= tick * 1000.0 / FS + 2.0);          /* 첫 클록(시험에선 한 틱 뒤) → 첫 단계 */
        groove_ext_clock(&G, 0xFC, sink, 0);
        CHECK(!G.running);
    }
    return t_done("groove_test");
}
