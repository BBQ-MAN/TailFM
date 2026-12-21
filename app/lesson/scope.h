/* SPDX-License-Identifier: MPL-2.0 */
/* 실시간 그래프의 재료: 실제 출력 오디오를 따라 적어 두는 고리 버퍼(오디오 인터럽트가 쓴다)와,
 * 그 버퍼에서 파형(오실로스코프)·스펙트럼을 뽑는 계산. 플랫폼을 모르는 순수 C99(호스트에서 그대로 시험한다). */
#pragma once
#include <stdint.h>

#define SCOPE_N 2048u                    /* 고리 버퍼 길이(표본, 2의 거듭제곱): 약 46 ms */
#define SCOPE_WAVE_MS 12                 /* 파형의 가로 폭은 고정 시간 창이다. 높은 음일수록 물결이 촘촘해진다 */
#define SCOPE_WAVE_SAMPLES 529u          /* 12 ms @ 44.1 kHz */
#define SCOPE_WAVE_W 224                 /* 그림의 가로 점 수 */
#define SCOPE_WAVE_PEAK 36               /* 출력 0.40(최대 반송파) 일 때의 세로 높이(점) */
#define SCOPE_BARS 56                    /* 스펙트럼 막대 수(0~5.5 kHz) */
#define SCOPE_BAR_MAX 62                 /* 막대의 최대 높이(점): 0 dB = 출력 0.35 */

typedef struct {
    int16_t buf[SCOPE_N];                /* 왼쪽·오른쪽을 더해 반으로 나눈 24비트를 16비트로 줄인 것 */
    volatile uint32_t w;                 /* 지금까지 쓴 표본 수 */
    volatile uint32_t act;               /* 소리가 있던 마지막 블록이 끝난 w */
} scope_t;

void scope_push(scope_t *s, const int32_t *lr, uint32_t frames);      /* 오디오 인터럽트: 인터리브 스테레오 24비트 */
int scope_wave(const scope_t *s, int8_t out[SCOPE_WAVE_W]);           /* 상승 0 교차에서 시작하는 파형. 소리가 없으면 0(평평한 선) */
int scope_quiet(const scope_t *s);                                    /* 고리 버퍼 전체가 조용하면 1: 그림을 더 새로 그릴 필요가 없다 */
int scope_spectrum(const scope_t *s, uint8_t out[SCOPE_BARS]);        /* 한(Hann) 창 1024점 푸리에 변환. 소리가 없으면 0 */
