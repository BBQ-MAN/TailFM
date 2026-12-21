/* SPDX-License-Identifier: MPL-2.0 */
/* 6오퍼레이터·32알고리즘 FM 엔진. 설명은 fm_engine.h.
 *
 * 알고리즘 표 ALG[][]: Google music-synthesizer-for-android (MSFA, Apache-2.0, Copyright 2012 Google Inc.)의
 * FmCore::algorithms 와 같은 데이터(DX7 알고리즘 도표를 비트로 적은 것). 줄 = 알고리즘, 칸 = 계산 순서(오퍼레이터 6 → 1).
 * 비트: 0-1 출력 버스(0 = 소리 출력), 2 = 버스에 더하기, 4-5 입력 버스, 6 = 피드백 입력, 7 = 피드백 출력.
 * 나머지 코드는 이 프로젝트가 새로 썼다. */
#include "fm_engine.h"
#include "fastmath.h"

#define SIN_N 2048u
#define F_ADD 4u
#define F_FBIN 0x40u
#define F_FBOUT 0x80u

static const uint8_t ALG[32][6] = {
    {0xc1, 0x11, 0x11, 0x14, 0x01, 0x14}, {0x01, 0x11, 0x11, 0x14, 0xc1, 0x14}, {0xc1, 0x11, 0x14, 0x01, 0x11, 0x14},
    {0x41, 0x11, 0x94, 0x01, 0x11, 0x14}, {0xc1, 0x14, 0x01, 0x14, 0x01, 0x14}, {0x41, 0x94, 0x01, 0x14, 0x01, 0x14},
    {0xc1, 0x11, 0x05, 0x14, 0x01, 0x14}, {0x01, 0x11, 0xc5, 0x14, 0x01, 0x14}, {0x01, 0x11, 0x05, 0x14, 0xc1, 0x14},
    {0x01, 0x05, 0x14, 0xc1, 0x11, 0x14}, {0xc1, 0x05, 0x14, 0x01, 0x11, 0x14}, {0x01, 0x05, 0x05, 0x14, 0xc1, 0x14},
    {0xc1, 0x05, 0x05, 0x14, 0x01, 0x14}, {0xc1, 0x05, 0x11, 0x14, 0x01, 0x14}, {0x01, 0x05, 0x11, 0x14, 0xc1, 0x14},
    {0xc1, 0x11, 0x02, 0x25, 0x05, 0x14}, {0x01, 0x11, 0x02, 0x25, 0xc5, 0x14}, {0x01, 0x11, 0x11, 0xc5, 0x05, 0x14},
    {0xc1, 0x14, 0x14, 0x01, 0x11, 0x14}, {0x01, 0x05, 0x14, 0xc1, 0x14, 0x14}, {0x01, 0x14, 0x14, 0xc1, 0x14, 0x14},
    {0xc1, 0x14, 0x14, 0x14, 0x01, 0x14}, {0xc1, 0x14, 0x14, 0x01, 0x14, 0x04}, {0xc1, 0x14, 0x14, 0x14, 0x04, 0x04},
    {0xc1, 0x14, 0x14, 0x04, 0x04, 0x04}, {0xc1, 0x05, 0x14, 0x01, 0x14, 0x04}, {0x01, 0x05, 0x14, 0xc1, 0x14, 0x04},
    {0x04, 0xc1, 0x11, 0x14, 0x01, 0x14}, {0xc1, 0x14, 0x01, 0x14, 0x04, 0x04}, {0x04, 0xc1, 0x11, 0x14, 0x04, 0x04},
    {0xc1, 0x14, 0x04, 0x04, 0x04, 0x04}, {0xc4, 0x04, 0x04, 0x04, 0x04, 0x04},
};

/* ---- 표 ---- */
static int16_t SIN_T[SIN_N + 1];
static float RSPEED[100], RINV[100];
static uint8_t ALG_CAR[32], ALG_SPLIT[32];
static uint8_t tables_ready;

static void tables_init(void)
{
    uint32_t i;
    int a, k;
    if (tables_ready)
        return;
    for (i = 0; i <= SIN_N; i++) {
        float s = 32767.0f * fm_sin_turns((float)i * (1.0f / (float)SIN_N));
        SIN_T[i] = (int16_t)(s < 0.0f ? s - 0.5f : s + 0.5f);
    }
    for (i = 0; i < 100u; i++) {            /* 속도: R 이 8 오르면 두 배, R=0 은 초당 1.5 레벨 */
        RSPEED[i] = 1.5f * fm_exp2f((float)i * 0.125f);
        RINV[i] = 1.0f / RSPEED[i];
    }
    for (a = 0; a < 32; a++) {
        uint8_t car = 0;
        for (k = 0; k < 6; k++) {
            uint8_t f = ALG[a][k];
            if ((f & 3u) == 0u)
                car |= (uint8_t)(1u << (5 - k));         /* 계산 순서 k = 오퍼레이터 6-k, 비트는 오퍼레이터-1 */
        }
        ALG_CAR[a] = car;
        ALG_SPLIT[a] = 0;
        for (k = 0; k < 6; k++)                          /* 피드백 입출력이 서로 다른 오퍼레이터에 걸린 알고리즘 */
            if (((ALG[a][k] & F_FBIN) != 0u) != ((ALG[a][k] & F_FBOUT) != 0u))
                ALG_SPLIT[a] = 1;
    }
    tables_ready = 1;
}

float fm_rate_speed(int rate) { tables_init(); return RSPEED[rate < 0 ? 0 : rate > 99 ? 99 : rate]; }
float fm_level_gain(int level) { return level <= 0 ? 0.0f : fm_exp2f((float)(level - 99) * 0.125f); }

/* ---- 알고리즘 정보 ---- */
uint8_t fm_alg_carriers(int algo) { tables_init(); return ALG_CAR[algo & 31]; }

uint8_t fm_alg_sources(int algo, int op)
{
    uint8_t bus[3] = {0, 0, 0};
    int k;
    algo &= 31;
    for (k = 0; k < 6; k++) {
        uint8_t f = ALG[algo][k], me = (uint8_t)(1u << (5 - k)), in = (f >> 4) & 3u, out = f & 3u;
        if (5 - k == op)
            return in ? bus[in] : 0;
        if (f & F_ADD)
            bus[out] |= me;
        else
            bus[out] = me;
    }
    return 0;
}

int fm_alg_feedback_op(int algo)
{
    int k;
    for (k = 0; k < 6; k++)
        if (ALG[algo & 31][k] & F_FBIN)
            return 5 - k;
    return -1;
}

/* ---- 패치 ---- */
void fm_patch_init(fm_patch_t *p)
{
    int i;
    p->algo = 31;
    p->feedback = 0;
    p->transpose = 0;
    p->pad = 0;
    for (i = 0; i < 6; i++) {
        fm_op_t *o = &p->op[i];
        o->ratio_x100 = 100;
        o->detune = 0;
        o->level = i == 0 ? 99 : 0;
        o->vel_sens = 0;
        o->pad = 0;
        o->eg.r[0] = o->eg.r[1] = o->eg.r[2] = o->eg.r[3] = 99;
        o->eg.l[0] = o->eg.l[1] = o->eg.l[2] = 99;
        o->eg.l[3] = 0;
    }
}

int fm_patch_from_dx7(fm_patch_t *p, const uint8_t v[128])
{
    int i, unsupported = 0;
    if ((v[110] & 0x7Fu) > 31u)
        return -1;
    for (i = 0; i < 6; i++) {
        const uint8_t *o = v + 17 * i;          /* 먼저 들어 있는 것이 오퍼레이터 6 */
        fm_op_t *d = &p->op[5 - i];
        int k, coarse = (o[15] >> 1) & 31, fine = o[16] & 127, ratio;
        for (k = 0; k < 4; k++) {
            d->eg.r[k] = (uint8_t)(o[k] > 99 ? 99 : o[k]);
            d->eg.l[k] = (uint8_t)(o[4 + k] > 99 ? 99 : o[4 + k]);
        }
        d->level = (uint8_t)(o[14] > 99 ? 99 : o[14]);
        d->vel_sens = (o[13] >> 2) & 7u;
        d->detune = (int8_t)(((o[12] >> 3) & 15) - 7);
        d->pad = 0;
        ratio = (coarse == 0 ? 50 : coarse * 100) * (100 + (fine > 99 ? 99 : fine)) / 100;
        d->ratio_x100 = (uint16_t)ratio;
        if (o[15] & 1u)
            unsupported++;                      /* 고정 주파수 모드 */
    }
    p->algo = v[110] & 31u;
    p->feedback = v[111] & 7u;
    p->transpose = (int8_t)((int)(v[117] > 48 ? 48 : v[117]) - 24);
    p->pad = 0;
    return unsupported;
}

/* ---- 파라미터 보간: 목표(patch)를 향해 지금 값(*_cur)을 구간마다 지수적으로 따라가게 한다 ---- */
#define PARAM_ALPHA 0.0587f                     /* 32표본(0.73 ms)마다 목표와의 거리의 5.9 % 를 좁힌다 = 시간 상수 약 12 ms */

static float lvgain_f(float lv) { return lv <= 0.0f ? 0.0f : fm_exp2f((lv - 99.0f) * 0.125f); }
static float fb_target(const fm_engine_t *e) { return e->patch.feedback ? 256.0f * (float)(1u << e->patch.feedback) : 0.0f; }

static void params_den(fm_engine_t *e)
{
    uint8_t car = ALG_CAR[e->patch.algo];
    int k;
    e->den = 0.0f;
    for (k = 0; k < 6; k++)
        if ((car >> k) & 1)
            e->den += lvgain_f(e->lvl_cur[k]);
}

static void params_snap(fm_engine_t *e)
{
    int k;
    for (k = 0; k < 6; k++) {
        e->opf_cur[k] = e->opf[k];
        e->lvl_cur[k] = (float)e->patch.op[k].level;
    }
    e->fb_cur = fb_target(e);
    params_den(e);
}

static float follow(float cur, float target, float a, float eps)
{
    float d = target - cur;
    return (d < eps && d > -eps) ? target : cur + d * a;
}

static void params_step(fm_engine_t *e, uint32_t n)
{
    float a = PARAM_ALPHA * (float)n * (1.0f / (float)FM_SUB);
    int k;
    for (k = 0; k < 6; k++) {
        e->opf_cur[k] = follow(e->opf_cur[k], e->opf[k], a, 1e-4f * e->opf[k]);
        e->lvl_cur[k] = follow(e->lvl_cur[k], (float)e->patch.op[k].level, a, 0.02f);
    }
    e->fb_cur = follow(e->fb_cur, fb_target(e), a, 0.5f);
    params_den(e);
}

void fm_set_patch(fm_engine_t *e, const fm_patch_t *p)
{
    int i;
    e->patch = *p;
    if (e->patch.algo > 31)
        e->patch.algo = 31;
    if (e->patch.feedback > 7)
        e->patch.feedback = 7;
    for (i = 0; i < 6; i++) {
        fm_op_t *o = &e->patch.op[i];
        if (o->ratio_x100 < 50)
            o->ratio_x100 = 50;
        if (o->level > 99)
            o->level = 99;
        if (o->detune < -7)
            o->detune = -7;
        if (o->detune > 7)
            o->detune = 7;
        if (o->vel_sens > 7)
            o->vel_sens = 7;
        e->opf[i] = (float)o->ratio_x100 * 0.01f * fm_exp2f((float)o->detune * (2.0f / 1200.0f));
    }
    tables_init();
    for (i = 0; i < FM_NVOICE; i++)
        if (e->v[i].active)
            return;                                  /* 소리 나는 음이 있으면 부드럽게 따라간다 */
    params_snap(e);                                  /* 없으면 바로 맞춘다 */
}

/* ---- 연산 커널(블록) ---- */
static inline int32_t sin_q15(uint32_t ph)
{
    uint32_t i = ph >> 21, f = (ph >> 11) & 1023u;
    int32_t a = SIN_T[i], b = SIN_T[i + 1u];
    return a + (((b - a) * (int32_t)f) >> 10);
}

/* 위상 += inc. 입력(변조) in 이 있으면 위상에 더한다(Q15 한 단위 = 2 주기/32768). add: 출력 버스에 더하기 */
static void run_op(uint32_t *php, uint32_t inc, int32_t *gp, int32_t gstep, const int32_t *in, int32_t *out, int add, uint32_t n)
{
    uint32_t ph = *php, i;
    int32_t g = *gp;
    if (in) {
        if (add)
            for (i = 0; i < n; i++, ph += inc) {
                g += gstep;
                out[i] += (sin_q15(ph + ((uint32_t)in[i] << 18)) * (g >> 12)) >> 15;
            }
        else
            for (i = 0; i < n; i++, ph += inc) {
                g += gstep;
                out[i] = (sin_q15(ph + ((uint32_t)in[i] << 18)) * (g >> 12)) >> 15;
            }
    } else if (add) {
        for (i = 0; i < n; i++, ph += inc) {
            g += gstep;
            out[i] += (sin_q15(ph) * (g >> 12)) >> 15;
        }
    } else {
        for (i = 0; i < n; i++, ph += inc) {
            g += gstep;
            out[i] = (sin_q15(ph) * (g >> 12)) >> 15;
        }
    }
    *php = ph;
    *gp = g;
}

/* 자기 자신에게 피드백이 걸린 오퍼레이터: 직전 두 출력의 평균이 위상을 민다(피드백 7 에서 최대 ±0.5 주기) */
static void run_op_fb(uint32_t *php, uint32_t inc, int32_t *gp, int32_t gstep, const int32_t *in, int32_t *out, int add, uint32_t n,
                      int32_t *y0p, int32_t *y1p, uint32_t fbm)
{
    uint32_t ph = *php, i;
    int32_t g = *gp, y0 = *y0p, y1 = *y1p;
    for (i = 0; i < n; i++, ph += inc) {
        uint32_t m = (uint32_t)(y0 + y1) * fbm;     /* 곱셈 계수(256 × 2^피드백, 위상은 2^32 로 감기므로 넘쳐도 된다) */
        int32_t o;
        if (in)
            m += (uint32_t)in[i] << 18;
        g += gstep;
        o = (sin_q15(ph + m) * (g >> 12)) >> 15;
        y0 = y1;
        y1 = o;
        if (add)
            out[i] += o;
        else
            out[i] = o;
    }
    *php = ph;
    *gp = g;
    *y0p = y0;
    *y1p = y1;
}

/* ---- 엔벨로프 ---- */
static void eg_start(fm_voice_t *v, const fm_op_t *o, int k)
{
    v->lvl[k] = (float)o->eg.l[3];                 /* 눌렀을 때 L4 에서 출발한다 */
    v->st[k] = 0;
}

static void eg_advance(fm_voice_t *v, const fm_op_t *o, int k, float dt)
{
    float t = dt;
    int guard = 4;
    while (t > 0.0f && guard-- > 0) {
        uint8_t st = v->st[k];
        float target, dist, need;
        int r;
        if (st >= 4u)
            return;                                 /* 유지 중이거나 끝 */
        target = (float)o->eg.l[st];
        r = v->hush && st == 3u ? 99 : o->eg.r[st];
        dist = target - v->lvl[k];
        if (dist < 0.0f)
            dist = -dist;
        need = dist * RINV[r];
        if (need <= t) {
            v->lvl[k] = target;
            t -= need;
            v->st[k] = st == 2u ? 4u : st == 3u ? 5u : (uint8_t)(st + 1u);
        } else {
            v->lvl[k] += (target > v->lvl[k] ? 1.0f : -1.0f) * RSPEED[r] * t;
            t = 0.0f;
        }
    }
}

/* 지금 레벨에서 이득(0..1) */
static float op_gain(const fm_engine_t *e, const fm_voice_t *v, int k)
{
    const fm_op_t *o = &e->patch.op[k];
    float exp8, lv = e->lvl_cur[k];
    if (lv <= 0.0f)
        return 0.0f;
    exp8 = lv + v->lvl[k] - 198.0f - (float)o->vel_sens * (float)(127 - v->vel) * (4.0f / 127.0f);
    if (exp8 < -120.0f)
        return 0.0f;
    return fm_exp2f(exp8 * 0.125f);
}

static void voice_start(fm_engine_t *e, fm_voice_t *v, uint8_t note, uint8_t vel)
{
    int k;
    v->note = note;
    v->vel = vel;
    v->gate = 1;
    v->active = 1;
    v->steal = 0;
    v->hush = 0;
    v->age = 0;
    v->off_age = 0;
    v->vgain = 1.0f;
    v->scale = 1.0f / (e->den > 1.0f ? e->den : 1.0f);
    v->fy0 = v->fy1 = 0;
    v->freq = 440.0f * fm_exp2f(((float)note + (float)e->patch.transpose - 69.0f) * (1.0f / 12.0f));
    for (k = 0; k < 6; k++) {
        v->ph[k] = 0;
        eg_start(v, &e->patch.op[k], k);
        v->gain[k] = (int32_t)(op_gain(e, v, k) * 134217728.0f);
    }
}

void fm_engine_init(fm_engine_t *e)
{
    uint32_t i;
    fm_patch_t p;
    tables_init();
    for (i = 0; i < sizeof *e; i++)
        ((uint8_t *)e)[i] = 0;
    e->agc = 1.0f;
    e->nvoice = FM_NVOICE;
    fm_patch_init(&p);
    fm_set_patch(e, &p);
}

void fm_set_voices(fm_engine_t *e, int n) { e->nvoice = (uint8_t)(n < 1 ? 1 : n > FM_NVOICE ? FM_NVOICE : n); }

void fm_note_on(fm_engine_t *e, uint8_t note, uint8_t vel)
{
    int i, pick = -1;
    uint32_t best = 0;
    if (vel == 0)
        vel = 1;
    if (vel > 127)
        vel = 127;
    for (i = 0; i < e->nvoice; i++)
        if (e->v[i].active && e->v[i].gate)
            break;
    if (i == FM_NVOICE)
        params_snap(e);                             /* 누르고 있는 음이 없으면(놓은 여운만 있어도) 새 음은 목표 값 그대로 시작 */
    for (i = 0; i < e->nvoice; i++)                 /* 같은 음이 눌려 있으면 그 소리를 다시 */
        if (e->v[i].active && e->v[i].gate && e->v[i].note == note && !e->v[i].steal) {
            voice_start(e, &e->v[i], note, vel);
            return;
        }
    for (i = 0; i < e->nvoice; i++)
        if (!e->v[i].active) {
            voice_start(e, &e->v[i], note, vel);
            return;
        }
    for (i = 0; i < e->nvoice; i++) {               /* 모두 쓰는 중: 놓인 것 중 가장 오래된 것, 없으면 가장 오래된 것 */
        uint32_t score = e->v[i].age + (e->v[i].gate ? 0u : 0x40000000u);
        if (e->v[i].steal)
            continue;
        if (pick < 0 || score > best) {
            pick = i;
            best = score;
        }
    }
    if (pick < 0)
        pick = 0;
    e->v[pick].steal = 1;                           /* 짧게 줄인 뒤 새 음으로 */
    e->v[pick].pnote = note;
    e->v[pick].pvel = vel;
}

void fm_note_off(fm_engine_t *e, uint8_t note)
{
    int i, k;
    for (i = 0; i < FM_NVOICE; i++) {
        fm_voice_t *v = &e->v[i];
        if (v->steal && v->pnote == note) {         /* 아직 시작도 못 한 음: 취소 */
            v->steal = 0;
            continue;
        }
        if (v->active && v->gate && v->note == note) {
            v->gate = 0;
            v->off_age = 0;
            for (k = 0; k < 6; k++)
                v->st[k] = 3;
        }
    }
}

void fm_hush(fm_engine_t *e)
{
    int i;
    for (i = 0; i < FM_NVOICE; i++)
        if (e->v[i].active) {
            if (e->v[i].gate)
                fm_note_off(e, e->v[i].note);
            e->v[i].hush = 1;
        }
}

void fm_all_notes_off(fm_engine_t *e)
{
    int i;
    for (i = 0; i < FM_NVOICE; i++)
        if (e->v[i].active && e->v[i].gate)
            fm_note_off(e, e->v[i].note);
}

void fm_panic(fm_engine_t *e)
{
    int i;
    for (i = 0; i < FM_NVOICE; i++) {
        e->v[i].active = 0;
        e->v[i].gate = 0;
        e->v[i].steal = 0;
    }
}

int fm_active_voices(const fm_engine_t *e)
{
    int i, n = 0;
    for (i = 0; i < FM_NVOICE; i++)
        n += e->v[i].active;
    return n;
}

int fm_probe(const fm_engine_t *e, int op, float *gain, float *lvl, int *stage)
{
    int i, best = -1;
    uint32_t age = 0xFFFFFFFFu;
    for (i = 0; i < FM_NVOICE; i++)
        if (e->v[i].active && e->v[i].age <= age) {
            age = e->v[i].age;
            best = i;
        }
    if (best < 0 || op < 0 || op > 5)
        return 0;
    *gain = (float)e->v[best].gain[op] * (1.0f / 134217728.0f);
    *lvl = e->v[best].lvl[op];
    *stage = e->v[best].st[op];
    return 1;
}

float fm_last_freq(const fm_engine_t *e)
{
    int i, best = -1;
    uint32_t age = 0xFFFFFFFFu;
    for (i = 0; i < FM_NVOICE; i++)
        if (e->v[i].active && e->v[i].age <= age) {
            age = e->v[i].age;
            best = i;
        }
    return best < 0 ? 0.0f : e->v[best].freq;
}

/* ---- 소리 한 구간(n <= FM_SUB 표본) ---- */
static void voice_sub(fm_engine_t *e, fm_voice_t *v, uint32_t n)
{
    int32_t b0[FM_SUB], b1[FM_SUB], b2[FM_SUB], gt[6], gs[6];
    int32_t *bus[3];
    uint8_t on[6];
    const uint8_t *alg = ALG[e->patch.algo];
    float dt = (float)n * (1.0f / (float)FM_RATE);
    uint32_t i, k;
    uint8_t car = ALG_CAR[e->patch.algo];
    int quiet = 1;
    bus[0] = b0; bus[1] = b1; bus[2] = b2;

    for (k = 0; k < 6u; k++) {                      /* 엔벨로프를 한 구간 진행하고 이득·주파수를 정한다 */
        float inc;
        eg_advance(v, &e->patch.op[k], (int)k, dt);
        gt[k] = (int32_t)(op_gain(e, v, (int)k) * 134217728.0f);
        gs[k] = n == FM_SUB ? (gt[k] - v->gain[k]) >> 5 : (gt[k] - v->gain[k]) / (int32_t)n;
        on[k] = (uint8_t)(((v->gain[k] >> 12) >= 2) || ((gt[k] >> 12) >= 2));
        inc = v->freq * e->opf_cur[k] * (4294967296.0f / (float)FM_RATE);
        v->inc[k] = inc >= 4294967040.0f ? 4294967040u : (uint32_t)inc;
        if (((car >> k) & 1u) && (gt[k] >> 12) >= 8)
            quiet = 0;
    }
    if (!v->gate) {                                 /* 놓은 뒤 반송파가 다 잦아들면(또는 20 초 넘으면) 끝 */
        v->off_age++;
        if (quiet || v->off_age > 20u * FM_RATE / FM_SUB) {
            if (v->steal)                           /* 훔치려던 소리가 먼저 끝났으면 바로 새 음으로 */
                voice_start(e, v, v->pnote, v->pvel);
            else
                v->active = 0;
            return;
        }
    }
    for (i = 0; i < n; i++)
        b0[i] = b1[i] = b2[i] = 0;

    if (ALG_SPLIT[e->patch.algo]) {                 /* 표본마다 계산(피드백 고리가 두 오퍼레이터에 걸린 알고리즘) */
        uint32_t fbm = (uint32_t)e->fb_cur;
        int32_t g[6];
        for (k = 0; k < 6u; k++)
            g[k] = v->gain[k];
        for (i = 0; i < n; i++) {
            int32_t bs[3] = {0, 0, 0};
            for (k = 0; k < 6u; k++) {
                uint32_t f = alg[k], op = 5u - k, inb = (f >> 4) & 3u, outb = f & 3u;
                int32_t o;
                if (!on[op]) {
                    v->ph[op] += v->inc[op];
                    g[op] += gs[op];
                    if (!(f & F_ADD))
                        bs[outb] = 0;
                    continue;
                }
                {
                    uint32_t m = inb ? (uint32_t)bs[inb] << 18 : 0u;
                    if ((f & F_FBIN) && fbm)
                        m += (uint32_t)(v->fy0 + v->fy1) * fbm;
                    g[op] += gs[op];
                    o = (sin_q15(v->ph[op] + m) * (g[op] >> 12)) >> 15;
                    v->ph[op] += v->inc[op];
                }
                if (f & F_FBOUT) {
                    v->fy0 = v->fy1;
                    v->fy1 = o;
                }
                if (f & F_ADD)
                    bs[outb] += o;
                else
                    bs[outb] = o;
            }
            b0[i] = bs[0];
        }
    } else {
        for (k = 0; k < 6u; k++) {
            uint32_t f = alg[k], op = 5u - k, inb = (f >> 4) & 3u, outb = f & 3u;
            int32_t *out = bus[outb];
            const int32_t *in = inb ? bus[inb] : 0;
            int add = (f & F_ADD) != 0u;
            if (!on[op]) {
                v->ph[op] += v->inc[op] * n;
                if (!add)
                    for (i = 0; i < n; i++)
                        out[i] = 0;
                continue;
            }
            if ((f & (F_FBIN | F_FBOUT)) == (F_FBIN | F_FBOUT) && (uint32_t)e->fb_cur)
                run_op_fb(&v->ph[op], v->inc[op], &v->gain[op], gs[op], in, out, add, n, &v->fy0, &v->fy1, (uint32_t)e->fb_cur);
            else
                run_op(&v->ph[op], v->inc[op], &v->gain[op], gs[op], in, out, add, n);
        }
    }
    for (k = 0; k < 6u; k++)
        v->gain[k] = gt[k];

    {   /* 반송파 출력 레벨의 진폭 합(e->den)으로 나누어(합이 1 보다 크면) 소리 하나의 최대치가 1.0 을 넘지 않게 섞는다.
         * 소리 나는 반송파가 하나뿐이면 그대로(1.0), 오르간처럼 여럿이면 합쳐서 1.0. 레벨을 올리면 부드럽게 따라 바뀐다.
         * 훔치는 중이면 이득을 줄인다. 크기는 구간 안에서 지난 값에서 새 값까지 선형으로 보간한다(계단 방지) */
        float sc = v->scale, sc1 = v->vgain / (e->den > 1.0f ? e->den : 1.0f), ds = (sc1 - sc) * (1.0f / (float)n);
        if (v->steal) {
            v->vgain -= 0.5f;
            if (v->vgain <= 0.0f) {
                uint8_t pn = v->pnote, pv = v->pvel;
                voice_start(e, v, pn, pv);
            }
        }
        for (i = 0; i < n; i++) {
            sc += ds;
            e->mix[i] += (int32_t)((float)b0[i] * sc);
        }
        v->scale = sc1;
    }
    v->age++;
}

/* 동시에 울리는 소리 수에 따른 자동 이득(화음이 거칠던 결함, D37): 소리 하나는 0.35 FS 로 두고, 소리가 N 개이면 1/√N 로 줄여
 * 합의 최대치가 ±0.7(4화음)·±1.0(8음 전부 같은 위상일 때)을 넘지 않게 한다. 제한기는 0.8 부터만 휜다(진짜 넘칠 때만).
 * 눌린 소리는 1, 놓은 뒤 여운은 0.5 로 센다. 낮추는 것은 빠르게(≈5 ms), 되올리는 것은 느리게(≈150 ms)해 음량이 출렁이지 않게 한다. */
static const float INV_SQRT_HALF[17] = {   /* 1/√(i/2), i = 0..16 (i = 0 은 쓰지 않음) */
    1.0f, 1.0f, 1.0f, 0.8165f, 0.7071f, 0.6325f, 0.5774f, 0.5345f, 0.5f, 0.4714f, 0.4472f, 0.4264f, 0.4082f, 0.3922f, 0.3780f, 0.3651f, 0.3536f};

static float auto_gain_target(const fm_engine_t *e)
{
    int j, half = 0;
    for (j = 0; j < FM_NVOICE; j++)
        if (e->v[j].active)
            half += e->v[j].gate ? 2 : 1;
    return half ? INV_SQRT_HALF[half > 16 ? 16 : half] : 1.0f;
}

void fm_render(fm_engine_t *e, int32_t *lr, uint32_t frames)
{
    uint32_t done = 0;
    while (done < frames) {
        uint32_t n = frames - done < FM_SUB ? frames - done : FM_SUB, i;
        int j;
        float tgt = auto_gain_target(e), g0 = e->agc, g1, dg;
        for (i = 0; i < n; i++)
            e->mix[i] = 0;
        params_step(e, n);
        for (j = 0; j < FM_NVOICE; j++) {
            fm_voice_t *v = &e->v[j];
            if (v->active)
                voice_sub(e, v, n);
        }
        g1 = tgt < g0 ? g0 + (tgt - g0) * 0.13f : g0 + (tgt - g0) * 0.0045f;
        if (!fm_active_voices(e))
            g1 = 1.0f;                              /* 조용해지면 바로 원래 이득으로: 다음 단음이 작게 시작하지 않게 */
        dg = (g1 - g0) * (1.0f / (float)n);
        for (i = 0; i < n; i++) {                   /* 부드러운 제한기: 0.8 까지는 그대로, 그 위는 곡선으로 휘어 ±1.2 에서 1.0 에 닿는다 */
            float x, a, y;
            g0 += dg;
            x = (float)e->mix[i] * (0.35f / 32768.0f) * g0;
            a = x < 0.0f ? -x : x;
            y = a;
            if (a > 0.8f) {
                float s2 = (a - 0.8f) * 2.5f;               /* (a - T) / (2 (1 - T)), T = 0.8 */
                s2 = s2 > 1.0f ? 1.0f : s2;
                y = 0.8f + 0.2f * (2.0f * s2 - s2 * s2);
            }
            y = (x < 0.0f ? -y : y) * 8388607.0f;
            lr[2u * (done + i)] = lr[2u * (done + i) + 1u] = (int32_t)y;
        }
        e->agc = g1;
        done += n;
    }
}
