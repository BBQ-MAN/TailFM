/* SPDX-License-Identifier: MPL-2.0 */
/* 가벼운 드럼 엔진(그루브박스, D41): 소리 하나 = "2오퍼레이터 FM(음이 내려가는 사인 반송파 + 사인 변조기) + 잡음". 단정밀도 부동소수점만.
 * 6개 소리(레인): 킥·스네어·하이햇(닫힘)·하이햇(열림)·클랩·탐. 레인마다 소리 하나(다시 치면 처음부터), 닫힌 햇이 열린 햇을 끊는다. */
#pragma once
#include <stdint.h>

#define DRUM_LANES 6
enum { DR_KICK, DR_SNARE, DR_HAT_C, DR_HAT_O, DR_CLAP, DR_TOM };
#define DRUM_KITS 3                      /* 0 표준, 1 딥(낮고 길게), 2 하이(높고 짧게) */

typedef struct {
    float ph_c, ph_m;                    /* 반송파·변조파 위상(0..1) */
    float env_a, env_p, env_i, env_n;    /* 소리 크기·음높이·변조 깊이·잡음의 지금 값(1 에서 지수로 줄어든다) */
    float lp1, lp2;                      /* 잡음 필터 상태 */
    float gain;                          /* 세기 */
    uint32_t age;                        /* 시작한 뒤 표본 수(클랩의 겹친 박수) */
    uint8_t active;
} drum_voice_t;

typedef struct {
    drum_voice_t v[DRUM_LANES];
    uint32_t rng;
    uint8_t kit;
} drum_t;

void drum_init(drum_t *d);
void drum_set_kit(drum_t *d, int kit);
void drum_hit(drum_t *d, int lane, int vel);                 /* vel 1..127 */
void drum_stop(drum_t *d);                                   /* 모두 즉시 끊는다 */
int drum_active(const drum_t *d);
void drum_render(drum_t *d, int32_t *lr, uint32_t frames);   /* 인터리브 스테레오 24비트(±8388607), 덮어쓴다 */
