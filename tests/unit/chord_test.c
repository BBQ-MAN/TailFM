/* SPDX-License-Identifier: MPL-2.0 */
/* 화음 시험(3회차 실기기 피드백 "두 음 이상 누르면 거칠다"): 소리 하나씩 낸 스펙트럼(기대 성분)을 모아 두고,
 * 같이 낸 화음에 그 밖의 성분(기대에 없는 주파수 = 왜곡·상호변조)이 얼마나 있는지 잰다. 선형으로 합치면 거의 0 이다. */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "t.h"
#include "../../app/lesson/lesson.c"
#include "../../app/gen/lessons.h"

#define NF 16384
#define WARM 88200          /* 2 초(패드의 느린 어택까지) */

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

static fm_engine_t E;
/* 패치로 음들을 동시에 눌러 WARM 표본 뒤 NF 표본을 기록한다 */
static void render(const fm_patch_t *p, const int *notes, int nn, int vel, double *x)
{
    int32_t buf[2 * 256];
    int done = 0, w = WARM, i;
    fm_engine_init(&E);
    fm_set_patch(&E, p);
    for (i = 0; i < nn; i++)
        fm_note_on(&E, (uint8_t)notes[i], (uint8_t)vel);
    while (w > 0) {
        int m = w > 256 ? 256 : w;
        fm_render(&E, buf, (uint32_t)m);
        w -= m;
    }
    while (done < NF) {
        int m = NF - done > 256 ? 256 : NF - done;
        fm_render(&E, buf, (uint32_t)m);
        for (i = 0; i < m; i++)
            x[done + i] = (double)buf[2 * i] / 8388608.0;
        done += m;
    }
}

static void spectrum(const double *x, double *pw)
{
    static double re[NF], im[NF];
    int i;
    for (i = 0; i < NF; i++) {
        re[i] = x[i] * (0.5 - 0.5 * cos(2.0 * M_PI * i / NF));
        im[i] = 0;
    }
    fft(re, im, NF);
    for (i = 0; i < NF / 2; i++)
        pw[i] = re[i] * re[i] + im[i] * im[i];
}

/* 화음에서 기대에 없는 성분의 힘 / 전체 힘 (dB) */
static double unexpected_db(const fm_patch_t *p, const int *notes, int nn, int vel, double *peak_out)
{
    static double x[NF], pw[NF / 2], solo[NF / 2];
    static unsigned char mask[NF / 2];
    double tot = 0, bad = 0, pk = 0;
    int i, k;
    memset(mask, 0, sizeof mask);
    for (k = 0; k < nn; k++) {                   /* 소리 하나씩의 스펙트럼에서 -90 dB 보다 센 칸(±6칸)이 기대 성분 */
        double mx = 0;
        render(p, &notes[k], 1, vel, x);
        spectrum(x, solo);
        for (i = 0; i < NF / 2; i++)
            if (solo[i] > mx)
                mx = solo[i];
        for (i = 0; i < NF / 2; i++)
            if (solo[i] > mx * 1e-9) {
                int j;
                for (j = i - 6; j <= i + 6; j++)
                    if (j >= 0 && j < NF / 2)
                        mask[j] = 1;
            }
    }
    render(p, notes, nn, vel, x);
    spectrum(x, pw);
    for (i = 0; i < NF / 2; i++) {
        tot += pw[i];
        if (!mask[i])
            bad += pw[i];
        if (fabs(x[i]) > pk)
            pk = fabs(x[i]);
    }
    for (i = 0; i < NF; i++)
        if (fabs(x[i]) > pk)
            pk = fabs(x[i]);
    if (peak_out)
        *peak_out = pk;
    return 10.0 * log10(bad / tot + 1e-30);
}

static const struct { const char *name; int n; int note[4]; } CH[] = {
    {"단음", 1, {60}}, {"장3도", 2, {60, 64}}, {"완전5도", 2, {60, 67}}, {"반음", 2, {60, 61}},
    {"3화음", 3, {60, 64, 67}}, {"4화음", 4, {60, 64, 67, 72}},
};

static void test_chords(void)
{
    static const int sel[] = {0, 1, 3, 5, 7, 9, 10, 11};    /* 사인·쌍·패드·여섯 개·전자 피아노·금관·오르간·배음 */
    double worst = -999;
    int pi, ci;
    for (pi = 0; pi < (int)(sizeof sel / sizeof sel[0]); pi++)
        for (ci = 0; ci < 6; ci++) {
            double pk, d = unexpected_db(&L_PRESET[sel[pi]], CH[ci].note, CH[ci].n, 127, &pk);
            printf("음색 %2d %-6s 기대 밖 성분 %7.1f dB, 최대 %.3f FS\n", sel[pi], CH[ci].name, d, pk);
            CHECK(d < -60.0);                    /* 선형 합이면 창 누설뿐이라 -90 dB 아래 */
            CHECK(pk < 0.95);
            if (d > worst)
                worst = d;
        }
    printf("가장 나쁜 기대 밖 성분: %.1f dB\n", worst);
}

static void test_single_level(void)       /* 단음이 너무 작아지지 않는다: 사인 A4 세기 127 의 최대값 */
{
    static double x[NF];
    int n = 69, i;
    double pk = 0;
    render(&L_PRESET[0], &n, 1, 127, x);
    for (i = 0; i < NF; i++)
        if (fabs(x[i]) > pk)
            pk = fabs(x[i]);
    printf("사인 단음 최대 %.3f FS (%.1f dBFS)\n", pk, 20 * log10(pk));
    CHECK(pk > 0.28);
    CHECK(pk < 0.36);
}

int main(void)
{
    test_single_level();
    test_chords();
    return t_done("chord_test");
}
