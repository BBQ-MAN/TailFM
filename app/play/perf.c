/* SPDX-License-Identifier: MPL-2.0 */
#include "perf.h"
#include "fastmath.h"

/* 음계: 근음에서 반음 수(12 음 마스크) */
static const uint16_t SCALE_MASK[SCL_N] = {
    0xFFF,
    (1u << 0) | (1u << 2) | (1u << 4) | (1u << 5) | (1u << 7) | (1u << 9) | (1u << 11),    /* 장음계 */
    (1u << 0) | (1u << 2) | (1u << 3) | (1u << 5) | (1u << 7) | (1u << 8) | (1u << 10),    /* 단음계(자연) */
    (1u << 0) | (1u << 2) | (1u << 4) | (1u << 7) | (1u << 9),                              /* 장조 5음 */
    (1u << 0) | (1u << 3) | (1u << 5) | (1u << 7) | (1u << 10),                             /* 단조 5음 */
    (1u << 0) | (1u << 3) | (1u << 5) | (1u << 6) | (1u << 7) | (1u << 10),                 /* 블루스 */
};

int perf_vel(int curve, int vel)
{
    float x;
    if (vel < 1) vel = 1;
    if (vel > 127) vel = 127;
    x = (float)vel * (1.0f / 127.0f);
    switch (curve) {
    case VC_SOFT: x = fm_sqrtf(x); break;                 /* 약하게 눌러도 큰 소리 */
    case VC_HARD: x = x * x; break;                       /* 세게 눌러야 큰 소리 */
    case VC_FIXED: return 100;
    default: break;
    }
    vel = (int)(x * 127.0f + 0.5f);
    return vel < 1 ? 1 : vel > 127 ? 127 : vel;
}

int perf_in_scale(int scale, int root, int note)
{
    int pc = ((note - root) % 12 + 12) % 12;
    return scale > 0 && scale < SCL_N ? (SCALE_MASK[scale] >> pc) & 1 : 1;
}

int perf_snap(int scale, int root, int note)
{
    int d;
    if (scale <= 0 || scale >= SCL_N)
        return note;
    for (d = 0; d < 12; d++) {                            /* 아래쪽을 먼저 봐서 같은 거리면 낮은 음 */
        if (note - d >= 0 && perf_in_scale(scale, root, note - d)) return note - d;
        if (note + d <= 127 && perf_in_scale(scale, root, note + d)) return note + d;
    }
    return note;
}

int perf_chord(int type, int note, int *out)
{
    static const int8_t IV[PCH_N][PERF_MAX_CHORD] = { {0, 0, 0, 0}, {0, 4, 7, 0}, {0, 3, 7, 0}, {0, 4, 7, 10} };
    static const uint8_t N[PCH_N] = { 1, 3, 3, 4 };
    int i, n = 0;
    if (type < 0 || type >= PCH_N) type = PCH_NONE;
    for (i = 0; i < N[type]; i++)
        if (note + IV[type][i] <= 127)
            out[n++] = note + IV[type][i];
    return n;
}

void perf_cfg_default(perf_cfg_t *c)
{
    c->magic = PERF_CFG_MAGIC;
    c->transpose = 0;
    c->vcurve = c->scale = c->root = c->chord = c->amode = 0;
    c->arate = 3;
    c->aoct = 1;
}

int perf_cfg_valid(const perf_cfg_t *c, int n_amode)
{
    return c->magic == PERF_CFG_MAGIC && c->transpose >= -12 && c->transpose <= 12 && c->vcurve < VC_N && c->scale < SCL_N &&
           c->root < 12 && c->chord < PCH_N && c->amode < n_amode && c->arate < 8 && c->aoct >= 1 && c->aoct <= 4;
}

int perf_cfg_eq(const perf_cfg_t *a, const perf_cfg_t *b)
{
    return a->magic == b->magic && a->transpose == b->transpose && a->vcurve == b->vcurve && a->scale == b->scale && a->root == b->root &&
           a->chord == b->chord && a->amode == b->amode && a->arate == b->arate && a->aoct == b->aoct;
}
