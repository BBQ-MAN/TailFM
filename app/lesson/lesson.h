/* SPDX-License-Identifier: MPL-2.0 */
/* 수업 진행 상태기계. 화면·소리·저장을 모르는 순수 C99(호스트에서 그대로 시험한다).
 * 표(lessons.h)는 tools/gen_content.py 가 content/ 에서 만든다. 형식: docs/content-format.md */
#pragma once
#include <stdint.h>
#include "fm_engine.h"

enum { ST_PAGE, ST_TRY, ST_QUIZ };
enum { VIS_NONE, VIS_WAVE, VIS_SPECTRUM, VIS_ENVELOPE, VIS_KEYS, VIS_ALGO, VIS_PANEL, VIS_HARMONICS };
enum { GK_KEY, GK_ANY, GK_KEYS, GK_EQ, GK_GE, GK_LE, GK_BTN, GK_ENC, GK_MASTER };   /* BTN: 버튼(v = B_*), ENC: 노브·다이얼(v = EN_*), MASTER: MASTER 다이얼을 돌렸다 */
/* 기기 그림(VIS_PANEL)의 부품 번호: hl 의 비트. 버튼은 PC_BTN0 + B_* */
enum { PC_MASTER, PC_SELECT, PC_PRESETS, PC_ALGO, PC_K1, PC_K2, PC_K3, PC_K4, PC_BTN0, PC_KEYS = PC_BTN0 + 14, PC_N };
enum { KN_K1, KN_K2, KN_K3, KN_K4, KN_ALGO, KN_PRESET, KN_N };

typedef struct { uint8_t pid; int16_t v; } pset_t;
typedef struct { uint8_t kind, pid; int16_t v, tol; } goal_t;
typedef struct {
    uint8_t type, visual, vis_op, preset, demo_note, demo_ds;
    uint16_t s_text, s_a, s_b, s_why;
    uint16_t set_first, set_n, goal_first, goal_n;
    uint8_t knob[KN_N];
    uint32_t mark;
    uint8_t answer, a_note, b_note;
    uint16_t a_set_first, a_set_n, b_set_first, b_set_n;
    uint32_t hl;                 /* 그림에서 강조할 것: 알고리즘 그림은 오퍼레이터 비트(OP1 = 비트 0), 기기 그림은 PC_* 비트 */
} step_t;
enum { U_NEXT_NONE, U_NEXT_GTUT };      /* 단원을 마친 뒤 SEL 이 여는 곳: 없음(목록), 그루브박스 따라 하기(D56) */
typedef struct { uint16_t title, first; uint8_t n, next; } unit_t;

/* 값 식별자(pid) = (종류+1)*8 + (오퍼레이터-1 또는 0) */
enum { K_ALGO, K_FB, K_TRANS, K_RATIO, K_LEVEL, K_DETUNE, K_VSENS, K_R1, K_R2, K_R3, K_R4, K_L1, K_L2, K_L3, K_L4, K_N };
#define LP_KIND(pid) (((pid) >> 3) - 1)
#define LP_OP(pid) ((pid) & 7)
#define LP_PID(kind, op) (((kind) + 1) * 8 + (op))

typedef struct {
    uint8_t unit, step;          /* 지금 단원·단원 안 단계 */
    uint8_t solved;              /* 이 단계를 마쳤다(해 보기: 목표 달성, 퀴즈: 맞힘, 설명: 항상 1) */
    uint8_t goal_done;           /* 목표별 달성 비트(한 번 이루면 유지, 목표는 단계마다 8개 이하) */
    uint8_t pick, wrong;         /* 퀴즈: 고른 쪽 0/1, 틀린 횟수 */
    uint32_t keys_seen;          /* 이 단계에서 누른 건반(비트 k = 음 F3+k) */
    uint16_t btn_seen;           /* 이 단계에서 누른 버튼(비트 = B_*) */
    uint8_t enc_seen, master_seen; /* 이 단계에서 돌린 노브·다이얼(비트 = EN_*), MASTER 를 돌렸다 */
    fm_patch_t patch;            /* 지금 소리(음색 + set + 노브로 바꾼 것) */
} lesson_t;

/* 이벤트(반환 비트) */
enum { LE_GOAL = 256, LE_PATCH = 1, LE_DEMO = 2, LE_STEP = 4, LE_DONE_UNIT = 8, LE_SOLVED = 16, LE_WRONG = 32, LE_REFUSED = 64, LE_SKIPPED = 128 };
#define LESSON_KEY_LO 53         /* 맨 왼쪽 건반 F3 */

int lesson_nunit(void);
const unit_t *lesson_unit(int u);
const step_t *lesson_cur(const lesson_t *l);
int lesson_step_slot(int unit, int step);      /* 단계의 고정 번호(진도 저장 비트의 자리, D54) */
int lesson_nstep_total(void);
int lesson_preset_name(int preset);            /* 음색 이름의 문자열 id */

int lesson_param_get(const fm_patch_t *p, int pid);
int lesson_param_set(fm_patch_t *p, int pid, int v);      /* 범위로 자른다. 바뀌었으면 1 */
int lesson_param_nudge(fm_patch_t *p, int pid, int detents);

int lesson_enter(lesson_t *l, int unit, int step);        /* LE_PATCH|LE_STEP, 데모가 있으면 LE_DEMO */
int lesson_knob(lesson_t *l, int knob, int detents);      /* 노브가 이 단계에서 쓰이면 값을 바꾼다 */
int lesson_button(lesson_t *l, int btn);                  /* 버튼을 눌렀다: 이 단계의 목표 버튼이면 LE_GOAL(마지막이면 LE_SOLVED). 아니면 0 */
int lesson_turned(lesson_t *l, int enc);                  /* 노브·다이얼(EN_*)을 돌렸다: 같은 규칙 */
int lesson_master(lesson_t *l);                           /* MASTER 를 돌렸다: 같은 규칙 */
int lesson_key(lesson_t *l, int note);                    /* 건반을 눌렀다 */
int lesson_next(lesson_t *l);                             /* SEL: 설명=다음, 해 보기=마쳤으면 다음, 퀴즈=확인/다음 */
int lesson_move(lesson_t *l, int dir);                    /* SELECT: -1 이전, +1 다음(마치기 전의 해 보기·퀴즈는 못 넘어간다) */
int lesson_skip(lesson_t *l);                             /* 풀지 못한 해 보기를 넘긴다(D15): 다음 단계 또는 LE_DONE_UNIT, 그리고 LE_SKIPPED. 해 보기가 아니거나 이미 풀었으면 LE_REFUSED */
int lesson_quiz_pick(lesson_t *l, int side);              /* 고른 쪽 바꾸기 */
void lesson_quiz_sound(const lesson_t *l, int side, fm_patch_t *out, int *note);
uint32_t lesson_leds(const lesson_t *l);                  /* 건반 LED 안내(비트 k = F3+k) */
int lesson_unit_complete(const uint8_t *done_bits, int unit);              /* 모든 단계를 풀었다 */
/* 진도는 단계마다 '푼 비트(done)'와 '넘긴 비트(skip)'. 푼 것이 우선이다(푼 단계의 skip 비트는 무시) */
int lesson_unit_handled(const uint8_t *done_bits, const uint8_t *skip_bits, int unit);   /* 모든 단계를 풀었거나 넘겼다 */
int lesson_unit_skips(const uint8_t *done_bits, const uint8_t *skip_bits, int unit);     /* 넘긴 채로 남은 단계 수 */
