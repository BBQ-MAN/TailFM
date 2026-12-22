/* SPDX-License-Identifier: MPL-2.0 */
/* 연주 보조(자유 연주): 건반에서 나온 음을 소리로 보내기 전에 바꾸는 순수 함수들. 장치와 무관해서 호스트에서 단위 시험한다. */
#pragma once
#include <stdint.h>

enum { VC_NORMAL, VC_SOFT, VC_HARD, VC_FIXED, VC_N };             /* 세기 곡선: 보통·부드럽게(약하게 눌러도 큰 소리)·세게·고정 */
enum { SCL_OFF, SCL_MAJOR, SCL_MINOR, SCL_PENT_MAJ, SCL_PENT_MIN, SCL_BLUES, SCL_N };   /* 음계 고정(없음 포함) */
enum { PCH_NONE, PCH_MAJOR, PCH_MINOR, PCH_SEVENTH, PCH_N };            /* 한 손가락 화음 */

#define PERF_MAX_CHORD 4
int perf_vel(int curve, int vel);                                  /* 1..127 */
int perf_snap(int scale, int root, int note);                      /* 가장 가까운 음계 음, 같으면 낮은 쪽 */
int perf_in_scale(int scale, int root, int note);
int perf_chord(int type, int note, int *out);                      /* 화음 음들(근음 먼저), 개수 */

/* 저장하는 연주 설정(D55). 홀드와 아르페지오 켜짐은 저장하지 않는다(켤 때 소리가 저절로 나지 않게) */
#define PERF_CFG_MAGIC 0x50463031u                                 /* "PF01": 형식을 바꾸면 끝 숫자를 올리고 옮겨 읽는 길을 만든다 */
typedef struct {
    uint32_t magic;
    int8_t transpose;                                              /* -12..12 */
    uint8_t vcurve, scale, root, chord;                            /* VC_*, SCL_*, 0..11, PCH_* */
    uint8_t amode, arate, aoct;                                    /* 아르페지오 방식(0..n_amode-1), 속도 0..7, 범위 1..4 */
} perf_cfg_t;
void perf_cfg_default(perf_cfg_t *c);
int perf_cfg_valid(const perf_cfg_t *c, int n_amode);              /* 이름표와 모든 값이 범위 안이면 1 */
int perf_cfg_eq(const perf_cfg_t *a, const perf_cfg_t *b);
