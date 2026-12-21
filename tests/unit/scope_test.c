/* SPDX-License-Identifier: MPL-2.0 */
/* 실시간 그래프 시험: 합성 사인을 고리 버퍼에 넣고, 파형의 물결 수(고정 시간 창)·크기·흔들림 없음,
 * 스펙트럼의 가장 높은 막대 위치, 소리가 없을 때 평평한 선을 확인한다. */
#include <math.h>
#include <string.h>
#include "t.h"
#include "scope.c"

static scope_t sc;

static void feed(double hz, double amp, int frames, double phase0)
{
    int32_t blk[2 * 64];
    int i, done = 0;
    while (done < frames) {
        int n = frames - done < 64 ? frames - done : 64;
        for (i = 0; i < n; i++) {
            int32_t v = (int32_t)(amp * 8388607.0 * sin(6.283185307179586 * hz * (double)(done + i) / 44100.0 + phase0));
            blk[2 * i] = blk[2 * i + 1] = v;
        }
        scope_push(&sc, blk, (uint32_t)n);
        done += n;
    }
}

static int rising_zero(const int8_t *w)
{
    int i, c = 0;
    for (i = 1; i < SCOPE_WAVE_W; i++)
        if (w[i - 1] < 0 && w[i] >= 0)
            c++;
    return c;
}


static void feed_odd(double f0, int frames)       /* f0 의 1·3·5 배 사인(0.1 씩): 홀수 배음만 있는 소리 */
{
    int32_t blk[2 * 64];
    int i, k, done = 0;
    while (done < frames) {
        int n = frames - done < 64 ? frames - done : 64;
        for (i = 0; i < n; i++) {
            double v = 0;
            for (k = 1; k <= 5; k += 2)
                v += 0.1 * sin(6.283185307179586 * f0 * k * (double)(done + i) / 44100.0);
            blk[2 * i] = blk[2 * i + 1] = (int32_t)(v * 8388607.0);
        }
        scope_push(&sc, blk, (uint32_t)n);
        done += n;
    }
}

static void test_harmonics(void)
{
    uint8_t hb[SCOPE_HARM];
    static const double F0[] = {110.0, 220.0, 440.0};
    int j, i;
    memset(&sc, 0, sizeof sc);
    CHECK_EQ(scope_harmonics(&sc, 220.0f, hb), 0);          /* 소리가 없으면 막대 없음 */
    for (j = 0; j < 3; j++) {
        feed_odd(F0[j], 4000);
        CHECK_EQ(scope_harmonics(&sc, (float)F0[j], hb), 1);
        printf("배음 막대(기준 %.0f Hz): %d %d %d %d %d %d %d %d\n", F0[j], hb[0], hb[1], hb[2], hb[3], hb[4], hb[5], hb[6], hb[7]);
        for (i = 0; i < SCOPE_HARM; i += 1)
            if (i % 2 == 0 && i <= 4)
                CHECK(hb[i] >= 25);                         /* 1·3·5 배는 솟는다 */
            else
                CHECK(hb[i] + (j == 0 ? 8 : 20) <= hb[0]);   /* 2·4·6·7·8 배는 뚜렷이 낮다: 막대가 갈라져 보인다(110 Hz 는 창의 폭 때문에 덜 갈라진다) */
    }
    CHECK_EQ(scope_harmonics(&sc, 0.0f, hb), 0);
}

int main(void)
{
    int8_t w[SCOPE_WAVE_W], w2[SCOPE_WAVE_W];
    uint8_t sp[SCOPE_BARS];
    int i, mx, pk, mn;

    memset(&sc, 0, sizeof sc);
    CHECK_EQ(scope_wave(&sc, w), 0);                       /* 소리가 없으면 평평한 선 */
    for (i = 0; i < SCOPE_WAVE_W; i++)
        CHECK_EQ(w[i], 0);
    CHECK_EQ(scope_spectrum(&sc, sp), 0);

    /* 12 ms 창에 담기는 물결 수 = 주파수 x 0.012: 220 Hz 약 2.6, 880 Hz 약 10.6, 1760 Hz 약 21 */
    feed(220.0, 0.4, 3000, 0.0);
    CHECK(scope_wave(&sc, w) == 1);
    CHECK(rising_zero(w) >= 2 && rising_zero(w) <= 3);
    feed(880.0, 0.4, 3000, 0.0);
    scope_wave(&sc, w);
    CHECK(rising_zero(w) >= 9 && rising_zero(w) <= 11);
    feed(1760.0, 0.4, 3000, 0.0);
    scope_wave(&sc, w);
    CHECK(rising_zero(w) >= 19 && rising_zero(w) <= 22);

    /* 크기: 0.4 가 36 점, 0.2 는 36 x 0.5^0.6 = 24 점(0.6 제곱 눈금) */
    feed(440.0, 0.4, 3000, 0.0);
    scope_wave(&sc, w);
    for (mx = 0, i = 0; i < SCOPE_WAVE_W; i++)
        if (w[i] > mx)
            mx = w[i];
    CHECK_NEAR(mx, 36, 2);
    feed(440.0, 0.2, 3000, 0.0);
    scope_wave(&sc, w);
    for (mx = 0, i = 0; i < SCOPE_WAVE_W; i++)
        if (w[i] > mx)
            mx = w[i];
    CHECK_NEAR(mx, 24, 2);

    /* 흔들림 없음: 위상이 달라도(이어 붙인 길이가 달라도) 첫 점은 0 근처에서 올라가며 시작한다 */
    feed(440.0, 0.4, 3001, 0.0);
    scope_wave(&sc, w);
    feed(440.0, 0.4, 37, 0.0);
    scope_wave(&sc, w2);
    CHECK(w[0] >= 0 && w[0] <= 6);
    CHECK(w2[0] >= 0 && w2[0] <= 6);
    for (mn = 0, i = 0; i < SCOPE_WAVE_W; i++)
        if (w[i] < mn)
            mn = w[i];
    CHECK_NEAR(mn, -36, 2);

    /* 스펙트럼: 440 Hz 는 막대 440/(5512.5/56)=4.5 → 4 근처, 2200 Hz 는 막대 22 근처가 가장 높다 */
    feed(440.0, 0.35, 3000, 0.0);
    CHECK(scope_spectrum(&sc, sp) == 1);
    for (pk = 0, i = 1; i < SCOPE_BARS; i++)
        if (sp[i] > sp[pk])
            pk = i;
    CHECK(pk >= 3 && pk <= 5);
    CHECK(sp[pk] >= SCOPE_BAR_MAX - 8);                    /* 0 dB 근처 */
    feed(2200.0, 0.035, 3000, 0.0);                        /* 20 dB 작게 */
    scope_spectrum(&sc, sp);
    for (pk = 0, i = 1; i < SCOPE_BARS; i++)
        if (sp[i] > sp[pk])
            pk = i;
    CHECK(pk >= 21 && pk <= 23);
    CHECK(sp[pk] >= 36 && sp[pk] <= 48);                   /* -20 dB 는 막대 약 41 */

    /* 짧은 센 소리(3 kHz 600표본)가 지난번 이후에 있었다면, 뒤에 작은 소리가 이어져도 그 순간을 뜬다 */
    scope_spectrum(&sc, sp);
    feed(3000.0, 0.2, 400, 0.0);
    feed(440.0, 0.03, 900, 0.0);
    scope_spectrum(&sc, sp);
    CHECK(sp[30] >= 30);                                   /* 3000 / 98.4 = 막대 30 */
    scope_spectrum(&sc, sp);                               /* 읽고 나면 다시 지금 것: 작은 440 Hz 만 남는다 */
    feed(440.0, 0.03, 1700, 0.0);
    scope_spectrum(&sc, sp);
    CHECK(sp[30] < 10 && sp[4] >= 20);

    /* 소리가 끊기면 다시 평평하다 */
    CHECK_EQ(scope_quiet(&sc), 0);
    feed(440.0, 0.0, 3000, 0.0);
    CHECK_EQ(scope_wave(&sc, w), 0);
    CHECK_EQ(scope_quiet(&sc), 1);
    test_harmonics();
    return t_done("scope_test");
}
