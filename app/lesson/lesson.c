/* SPDX-License-Identifier: MPL-2.0 */
/* 수업 진행 상태기계(순수 C99). 설명은 lesson.h. */
#include "lesson.h"
#include "tt_strings.h"
#include "lessons.h"

/* 값의 범위: 종류별 {최소, 최대, 노브 한 칸}. 비율은 x100 단위. 표의 순서는 K_* */
static const struct { int16_t lo, hi, step; } LP_RANGE[K_N] = {
    {1, 32, 1}, {0, 7, 1}, {-24, 24, 1}, {50, 3150, 50}, {0, 99, 1}, {-7, 7, 1}, {0, 7, 1},
    {0, 99, 1}, {0, 99, 1}, {0, 99, 1}, {0, 99, 1}, {0, 99, 1}, {0, 99, 1}, {0, 99, 1}, {0, 99, 1},
};

int lesson_nunit(void) { return L_NUNIT; }
const unit_t *lesson_unit(int u) { return (u >= 0 && u < L_NUNIT) ? &L_UNITS[u] : 0; }
const step_t *lesson_cur(const lesson_t *l) { return &L_STEPS[L_UNITS[l->unit].first + l->step]; }
int lesson_step_slot(int unit, int step) { return L_SLOT[L_UNITS[unit].first + step]; }
int lesson_nstep_total(void) { return L_NSTEP; }
int lesson_preset_name(int preset) { return L_PRESET_NAME[preset]; }

int lesson_param_get(const fm_patch_t *p, int pid)
{
    int k = LP_KIND(pid), op = LP_OP(pid);
    switch (k) {
    case K_ALGO: return p->algo + 1;
    case K_FB: return p->feedback;
    case K_TRANS: return p->transpose;
    case K_RATIO: return p->op[op].ratio_x100;
    case K_LEVEL: return p->op[op].level;
    case K_DETUNE: return p->op[op].detune;
    case K_VSENS: return p->op[op].vel_sens;
    default:
        if (k >= K_R1 && k <= K_R4) return p->op[op].eg.r[k - K_R1];
        if (k >= K_L1 && k <= K_L4) return p->op[op].eg.l[k - K_L1];
    }
    return 0;
}

int lesson_param_set(fm_patch_t *p, int pid, int v)
{
    int k = LP_KIND(pid), op = LP_OP(pid), old;
    if (k < 0 || k >= K_N)
        return 0;
    v = v < LP_RANGE[k].lo ? LP_RANGE[k].lo : v > LP_RANGE[k].hi ? LP_RANGE[k].hi : v;
    old = lesson_param_get(p, pid);
    if (old == v)
        return 0;
    switch (k) {
    case K_ALGO: p->algo = (uint8_t)(v - 1); break;
    case K_FB: p->feedback = (uint8_t)v; break;
    case K_TRANS: p->transpose = (int8_t)v; break;
    case K_RATIO: p->op[op].ratio_x100 = (uint16_t)v; break;
    case K_LEVEL: p->op[op].level = (uint8_t)v; break;
    case K_DETUNE: p->op[op].detune = (int8_t)v; break;
    case K_VSENS: p->op[op].vel_sens = (uint8_t)v; break;
    default:
        if (k <= K_R4) p->op[op].eg.r[k - K_R1] = (uint8_t)v;
        else p->op[op].eg.l[k - K_L1] = (uint8_t)v;
    }
    return 1;
}

int lesson_param_nudge(fm_patch_t *p, int pid, int detents)
{
    return lesson_param_set(p, pid, lesson_param_get(p, pid) + detents * LP_RANGE[LP_KIND(pid)].step);
}

static void apply_sets(fm_patch_t *p, int first, int n)
{
    int i;
    for (i = 0; i < n; i++)
        lesson_param_set(p, L_SETS[first + i].pid, L_SETS[first + i].v);
}

static int goal_ok(const lesson_t *l, const goal_t *g)
{
    int cur, d;
    switch (g->kind) {
    case GK_KEY: return (l->keys_seen >> (g->v - LESSON_KEY_LO)) & 1;
    case GK_ANY: return l->keys_seen != 0;
    case GK_BTN: return (l->btn_seen >> g->v) & 1;
    case GK_ENC: return (l->enc_seen >> g->v) & 1;
    case GK_MASTER: return l->master_seen;
    case GK_KEYS: {
        uint32_t x = l->keys_seen;
        int n = 0;
        for (; x; x &= x - 1) n++;
        return n >= g->v;
    }
    default:
        cur = lesson_param_get(&l->patch, g->pid);
        if (g->kind == GK_EQ) { d = cur - g->v; return (d < 0 ? -d : d) <= g->tol; }
        return g->kind == GK_GE ? cur >= g->v : cur <= g->v;
    }
}

/* 달성 비트를 갱신하고 이번에 새로 마쳤으면 1 */
static int eval(lesson_t *l)
{
    const step_t *s = lesson_cur(l);
    unsigned i;
    if (s->type != ST_TRY || l->solved)
        return 0;
    for (i = 0; i < s->goal_n; i++)
        if (goal_ok(l, &L_GOALS[s->goal_first + i]))
            l->goal_done |= (uint8_t)(1u << i);
    if (l->goal_done == (uint8_t)((1u << s->goal_n) - 1u)) {
        l->solved = 1;
        return 1;
    }
    return 0;
}

int lesson_enter(lesson_t *l, int unit, int step)
{
    const step_t *s;
    int ev = LE_PATCH | LE_STEP;
    l->unit = (uint8_t)unit;
    l->step = (uint8_t)step;
    l->goal_done = l->pick = l->wrong = 0;
    l->keys_seen = 0;
    l->btn_seen = l->enc_seen = l->master_seen = 0;
    s = lesson_cur(l);
    l->patch = L_PRESET[s->preset];
    apply_sets(&l->patch, s->set_first, s->set_n);
    l->solved = s->type == ST_PAGE;
    if (s->type == ST_PAGE && (s->demo_note || s->a_note))        /* 해 보기의 demo 는 PLAY 가 낼 음일 뿐, 들어가자마자 울리지 않는다 */
        ev |= LE_DEMO;
    return ev;
}

int lesson_knob(lesson_t *l, int knob, int detents)
{
    const step_t *s = lesson_cur(l);
    int pid = s->knob[knob];
    int ev = 0;
    if (s->type != ST_TRY || !pid || !lesson_param_nudge(&l->patch, pid, detents))
        return 0;
    ev = LE_PATCH;
    if (eval(l))
        ev |= LE_SOLVED;
    return ev;
}

/* 이 단계의 목표에 kind·v 가 있나 */
static int has_goal(const lesson_t *l, int kind, int v)
{
    const step_t *s = lesson_cur(l);
    unsigned i;
    if (s->type != ST_TRY || l->solved)
        return 0;
    for (i = 0; i < s->goal_n; i++)
        if (L_GOALS[s->goal_first + i].kind == kind && (kind == GK_MASTER || L_GOALS[s->goal_first + i].v == v))
            return 1;
    return 0;
}

int lesson_button(lesson_t *l, int btn)
{
    if (!has_goal(l, GK_BTN, btn))
        return 0;
    l->btn_seen |= (uint16_t)(1u << btn);
    return eval(l) ? LE_SOLVED : LE_GOAL;
}

int lesson_turned(lesson_t *l, int enc)
{
    if (!has_goal(l, GK_ENC, enc))
        return 0;
    l->enc_seen |= (uint8_t)(1u << enc);
    return eval(l) ? LE_SOLVED : LE_GOAL;
}

int lesson_master(lesson_t *l)
{
    if (!has_goal(l, GK_MASTER, 0))
        return 0;
    l->master_seen = 1;
    return eval(l) ? LE_SOLVED : LE_GOAL;
}

int lesson_key(lesson_t *l, int note)
{
    int ev = 0;
    if (note >= LESSON_KEY_LO && note < LESSON_KEY_LO + 27)
        l->keys_seen |= 1u << (note - LESSON_KEY_LO);
    if (eval(l))
        ev |= LE_SOLVED;
    return ev;
}

int lesson_move(lesson_t *l, int dir)
{
    const unit_t *u = &L_UNITS[l->unit];
    if (dir > 0) {
        if (!l->solved)
            return LE_REFUSED;
        if (l->step + 1 >= u->n)
            return LE_DONE_UNIT;
        return lesson_enter(l, l->unit, l->step + 1);
    }
    if (l->step == 0)
        return LE_REFUSED;
    return lesson_enter(l, l->unit, l->step - 1);
}

int lesson_skip(lesson_t *l)
{
    const unit_t *u = &L_UNITS[l->unit];
    if (lesson_cur(l)->type != ST_TRY || l->solved)
        return LE_REFUSED;
    if (l->step + 1 >= u->n)
        return LE_DONE_UNIT | LE_SKIPPED;
    return lesson_enter(l, l->unit, l->step + 1) | LE_SKIPPED;
}

int lesson_quiz_pick(lesson_t *l, int side)
{
    if (lesson_cur(l)->type != ST_QUIZ || l->solved)
        return 0;
    l->pick = (uint8_t)(side & 1);
    return 1;
}

int lesson_next(lesson_t *l)
{
    const step_t *s = lesson_cur(l);
    if (s->type == ST_QUIZ && !l->solved) {          /* 확인: 고른 쪽이 맞는지 */
        if (l->pick == s->answer) {
            l->solved = 1;
            return LE_SOLVED;
        }
        l->wrong++;
        return LE_WRONG;
    }
    return lesson_move(l, 1);
}

void lesson_quiz_sound(const lesson_t *l, int side, fm_patch_t *out, int *note)
{
    const step_t *s = lesson_cur(l);
    *out = L_PRESET[s->preset];
    apply_sets(out, s->set_first, s->set_n);
    if (side == 0) {
        apply_sets(out, s->a_set_first, s->a_set_n);
        *note = s->a_note;
    } else {
        apply_sets(out, s->b_set_first, s->b_set_n);
        *note = s->b_note;
    }
}

uint32_t lesson_leds(const lesson_t *l)
{
    const step_t *s = lesson_cur(l);
    unsigned i;
    uint32_t m = s->mark;
    for (i = 0; i < s->goal_n && s->type == ST_TRY; i++) {   /* 이미 누른 목표 건반은 끈다 */
        const goal_t *g = &L_GOALS[s->goal_first + i];
        if (g->kind == GK_KEY && ((l->goal_done >> i) & 1))
            m &= ~(1u << (g->v - LESSON_KEY_LO));
    }
    return m;
}

int lesson_unit_complete(const uint8_t *done_bits, int unit)
{
    int i, n = L_UNITS[unit].n;
    for (i = 0; i < n; i++) {
        int k = L_SLOT[L_UNITS[unit].first + i];
        if (!((done_bits[k >> 3] >> (k & 7)) & 1))
            return 0;
    }
    return 1;
}

static int bit(const uint8_t *b, int k) { return (b[k >> 3] >> (k & 7)) & 1; }

int lesson_unit_handled(const uint8_t *done_bits, const uint8_t *skip_bits, int unit)
{
    int i, n = L_UNITS[unit].n;
    for (i = 0; i < n; i++) {
        int k = L_SLOT[L_UNITS[unit].first + i];
        if (!bit(done_bits, k) && !bit(skip_bits, k))
            return 0;
    }
    return 1;
}

int lesson_unit_skips(const uint8_t *done_bits, const uint8_t *skip_bits, int unit)
{
    int i, n = L_UNITS[unit].n, c = 0;
    for (i = 0; i < n; i++) {
        int k = L_SLOT[L_UNITS[unit].first + i];
        c += !bit(done_bits, k) && bit(skip_bits, k);
    }
    return c;
}
