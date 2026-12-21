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
