/* SPDX-License-Identifier: MPL-2.0 */
/* 6오퍼레이터·32알고리즘 FM 엔진(DX7 방식). 플랫폼에 의존하지 않는 C99. 부동소수점은 단정밀도만(double 금지).
 * 알고리즘 표는 Google 의 music-synthesizer-for-android(MSFA, Apache-2.0)의 FmCore::algorithms 와 같은 데이터이고,
 * 나머지(사인표·엔벨로프·피드백·보이스 관리)는 같은 수식 구조로 새로 썼다. 자세한 출처: THIRD_PARTY.md.
 *
 * 단위: 위상은 uint32(2^32 = 1주기), 오퍼레이터 출력은 Q15(±32768 = 1.0), 최종 출력은 24비트 정수.
 * 오퍼레이터 번호는 사용자 눈높이(1..6)이고 patch.op[0] = 오퍼레이터 1. 알고리즘 표는 계산 순서(오퍼레이터 6 → 1). */
#pragma once
#include <stdint.h>

#define FM_NVOICE 8                 /* 동시에 낼 수 있는 소리 수 */
#define FM_RATE 44100u              /* 표본 속도 */
#define FM_SUB 32u                  /* 엔벨로프·주파수를 새로 계산하는 간격(표본) */

typedef struct {
    uint8_t r[4];                   /* 엔벨로프 속도 R1..R4, 0..99 (클수록 빠름) */
    uint8_t l[4];                   /* 엔벨로프 레벨 L1..L4, 0..99 */
} fm_eg_t;

typedef struct {
    uint16_t ratio_x100;            /* 주파수 비율 x100 (50 = 0.5배 .. 3199) */
    int8_t detune;                  /* -7..+7 (한 칸 = 2센트) */
    uint8_t level;                  /* 출력 레벨 0..99 (0 = 소리 없음, 한 칸 = 0.75 dB) */
    uint8_t vel_sens;               /* 건반 세기 민감도 0..7 */
    uint8_t pad;
    fm_eg_t eg;
} fm_op_t;

typedef struct {
    uint8_t algo;                   /* 0..31 (화면에는 1..32) */
    uint8_t feedback;               /* 0..7 */
    int8_t transpose;               /* 반음 */
    uint8_t pad;
    fm_op_t op[6];
} fm_patch_t;

typedef struct {
    uint32_t ph[6];                 /* 위상 */
    uint32_t inc[6];                /* 표본당 위상 증가 */
    int32_t gain[6];                /* 지금 이득 Q15 (블록 안에서 선형으로 보간) */
    float lvl[6];                   /* 엔벨로프 레벨 0..99 */
    uint8_t st[6];                  /* 엔벨로프 단계: 0..2 눌림, 3 놓음, 4 유지(L3), 5 끝 */
    int32_t fy0, fy1;               /* 피드백 기록 */
    float freq;                     /* 건반의 주파수(Hz) */
    float vgain;                    /* 소리 훔칠 때 부드럽게 줄이는 이득 */
    float scale;                    /* 지난 구간의 섞는 크기(진폭 합 나눔 × 훔치기 이득). 구간 안에서 새 값까지 선형으로 보간 */
    uint32_t age;
    uint32_t off_age;               /* 놓은 뒤 지난 블록 수 */
    uint8_t note, vel, active, gate, steal, pnote, pvel, hush;
} fm_voice_t;

typedef struct {
    fm_patch_t patch;
    float opf[6];                   /* 비율 x 디튠 (곱셈 계수) — 목표값 */
    /* 노브를 돌릴 때 소리가 계단처럼 뛰지 않도록, 아래 값들은 목표를 향해 구간(FM_SUB 표본)마다 부드럽게 따라간다(시간 상수 약 12 ms).
     * 소리 나는 음이 없을 때 패치를 바꾸거나 새 음을 시작하면 바로 목표에 맞춘다. */
    float opf_cur[6];               /* 지금 쓰는 비율 x 디튠 */
    float lvl_cur[6];               /* 지금 쓰는 출력 레벨 0..99 */
    float fb_cur;                   /* 지금 쓰는 피드백 곱셈 계수(0, 또는 256 × 2^피드백) */
    uint8_t nvoice;                 /* 쓸 수 있는 소리 수 1..FM_NVOICE(기본 FM_NVOICE). 그루브박스 트랙마다 예산을 나눈다 */
    float agc;                      /* 동시 발음 수에 따른 자동 이득(1/√N 를 따라가는 지금 값) */
    float den;                      /* 반송파 출력 레벨의 진폭 합(지금 값) */
    uint32_t clock;
    fm_voice_t v[FM_NVOICE];
    int32_t mix[FM_SUB];
} fm_engine_t;

/* ---- 엔진 ---- */
void fm_engine_init(fm_engine_t *e);
void fm_set_patch(fm_engine_t *e, const fm_patch_t *p);            /* 소리 나는 중에도 바꿀 수 있다 */
void fm_note_on(fm_engine_t *e, uint8_t note, uint8_t vel);        /* vel 1..127 */
void fm_set_voices(fm_engine_t *e, int n);                        /* 동시 발음 수 한도(1..FM_NVOICE) */
void fm_note_off(fm_engine_t *e, uint8_t note);
void fm_hush(fm_engine_t *e);                                      /* 모두 놓고 여운도 빨리(약 10 ms) 끊는다: 화면·단계를 바꿀 때 */
void fm_all_notes_off(fm_engine_t *e);                             /* 모두 놓는다(여운은 남음) */
void fm_panic(fm_engine_t *e);                                     /* 즉시 조용히 */
void fm_render(fm_engine_t *e, int32_t *lr, uint32_t frames);      /* 인터리브 스테레오 24비트(±8388607) */
int fm_active_voices(const fm_engine_t *e);
/* 그림용: 가장 최근에 시작한 소리(없으면 0 을 돌려준다)의 오퍼레이터 op(0..5) 현재 상태. gain: 지금 이득(1.0 = 반송파 최대, 변조기는 변조 깊이라 1 을 넘을 수 있다),
 * lvl: 엔벨로프 레벨 0..99, stage: 엔벨로프 단계(0..2 눌림, 3 놓음, 4 유지, 5 끝). 오디오 인터럽트와 겹쳐 읽어도 되는 표시용 값이다 */
int fm_probe(const fm_engine_t *e, int op, float *gain, float *lvl, int *stage);
float fm_last_freq(const fm_engine_t *e);                          /* 가장 최근에 시작한 소리의 주파수(Hz), 없으면 0 (배음 그림의 가로축 기준) */

/* ---- 패치 도구 ---- */
void fm_patch_init(fm_patch_t *p);                                 /* 기본: 알고리즘 32, 오퍼레이터 1 하나로 사인파 */
int fm_patch_from_dx7(fm_patch_t *p, const uint8_t v[128]);        /* DX7 SysEx 32음색 묶음의 한 음색(128바이트). 지원 못 하는 기능의 수를 돌려준다, 형식 오류는 -1 */
float fm_rate_speed(int rate);                                     /* 엔벨로프 속도 R 의 레벨/초 */
float fm_level_gain(int level);                                    /* 레벨 0..99 의 진폭(1.0 = 99) */

/* ---- 알고리즘 그림용 ---- */
uint8_t fm_alg_carriers(int algo);                                 /* 비트 k = 오퍼레이터 k+1 이 소리로 나간다 */
uint8_t fm_alg_sources(int algo, int op);                          /* 오퍼레이터 op(0..5)를 변조하는 오퍼레이터들(비트 k = 오퍼레이터 k+1) */
int fm_alg_feedback_op(int algo);                                  /* 피드백이 걸리는 오퍼레이터(0..5), 없으면 -1 */
