/* SPDX-License-Identifier: MPL-2.0 */
/* 수업 상태기계 시험: 값 읽기·쓰기, 단계 진행 규칙, 모든 단원을 자동으로 끝까지 푼다(수업 내용이 바뀌어도 그대로 통과해야 한다). */
#include <stdlib.h>
#include <math.h>
#include <string.h>
#include "t.h"
#include "../../app/lesson/lesson.c"

static void touch_tables(void)
{
    (void)TT_LANG_CODE; (void)TT_LANG_NAME; (void)TT_LANG_ASCII; (void)TT_LANG_FONT;
    (void)TT_LIMIT; (void)TT_KEY; (void)TT_STR;
}

static void test_params(void)
{
    fm_patch_t p;
    int k, op;
    fm_patch_init(&p);
    for (op = 0; op < 6; op++) {
        for (k = K_RATIO; k <= K_L4; k++) {
            int pid = LP_PID(k, op);
            lesson_param_set(&p, pid, 100000);
            CHECK_EQ(lesson_param_get(&p, pid), LP_RANGE[k].hi);
            lesson_param_set(&p, pid, -100000);
            CHECK_EQ(lesson_param_get(&p, pid), LP_RANGE[k].lo);
            lesson_param_set(&p, pid, LP_RANGE[k].lo + LP_RANGE[k].step);
            CHECK_EQ(lesson_param_get(&p, pid), LP_RANGE[k].lo + LP_RANGE[k].step);
        }
    }
    for (k = K_ALGO; k <= K_TRANS; k++) {
        lesson_param_set(&p, LP_PID(k, 0), 99);
        CHECK_EQ(lesson_param_get(&p, LP_PID(k, 0)), LP_RANGE[k].hi);
        lesson_param_set(&p, LP_PID(k, 0), -99);
        CHECK_EQ(lesson_param_get(&p, LP_PID(k, 0)), LP_RANGE[k].lo);
    }
    CHECK_EQ(p.algo, 0);                                   /* 화면 1 = 내부 0 */
    CHECK_EQ(lesson_param_set(&p, LP_PID(K_ALGO, 0), 1), 0);   /* 같은 값이면 바뀐 게 아니다 */
    lesson_param_set(&p, LP_PID(K_RATIO, 1), 100);
    lesson_param_nudge(&p, LP_PID(K_RATIO, 1), 1);
    CHECK_EQ(p.op[1].ratio_x100, 150);                     /* 비율은 한 칸에 0.5 */
    lesson_param_nudge(&p, LP_PID(K_RATIO, 1), -4);
    CHECK_EQ(p.op[1].ratio_x100, 50);                      /* 0.5 아래로는 안 간다 */
}

/* 목표 하나를 이루게 한다 */
static void satisfy(lesson_t *l, const goal_t *g)
{
    const step_t *s = lesson_cur(l);
    int n, knob = -1;
    switch (g->kind) {
    case GK_KEY: lesson_key(l, g->v); break;
    case GK_ANY: lesson_key(l, LESSON_KEY_LO); break;
    case GK_KEYS:
        for (n = 0; n < g->v; n++) lesson_key(l, LESSON_KEY_LO + n);
        break;
    case GK_BTN:
        CHECK_EQ(lesson_button(l, 0), 0);                     /* FX 는 어느 단계의 목표도 아니다: 세지 않는다 */
        CHECK((lesson_button(l, g->v) & (LE_GOAL | LE_SOLVED)) != 0);
        break;
    case GK_ENC:
        CHECK((lesson_turned(l, g->v) & (LE_GOAL | LE_SOLVED)) != 0);
        break;
    case GK_MASTER:
        CHECK((lesson_master(l) & (LE_GOAL | LE_SOLVED)) != 0);
        break;
    default:
        for (n = 0; n < KN_N; n++) if (s->knob[n] == g->pid) knob = n;
        CHECK(knob >= 0);
        for (n = 0; n < 400 && knob >= 0; n++) {
            int cur = lesson_param_get(&l->patch, g->pid);
            int dir = g->kind == GK_GE ? 1 : g->kind == GK_LE ? -1 : (cur < g->v ? 1 : -1);
            if (g->kind == GK_EQ && abs(cur - g->v) <= g->tol) break;
            lesson_knob(l, knob, dir);
        }
    }
}

static void test_walk(void)
{
    int u, s, total = 0, tries = 0, quizzes = 0;
    CHECK(lesson_nunit() >= 1);
    for (u = 0; u < lesson_nunit(); u++) {
        lesson_t l;
        const unit_t *un = lesson_unit(u);
        uint8_t done[64];
        memset(done, 0, sizeof done);
        CHECK(!lesson_unit_complete(done, u));
        lesson_enter(&l, u, 0);
        CHECK_EQ(lesson_move(&l, -1), LE_REFUSED);        /* 첫 단계에서 더 못 간다 */
        for (s = 0; s < un->n; s++) {
            const step_t *st = lesson_cur(&l);
            int ev, i;
            CHECK_EQ(l.step, s);
            CHECK_EQ(st->type == ST_PAGE, l.solved);
            if (st->type == ST_TRY) {
                tries++;
                CHECK_EQ(lesson_move(&l, 1), LE_REFUSED);  /* 해 보기를 마치기 전엔 못 넘어간다 */
                CHECK_EQ(lesson_next(&l), LE_REFUSED);
                for (i = 0; i < (int)st->goal_n; i++) {
                    CHECK(!l.solved);
                    satisfy(&l, &L_GOALS[st->goal_first + i]);
                }
                CHECK(l.solved);
                CHECK((lesson_leds(&l) & ~st->mark) == 0);    /* 안내 LED 는 mark 의 부분집합 */
            } else if (st->type == ST_QUIZ) {
                fm_patch_t pa, pb;
                int na, nb;
                quizzes++;
                lesson_quiz_sound(&l, 0, &pa, &na);
                lesson_quiz_sound(&l, 1, &pb, &nb);
                CHECK(memcmp(&pa, &pb, sizeof pa) != 0 || na != nb);   /* 두 소리가 달라야 퀴즈가 된다 */
                lesson_quiz_pick(&l, 1 - st->answer);
                CHECK_EQ(lesson_next(&l), LE_WRONG);
                CHECK(!l.solved);
                CHECK_EQ(l.wrong, 1);
                CHECK_EQ(lesson_move(&l, 1), LE_REFUSED);
                lesson_quiz_pick(&l, st->answer);
                CHECK_EQ(lesson_next(&l), LE_SOLVED);
                CHECK(l.solved);
            }
            done[lesson_step_index(u, s) >> 3] |= (uint8_t)(1u << (lesson_step_index(u, s) & 7));
            total++;
            ev = lesson_next(&l);
            if (s + 1 < un->n) {
                CHECK(ev & LE_STEP);
                CHECK_EQ(l.step, s + 1);
            } else {
                CHECK_EQ(ev, LE_DONE_UNIT);
            }
        }
        CHECK(lesson_unit_complete(done, u));
        done[lesson_step_index(u, 0) >> 3] &= (uint8_t)~(1u << (lesson_step_index(u, 0) & 7));
        CHECK(!lesson_unit_complete(done, u));
    }
    CHECK_EQ(total, lesson_nstep_total());
    printf("수업: 단원 %d개, 단계 %d개(해 보기 %d, 퀴즈 %d)를 끝까지 풀었다\n", lesson_nunit(), total, tries, quizzes);
}

/* 넘기기(D15): 해 보기만, 풀기 전에만 넘길 수 있고, 넘겨도 푼 것으로 치지 않는다 */
static void test_skip(void)
{
    int u, s, skipped = 0;
    for (u = 0; u < lesson_nunit(); u++) {
        const unit_t *un = lesson_unit(u);
        uint8_t done[64], skip[64];
        int tries = 0;
        memset(done, 0, sizeof done);
        memset(skip, 0, sizeof skip);
        for (s = 0; s < un->n; s++) {
            lesson_t l;
            const step_t *st;
            int ev, k = lesson_step_index(u, s);
            lesson_enter(&l, u, s);
            st = lesson_cur(&l);
            ev = lesson_skip(&l);
            if (st->type != ST_TRY) {
                CHECK_EQ(ev, LE_REFUSED);                      /* 설명·퀴즈는 못 넘긴다(퀴즈는 맞혀야 한다) */
                CHECK_EQ(l.step, s);
                done[k >> 3] |= (uint8_t)(1u << (k & 7));
                continue;
            }
            tries++;
            skipped++;
            CHECK(ev & LE_SKIPPED);
            if (s + 1 < un->n) {
                CHECK(ev & LE_STEP);
                CHECK_EQ(l.step, s + 1);
                CHECK_EQ(lesson_cur(&l)->type == ST_PAGE, l.solved);   /* 다음 단계가 제대로 시작한다 */
            } else {
                CHECK(ev & LE_DONE_UNIT);
                CHECK_EQ(l.step, s);
            }
            skip[k >> 3] |= (uint8_t)(1u << (k & 7));
            lesson_enter(&l, u, s);                            /* 풀고 나면 넘길 수 없다 */
            {
                int i;
                for (i = 0; i < (int)st->goal_n; i++)
                    satisfy(&l, &L_GOALS[st->goal_first + i]);
            }
            CHECK(l.solved);
            CHECK_EQ(lesson_skip(&l), LE_REFUSED);
        }
        CHECK(lesson_unit_handled(done, skip, u));            /* 설명·퀴즈는 풀고 해 보기는 넘김: 다 다뤘지만 완료는 아니다 */
        CHECK(tries == 0 || !lesson_unit_complete(done, u));
        CHECK_EQ(lesson_unit_skips(done, skip, u), tries);
        if (tries) {
            int k = 0;
            for (s = 0; s < un->n; s++)                        /* 넘긴 해 보기 하나를 풀면 그만큼 줄고, skip 비트가 남아도 푼 것이 우선 */
                if (lesson_step_index(u, s) >= 0 && ((skip[lesson_step_index(u, s) >> 3] >> (lesson_step_index(u, s) & 7)) & 1)) {
                    k = lesson_step_index(u, s);
                    break;
                }
            done[k >> 3] |= (uint8_t)(1u << (k & 7));
            CHECK_EQ(lesson_unit_skips(done, skip, u), tries - 1);
        }
        memset(skip, 0, sizeof skip);
        CHECK(tries == 0 || !lesson_unit_handled(done, skip, u) || tries == 1);   /* 넘긴 표시가 없으면 해 보기는 안 다룬 것 */
    }
    printf("넘기기: 해 보기 %d개를 모두 넘겨 봄(설명·퀴즈·푼 뒤는 거절)\n", skipped);
}

static void test_tables(void)
{
    int i, p;
    /* 시작 상태에서 해 보기가 이미 이뤄져 있으면 안 된다(변환기도 막지만 C 쪽에서 한 번 더) */
    for (i = 0; i < lesson_nunit(); i++) {
        const unit_t *u = lesson_unit(i);
        int s;
        for (s = 0; s < u->n; s++) {
            lesson_t l;
            lesson_enter(&l, i, s);
            if (lesson_cur(&l)->type == ST_TRY)
                CHECK(!l.solved);
            CHECK(l.patch.algo < 32);
        }
    }
    for (p = 0; p < L_NPRESET; p++) {
        CHECK(lesson_preset_name(p) >= 0 && lesson_preset_name(p) < TT_NSTR);
        CHECK(L_PRESET[p].algo < 32 && L_PRESET[p].feedback < 8);
    }
}

/* 모든 음색: 소리가 나고(최대치 > 0.05 FS), 천장에 붙지 않고, 음색끼리 최대치 차이가 24 dB 이내 */
static void test_preset_sound(void)
{
    static fm_engine_t e;
    static int32_t buf[2 * 128];
    int p, note, i, f;
    double lo = 1e9, hi = 0.0;
    for (p = 0; p < L_NPRESET; p++) {
        for (note = 53; note <= 79; note += 13) {       /* 낮은·중간·높은 음 */
            double peak = 0.0;
            int run = 0, maxrun = 0;
            fm_engine_init(&e);
            fm_set_patch(&e, &L_PRESET[p]);
            fm_note_on(&e, (uint8_t)note, 100);
            for (f = 0; f < 1400; f++) {                 /* 약 4 초(pad 는 천천히 커진다) */
                fm_render(&e, buf, 128);
                for (i = 0; i < 128; i++) {
                    double v = (double)buf[2 * i] / 8388607.0, a = v < 0 ? -v : v;
                    if (a > peak) peak = a;
                    if (a > 0.999) { run++; if (run > maxrun) maxrun = run; } else run = 0;
                }
            }
            CHECK(maxrun < 3);                            /* 천장에 연속으로 붙지 않는다 */
            if (peak <= 0.05) printf("  조용한 음색 #%d 음 %d: 최대 %.4f\n", p, note, peak);
            CHECK(peak > 0.05);                           /* 소리가 난다 */
            if (peak < lo) lo = peak;
            if (peak > hi) hi = peak;
        }
    }
    printf("음색 %d개: 최대치 최소 %.2f FS, 최대 %.2f FS (차이 %.1f dB)\n", L_NPRESET, lo, hi, 20.0 * log10(hi / lo));
    CHECK(20.0 * log10(hi / lo) < 24.0);
}

int main(void)
{
    touch_tables();
    test_params();
    test_walk();
    test_skip();
    test_tables();
    test_preset_sound();
    return t_done("lesson_test");
}
