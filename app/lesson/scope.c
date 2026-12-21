/* SPDX-License-Identifier: MPL-2.0 */
#include "scope.h"
#include "fastmath.h"

#define SCOPE_SILENT 64                  /* 이보다 작으면 소리가 없다고 본다(16비트 기준, 약 -54 dBFS) */
#define FN 1024u

void scope_push(scope_t *s, const int32_t *lr, uint32_t frames)
{
    uint32_t i, w = s->w, e = 0;
    int loud = 0;
    for (i = 0; i < frames; i++) {
        int32_t v = (lr[2u * i] + lr[2u * i + 1u]) >> 9;
        v = v > 32767 ? 32767 : v < -32768 ? -32768 : v;
        s->buf[w & (SCOPE_N - 1u)] = (int16_t)v;
        loud |= v >= SCOPE_SILENT || -v >= SCOPE_SILENT;
        e += (uint32_t)(v < 0 ? -v : v);
        w++;
    }
    s->w = w;
    e = frames ? e / frames : 0;
    if (e > s->pk_e) {
        s->pk_e = e;
        s->pk_w = w;
    }
    if (loud)
        s->act = w;
}

int scope_quiet(const scope_t *s) { return s->w - s->act > SCOPE_N; }

/* 가장 최근 n 표본을 오래된 것부터 복사한다. 가장 큰 크기를 돌려준다 */
static int16_t xs[FN];                   /* 가장 최근 FN 표본(위 함수들이 같이 쓴다) */
static int snapshot_at(const scope_t *s, int16_t *x, uint32_t n, uint32_t end)
{
    uint32_t i, b = end - n;
    int peak = 0;
    for (i = 0; i < n; i++) {
        int v = s->buf[(b + i) & (SCOPE_N - 1u)];
        x[i] = (int16_t)v;
        if (v > peak)
            peak = v;
        if (-v > peak)
            peak = -v;
    }
    return peak;
}

static int snapshot(const scope_t *s, int16_t *x, uint32_t n) { return snapshot_at(s, x, n, s->w); }

int scope_wave(const scope_t *s, int8_t out[SCOPE_WAVE_W])
{
    int16_t *x = xs;
    uint32_t i, start = 0;
    int peak = snapshot(s, x, FN);
    if (peak < SCOPE_SILENT) {
        for (i = 0; i < SCOPE_WAVE_W; i++)
            out[i] = 0;
        return 0;
    }
    for (i = 1; i < FN - SCOPE_WAVE_SAMPLES; i++)       /* 상승 0 교차에서 시작해 그림이 흔들리지 않게 */
        if (x[i - 1] < 0 && x[i] >= 0) {
            start = i;
            break;
        }
    for (i = 0; i < SCOPE_WAVE_W; i++) {
        float a = (float)x[start + i * SCOPE_WAVE_SAMPLES / SCOPE_WAVE_W] * (1.0f / (0.40f * 32768.0f)), m = a < 0.0f ? -a : a, v;
        v = m < 1e-4f ? 0.0f : (float)SCOPE_WAVE_PEAK * fm_exp2f(0.6f * fm_log2f(m));   /* 0.6 제곱: 작은 소리(베이스)도 물결이 보인다. 큰 소리가 더 크게 보이는 순서는 그대로 */
        v = a < 0.0f ? -v : v;
        out[i] = (int8_t)(v > 37.0f ? 37 : v < -37.0f ? -37 : (int)v);
    }
    return 1;
}

static float tq[FN / 4u + 1u];           /* cos(2 pi k / FN), k = 0..FN/4: 1/4 주기만 두고 나머지는 대칭으로 얻는다(RAM 절약) */
static float fre[FN], fim[FN];

static float tc(uint32_t k)
{
    k &= FN - 1u;
    if (k > FN / 2u)
        k = FN - k;                      /* cos 은 좌우 대칭 */
    return k <= FN / 4u ? tq[k] : -tq[FN / 2u - k];
}

/* 가장 센 순간의 1024점 창을 푸리에 변환해 fre·fim 에 둔다. 소리가 없으면 0 */
static int run_fft(scope_t *s)
{
    int16_t *x = xs;
    uint32_t i, k, len, w = s->w, end = w;
    int peak;
    if (s->pk_e && w - s->pk_w < SCOPE_N - FN / 2u) {         /* 지난번 이후 가장 센 블록이 가운데 오도록 창을 옮긴다(너무 오래됐으면 지금 것) */
        end = s->pk_w + FN / 4u;
        end = (int32_t)(end - w) > 0 ? w : end;
        if (w - end > SCOPE_N - FN)
            end = w - (SCOPE_N - FN);
    }
    s->pk_e = 0;
    peak = snapshot_at(s, x, FN, end);
    static uint8_t ready;
    if (peak < SCOPE_SILENT)
        return 0;
    if (!ready) {
        for (i = 0; i <= FN / 4u; i++)
            tq[i] = fm_cosf(6.2831853f * (float)i * (1.0f / (float)FN));
        ready = 1;
    }
    for (i = 0; i < FN; i++) {    /* 한 창을 씌워 비트 뒤집은 자리에 놓는다 */
        uint32_t r = 0, b;
        for (b = 0; b < 10u; b++)
            r |= ((i >> b) & 1u) << (9u - b);
        fre[r] = (float)x[i] * (0.5f - 0.5f * tc(i));
        fim[r] = 0.0f;
    }
    for (len = 2; len <= FN; len <<= 1) {
        uint32_t half = len >> 1, step = FN / len;
        for (i = 0; i < FN; i += len)
            for (k = 0; k < half; k++) {
                float wr = tc(k * step), wi = -tc(k * step - FN / 4u);
                float tr = fre[i + k + half] * wr - fim[i + k + half] * wi;
                float ti = fre[i + k + half] * wi + fim[i + k + half] * wr;
                fre[i + k + half] = fre[i + k] - tr;
                fim[i + k + half] = fim[i + k] - ti;
                fre[i + k] += tr;
                fim[i + k] += ti;
            }
    }
    return 1;
}

static float bin_db(uint32_t k)          /* 막대 높이로 쓰는 dB(0 dB = 출력 0.35) */
{
    float pw = (fre[k] * fre[k] + fim[k] * fim[k]) * (1.0f / (256.0f * 0.35f * 32768.0f * 256.0f * 0.35f * 32768.0f));
    return 3.0103f * fm_log2f(pw + 1e-12f);
}

static int db_to_h(float db)
{
    int h = (int)((db + 60.0f) * ((float)SCOPE_BAR_MAX / 60.0f));
    return h < 0 ? 0 : h > SCOPE_BAR_MAX ? SCOPE_BAR_MAX : h;
}

int scope_spectrum(scope_t *s, uint8_t out[SCOPE_BARS])
{
    uint32_t i, k;
    for (i = 0; i < SCOPE_BARS; i++)
        out[i] = 0;
    if (!run_fft(s))
        return 0;
    for (k = 1; k < 128u; k++) {         /* 0~5.5 kHz */
        int h = db_to_h(bin_db(k)), bar = (int)(k * SCOPE_BARS / 128u);
        if (h > out[bar])
            out[bar] = (uint8_t)h;
    }
    return 1;
}

int scope_harmonics(scope_t *s, float f0, uint8_t out[SCOPE_HARM])
{
    uint32_t i;
    for (i = 0; i < SCOPE_HARM; i++)
        out[i] = 0;
    if (f0 < 20.0f || !run_fft(s))
        return 0;
    for (i = 0; i < SCOPE_HARM; i++) {   /* h 배음 자리에서 가장 센 칸 */
        float c = f0 * (float)(i + 1u) * (1024.0f / 44100.0f);
        int k0 = (int)(c + 0.5f), k, h = 0, wd = f0 >= 200.0f ? 1 : 0;   /* 낮은 음은 이웃 배음이 가까워 가운데 한 칸만 본다 */
        for (k = k0 - wd; k <= k0 + wd; k++)
            if (k >= 1 && k < (int)(FN / 2u)) {
                int v = db_to_h(bin_db((uint32_t)k));
                if (v > h)
                    h = v;
            }
        out[i] = (uint8_t)h;
    }
    return 1;
}
