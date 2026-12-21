/* SPDX-License-Identifier: MPL-2.0 */
#include "groove.h"

#define FP 16

/* (기기에는 libc 가 없다) */
static void zero(void *p, unsigned n)
{
    uint8_t *b = (uint8_t *)p;
    while (n--)
        *b++ = 0;
}
#define INF ((int64_t)1 << 60)

int64_t groove_step_fp(int bpm) { return (((int64_t)GV_SR * 15) << FP) / bpm; }   /* 60/bpm/4 초 */

void groove_pat_clear(gpat_t *p) {
    zero(p, sizeof *p);
    p->len = 16; p->tempo = 120; p->swing = 50; p->chord_type = CH_NONE;
    p->patch[0] = 0; p->patch[1] = 0; p->patch[2] = 0; p->origin = 0xFF;
}

int groove_pat_valid(const gpat_t *p) {
    int t, s;
    if (!(p->len == 8 || p->len == 16 || p->len == 32)) return 0;
    if (p->tempo < 40 || p->tempo > 240 || p->swing < 50 || p->swing > 75 || p->chord_type >= CH_N) return 0;
    for (t = 0; t < GV_NOTE_TRACKS; t++)
        for (s = 0; s < GV_MAXSTEP; s++)
            if (p->n[t][s].len > 32 || p->n[t][s].note > 127 || p->n[t][s].vel > 127) return 0;
    return 1;
}

void groove_init(groove_t *g) {
    int i;
    zero(g, sizeof *g);
    for (i = 0; i < GV_NPAT; i++) groove_pat_clear(&g->pat[i]);
    g->pending = -1; g->played = -1; g->rec_len = 1; g->chain_len = 1;
    g->step_cd = g->tick_cd = INF;
}

static const gpat_t *cp(const groove_t *g) { return &g->pat[g->cur]; }
static int bpm_of(const groove_t *g) { return cp(g)->tempo; }

int groove_audible(const groove_t *g, int t) {
    if (g->solo) return (g->solo >> t) & 1;
    return !((g->mute >> t) & 1);
}

static void emit(gsink_t s, void *ctx, int type, int track, int a, int b) {
    gev_t e; e.type = (uint8_t)type; e.track = (uint8_t)track; e.a = (uint8_t)a; e.b = (uint8_t)b;
    if (s) s(ctx, &e);
}

void groove_release_track(groove_t *g, int track, gsink_t s, void *ctx) {
    int t = track - 1, i;
    if (t < 0 || t >= GV_NOTE_TRACKS) return;
    for (i = 0; i < g->nheld[t]; i++) emit(s, ctx, GE_OFF, track, g->held[t][i], 0);
    g->nheld[t] = 0; g->gate[t] = 0;
}

static const int8_t CHORD_IV[CH_N][4] = { {0,0,0,0}, {0,4,7,0}, {0,3,7,0}, {0,4,7,10} };
static const uint8_t CHORD_N[CH_N] = { 1, 3, 3, 4 };

/* 한 단계를 친다: 먼저 끝날 음을 끄고, 새 음을 켠다 */
static void fire_step(groove_t *g, gsink_t s, void *ctx) {
    const gpat_t *p = cp(g);
    int st = g->step, t, k;
    for (t = 0; t < GV_NOTE_TRACKS; t++)
        if (g->gate[t] && --g->gate[t] == 0) groove_release_track(g, t + 1, s, ctx);
    if (groove_audible(g, GT_DRUM)) {
        uint8_t m = p->drum[st];
        for (k = 0; k < 6; k++)
            if (m & (1 << k)) emit(s, ctx, GE_DRUM, GT_DRUM, k, (m & GV_ACCENT) ? 127 : 90);
    }
    for (t = 0; t < GV_NOTE_TRACKS; t++) {
        const gstep_t *n = &p->n[t][st];
        if (!n->len || !groove_audible(g, t + 1)) continue;
        groove_release_track(g, t + 1, s, ctx);                 /* 같은 트랙의 앞 음은 여기서 자른다 */
        if (t + 1 == GT_CHORD) {
            int ty = p->chord_type;
            for (k = 0; k < CHORD_N[ty]; k++) {
                int note = n->note + CHORD_IV[ty][k];
                if (note > 127) continue;
                emit(s, ctx, GE_ON, GT_CHORD, note, n->vel);
                g->held[t][g->nheld[t]++] = (uint8_t)note;
            }
        } else {
            emit(s, ctx, GE_ON, t + 1, n->note, n->vel);
            g->held[t][g->nheld[t]++] = n->note;
        }
        g->gate[t] = n->len;
    }
    g->played = (int8_t)st;
    g->elapsed = 0;
    /* 다음 단계 */
    if (++g->step >= p->len) {
        g->step = 0;
        if (g->pending >= 0) { g->cur = (uint8_t)g->pending; g->pending = -1; }
        else if (g->chain_on && g->chain_len) {
            g->chain_pos = (uint8_t)((g->chain_pos + 1) % g->chain_len);
            g->cur = g->chain[g->chain_pos] % GV_NPAT;
        }
    }
}

void groove_start(groove_t *g, gsink_t s, void *ctx) {
    if (g->running || g->clock_src == CLK_EXT) return;      /* 바깥 시계일 땐 시작 메시지만 먹는다 */
    g->running = 1; g->step = 0; g->played = -1;
    if (g->chain_on && g->chain_len) { g->chain_pos = 0; g->cur = g->chain[0] % GV_NPAT; }
    g->elapsed = 0;
    g->step_cd = 0; g->tick_cd = 0;
    if (g->clock_out) emit(s, ctx, GE_START, 0, 0, 0);
}

void groove_stop(groove_t *g, gsink_t s, void *ctx) {
    int t;
    if (!g->running && !g->ext_run) return;
    for (t = 1; t <= GV_NOTE_TRACKS; t++) groove_release_track(g, t, s, ctx);
    if (g->running && g->clock_src == CLK_INT && g->clock_out) emit(s, ctx, GE_STOP, 0, 0, 0);
    g->running = 0; g->ext_run = 0; g->played = -1; g->step = 0;
    g->step_cd = g->tick_cd = INF;
}

void groove_set_pattern(groove_t *g, int idx, gsink_t s, void *ctx) {
    (void)s; (void)ctx;
    if (idx < 0 || idx >= GV_NPAT) return;
    if (g->running) g->pending = (int8_t)idx;
    else { g->cur = (uint8_t)idx; g->pending = -1; g->step = 0; }
}

int groove_until(const groove_t *g, int max) {
    int64_t m = g->step_cd < g->tick_cd ? g->step_cd : g->tick_cd;
    int64_t n = m >> FP;
    if (!g->running) return max;
    return n < max ? (int)(n < 0 ? 0 : n) : max;
}

void groove_advance(groove_t *g, int n, gsink_t s, void *ctx) {
    int64_t S, off;
    if (!g->running && !g->ext_run) return;
    g->step_cd -= (int64_t)n << FP;
    g->tick_cd -= (int64_t)n << FP;
    g->elapsed += (int64_t)n << FP;
    g->ext_age += (int64_t)n << FP;
    if (g->step_cd >= INF / 2) g->step_cd = INF;   /* 바깥 시계: 계수기가 무한대 근처를 유지 */
    if (g->tick_cd >= INF / 2) g->tick_cd = INF;
    S = groove_step_fp(bpm_of(g));
    if (g->clock_src == CLK_INT) {
        while (g->running && g->step_cd < ((int64_t)1 << FP)) {
            int odd = g->step & 1;
            off = S * (cp(g)->swing - 50) / 50;
            fire_step(g, s, ctx);
            g->step_cd += odd ? S - off : S + off;      /* 짝수 단계 뒤는 늦춘 만큼 길게, 홀수 단계 뒤는 짧게 */
            S = groove_step_fp(bpm_of(g));
        }
        while (g->running && g->tick_cd < ((int64_t)1 << FP)) {
            if (g->clock_out) emit(s, ctx, GE_CLOCK, 0, 0, 0);
            g->tick_cd += groove_step_fp(bpm_of(g)) / 6;
        }
    } else if (g->ext_run && g->step_cd < ((int64_t)1 << FP)) {   /* 바깥 시계: 늦춘 홀수 단계만 여기서 친다 */
        fire_step(g, s, ctx);
        g->step_cd = INF;
    }
}

void groove_ext_clock(groove_t *g, uint8_t status, gsink_t s, void *ctx) {
    if (g->clock_src != CLK_EXT) return;
    if (status == 0xFA || status == 0xFB) {
        if (status == 0xFA) {
            g->step = 0;
            if (g->chain_on && g->chain_len) { g->chain_pos = 0; g->cur = g->chain[0] % GV_NPAT; }
        }
        g->ext_n = (uint32_t)g->step * 6 - 1;               /* 다음 클록이 그 단계의 첫 틱이 된다 */
        g->ext_run = 1; g->running = 1; g->played = -1; g->ext_age = 0; g->elapsed = 0;
        g->step_cd = INF; g->tick_cd = INF;
        if (!g->ext_est) g->ext_est = groove_step_fp(bpm_of(g)) / 6;
    } else if (status == 0xFC) {
        int t;
        for (t = 1; t <= GV_NOTE_TRACKS; t++) groove_release_track(g, t, s, ctx);
        g->running = 0; g->ext_run = 0; g->played = -1; g->step = 0;
        g->step_cd = g->tick_cd = INF;
    } else if (status == 0xF8 && g->ext_run) {
        int64_t m = g->ext_age;
        if (g->played >= 0 && m > 0) g->ext_est += (m - g->ext_est) / 8;   /* 블록 단위 떨림은 평균으로 눅인다 */
        g->ext_age = 0;
        g->ext_n++;
        if (g->ext_n % 6 == 0) {
            if (g->step & 1) {                                        /* 홀수 단계: 스윙만큼 늦춰서 */
                int64_t d = g->ext_est * 6 * (cp(g)->swing - 50) / 50;
                if (d < ((int64_t)1 << FP)) fire_step(g, s, ctx);
                else g->step_cd = d;
            } else fire_step(g, s, ctx);
        }
    }
}

int groove_rec_step(const groove_t *g) {
    int len = cp(g)->len;
    if (!g->running || g->played < 0) return g->step % len;
    {
        int64_t S = groove_step_fp(bpm_of(g));
        if (g->elapsed * 2 < S) return g->played;               /* 막 친 단계에 가까우면 그 단계 */
        return g->step % len;
    }
}

void groove_rec_note(groove_t *g, int track, int note, int vel) {
    gpat_t *p = &g->pat[g->cur];
    gstep_t *n;
    int st = groove_rec_step(g);
    if (track < 1 || track > GV_NOTE_TRACKS || note < 0 || note > 127) return;
    n = &p->n[track - 1][st];
    n->note = (uint8_t)note; n->vel = (uint8_t)(vel < 1 ? 1 : vel > 127 ? 127 : vel);
    n->len = g->rec_len ? g->rec_len : 1;
}

void groove_rec_drum(groove_t *g, int lane, int vel) {
    gpat_t *p = &g->pat[g->cur];
    int st = groove_rec_step(g);
    if (lane < 0 || lane >= 6) return;
    p->drum[st] |= (uint8_t)(1 << lane);
    if (vel >= 110) p->drum[st] |= GV_ACCENT;
}
