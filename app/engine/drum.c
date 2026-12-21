/* SPDX-License-Identifier: MPL-2.0 */
#include "drum.h"
#include "fastmath.h"

#define SR 44100.0f

typedef struct {
    float f0, f1, p_tau;                 /* 반송파 시작·끝 주파수(Hz), 내려가는 시간 상수(s) */
    float m_ratio, m_idx, i_tau;         /* 변조기 비율, 변조 깊이, 깊이가 줄어드는 시간 상수 */
    float a_tau, tone;                   /* 소리 크기 시간 상수, 톤 세기 */
    float n_gain, n_tau, hp, lp;         /* 잡음 세기·시간 상수, 높은 소리 통과 계수(0 = 없음), 낮은 소리 통과 계수(1 = 없음) */
    float level;                         /* 레인 크기 */
} drum_def_t;

/* 킥·스네어·닫힌 햇·열린 햇·클랩·탐. 직접 정한 값이다(측정 시험이 레인의 무게중심·길이를 확인한다) */
static const drum_def_t DEF[DRUM_LANES] = {
    /* 킥   */ {165.0f, 46.0f, 0.032f, 2.2f, 1.6f, 0.010f, 0.11f, 1.0f, 0.10f, 0.004f, 0.0f, 1.0f, 0.95f},
    /* 스네어 */ {215.0f, 175.0f, 0.030f, 1.6f, 1.2f, 0.030f, 0.075f, 0.55f, 0.85f, 0.110f, 0.14f, 0.28f, 0.62f},
    /* 햇닫 */ {5200.0f, 5200.0f, 1.0f, 1.41f, 5.0f, 0.020f, 0.022f, 0.30f, 1.0f, 0.024f, 0.62f, 1.0f, 0.62f},
    /* 햇열 */ {5200.0f, 5200.0f, 1.0f, 1.41f, 5.0f, 0.060f, 0.140f, 0.30f, 1.0f, 0.160f, 0.62f, 1.0f, 0.60f},
    /* 클랩 */ {1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0.001f, 0.0f, 1.0f, 0.090f, 0.12f, 0.16f, 1.30f},
    /* 탐   */ {150.0f, 92.0f, 0.060f, 1.0f, 0.7f, 0.020f, 0.14f, 1.0f, 0.04f, 0.010f, 0.0f, 1.0f, 0.80f},
};
/* 틀(kit): 음높이 배율, 길이 배율 */
static const float KIT_TUNE[DRUM_KITS] = {1.0f, 0.78f, 1.25f};
static const float KIT_LEN[DRUM_KITS] = {1.0f, 1.45f, 0.6f};

static float coef(float tau) { return fm_expf(-1.0f / (tau * SR)); }

void drum_init(drum_t *d)
{
    uint32_t i;
    for (i = 0; i < sizeof *d; i++)
        ((uint8_t *)d)[i] = 0;
    d->rng = 0x1234567u;
}

void drum_set_kit(drum_t *d, int kit) { d->kit = (uint8_t)(kit < 0 || kit >= DRUM_KITS ? 0 : kit); }

void drum_hit(drum_t *d, int lane, int vel)
{
    drum_voice_t *v;
    if (lane < 0 || lane >= DRUM_LANES)
        return;
    if (lane == DR_HAT_C)
        d->v[DR_HAT_O].active = 0;                 /* 닫힌 햇이 열린 햇을 끊는다 */
    v = &d->v[lane];
    v->ph_c = v->ph_m = 0.0f;
    v->env_a = v->env_p = v->env_i = v->env_n = 1.0f;
    v->lp1 = v->lp2 = 0.0f;
    v->age = 0;
    v->gain = (float)(vel < 1 ? 1 : vel > 127 ? 127 : vel) * (1.0f / 127.0f);
    v->active = 1;
}

void drum_stop(drum_t *d)
{
    int i;
    for (i = 0; i < DRUM_LANES; i++)
        d->v[i].active = 0;
}

int drum_active(const drum_t *d)
{
    int i, n = 0;
    for (i = 0; i < DRUM_LANES; i++)
        n += d->v[i].active;
    return n;
}

static float noise(drum_t *d)
{
    uint32_t x = d->rng;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    d->rng = x;
    return (float)(int32_t)x * (1.0f / 2147483648.0f);
}

void drum_render(drum_t *d, int32_t *lr, uint32_t frames)
{
    uint32_t i;
    int l;
    for (i = 0; i < frames; i++)
        lr[2u * i] = lr[2u * i + 1u] = 0;
    for (l = 0; l < DRUM_LANES; l++) {
        drum_voice_t *v = &d->v[l];
        const drum_def_t *D = &DEF[l];
        float tune = KIT_TUNE[d->kit], len = KIT_LEN[d->kit];
        float ca, cp, ci, cn, hp, lp, f0, f1, inc_m;
        if (!v->active)
            continue;
        ca = coef(D->a_tau * len);
        cp = coef(D->p_tau * len);
        ci = coef(D->i_tau);
        cn = coef(D->n_tau * len);
        hp = D->hp;
        lp = D->lp;
        f0 = D->f0 * (l == DR_KICK || l == DR_TOM || l == DR_SNARE ? tune : 1.0f);
        f1 = D->f1 * (l == DR_KICK || l == DR_TOM || l == DR_SNARE ? tune : 1.0f);
        inc_m = D->m_ratio;
        for (i = 0; i < frames; i++) {
            float fr = f1 + (f0 - f1) * v->env_p, y, n, mod, env_n;
            float inc = fr * (1.0f / SR);
            mod = D->m_idx * v->env_i * fm_sin_turns(v->ph_m);
            y = D->tone * v->env_a * fm_sin_turns(v->ph_c + mod * 0.159155f);
            v->ph_c += inc;
            v->ph_m += inc * inc_m;
            v->ph_c -= fm_floorf(v->ph_c);
            v->ph_m -= fm_floorf(v->ph_m);
            n = noise(d);
            if (hp > 0.0f) {                       /* 높은 소리만: 낮은 소리 성분(lp1)을 뺀다 */
                v->lp1 += hp * (n - v->lp1);
                n -= v->lp1;
            }
            if (lp < 1.0f) {                       /* 높은 소리를 깎는다 */
                v->lp2 += lp * (n - v->lp2);
                n = v->lp2;
            }
            env_n = v->env_n;
            if (l == DR_CLAP)                      /* 세 번 겹친 박수(0·11·22 ms, 각각 4 ms 로 사라짐) 뒤에 꼬리 */
                env_n = v->age < 1458u ? fm_expf(-(float)(v->age % 486u) * (1.0f / (0.004f * SR))) : v->env_n;
            y += D->n_gain * env_n * n;
            lr[2u * i] += (int32_t)(y * v->gain * D->level * 8388607.0f * 0.7f);
            v->env_a *= ca;
            v->env_p *= cp;
            v->env_i *= ci;
            v->env_n *= cn;
            v->age++;
            if (v->env_a < 1e-3f && v->env_n < 1e-3f) {
                v->active = 0;
                break;
            }
        }
    }
    for (i = 0; i < frames; i++)
        lr[2u * i + 1u] = lr[2u * i];
}
