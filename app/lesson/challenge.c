/* SPDX-License-Identifier: MPL-2.0 */
#include "challenge.h"
#include "fastmath.h"

static float absf(float x) { return x < 0.0f ? -x : x; }

int chal_score(const fm_patch_t *t, const fm_patch_t *u)
{
    float e = 0.0f;
    int k;
    if (t->algo != u->algo)
        e += 1.0f;
    e += 0.05f * absf((float)t->feedback - (float)u->feedback);
    for (k = 0; k < 6; k++) {
        const fm_op_t *a = &t->op[k], *b = &u->op[k];
        float w = (float)(a->level > b->level ? a->level : b->level) * (1.0f / 99.0f), dl, dr = 0.0f, dd;
        if (w <= 0.0f)
            continue;
        dl = absf((float)a->level - (float)b->level) * (1.0f / 40.0f);
        if (dl > 1.0f)
            dl = 1.0f;
        if (a->ratio_x100 != b->ratio_x100) {
            dr = absf(fm_log2f((float)a->ratio_x100 / (float)b->ratio_x100)) * 0.5f;
            if (dr > 1.0f)
                dr = 1.0f;
        }
        dd = absf((float)a->detune - (float)b->detune) * (1.0f / 14.0f);
        e += w * (0.5f * dl + 0.4f * dr + 0.1f * dd);
    }
    if (e > 1.0f)
        e = 1.0f;
    return (int)(100.0f * (1.0f - e) + 0.5f);
}

static uint32_t next(uint32_t *r)
{
    *r = *r * 1664525u + 1013904223u;
    return *r >> 8;
}

void chal_make_start(fm_patch_t *p)
{
    fm_patch_init(p);
    p->algo = 0;
    p->op[1].ratio_x100 = 100;
    p->op[1].level = 50;
}

void chal_make_target(fm_patch_t *p, uint32_t *rng)
{
    static const uint16_t CAR[4] = {100, 150, 200, 300};
    fm_patch_init(p);
    p->algo = 0;
    p->op[0].ratio_x100 = CAR[next(rng) % 4u];
    p->op[1].ratio_x100 = (uint16_t)(50u * (1u + next(rng) % 12u));
    p->op[1].level = (uint8_t)(30u + next(rng) % 56u);
}
