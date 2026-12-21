/* SPDX-License-Identifier: MPL-2.0 */
/* "이 소리를 맞혀 보세요" 도전: 목표 음색을 만들고, 사용자가 만든 음색과의 거리로 점수를 낸다(순수 C99). */
#pragma once
#include "fm_engine.h"

/* 두 음색이 얼마나 비슷한지 0..100 (100 = 같음). 알고리즘이 다르면 크게 깎이고, 소리 나는 오퍼레이터의
 * 레벨 차이·비율 차이(로그, 두 옥타브가 최대)·디튠 차이를 오퍼레이터 크기로 가중해 더한다. */
int chal_score(const fm_patch_t *target, const fm_patch_t *mine);

/* 난수 상태 rng 로 목표를 만든다: 알고리즘 1, 오퍼레이터 1(소리) 비율 {1, 1.5, 2, 3}, 오퍼레이터 2(흔드는 쪽) 비율 0.5..6, 레벨 30..85 */
void chal_make_target(fm_patch_t *p, uint32_t *rng);
/* 사용자가 시작할 음색(같은 알고리즘, 값은 중간쯤) */
void chal_make_start(fm_patch_t *p);
