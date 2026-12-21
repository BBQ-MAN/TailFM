/* SPDX-License-Identifier: MPL-2.0 */
/* 도전 점수: 같으면 100, 다를수록 낮고, 어긋남이 클수록 점수가 줄어든다 */
#include "t.h"
#include "../../app/lesson/challenge.c"

int main(void)
{
    fm_patch_t t, u;
    uint32_t rng = 12345u;
    int i, last, hist[11] = {0};
    chal_make_target(&t, &rng);
    CHECK_EQ(chal_score(&t, &t), 100);
    u = t;
    u.algo = 4;
    CHECK(chal_score(&t, &u) <= 0 + 5);                       /* 알고리즘이 다르면 거의 0 */
    /* 레벨이 멀어질수록 점수가 내려간다(단조) */
    last = 101;
    for (i = 0; i <= 40; i += 5) {
        u = t;
        u.op[1].level = (uint8_t)(t.op[1].level > i ? t.op[1].level - i : 0);
        CHECK(chal_score(&t, &u) <= last);
        last = chal_score(&t, &u);
    }
    CHECK(last < 80);
    /* 비율이 두 배·네 배 어긋나면 점수가 내려간다 */
    u = t;
    u.op[1].ratio_x100 = (uint16_t)(t.op[1].ratio_x100 * 2u);
    CHECK(chal_score(&t, &u) < 95);
    CHECK(chal_score(&t, &u) > 40);
    u.op[1].ratio_x100 = (uint16_t)(t.op[1].ratio_x100 * 4u > 3150u ? 3150u : t.op[1].ratio_x100 * 4u);
    CHECK(chal_score(&t, &u) < 80);
    /* 시작 음색은 목표와 달라서 시작하자마자 만점이 나오지 않는다. 목표는 여러 모양이 나온다 */
    chal_make_start(&u);
    for (i = 0; i < 200; i++) {
        int s;
        chal_make_target(&t, &rng);
        CHECK(t.op[1].ratio_x100 >= 50 && t.op[1].ratio_x100 <= 600 && t.op[1].level >= 30 && t.op[1].level <= 85);
        s = chal_score(&t, &u);
        hist[s / 10]++;
        if (t.op[1].ratio_x100 == 100 && t.op[1].level == 50 && t.op[0].ratio_x100 == 100)
            CHECK_EQ(s, 100);
    }
    CHECK(hist[10] <= 5);                                     /* 시작 그대로 만점인 목표는 아주 드물다 */
    printf("도전 점수 분포(시작 음색 대비, 10점 단위): ");
    for (i = 0; i <= 10; i++) printf("%d ", hist[i]);
    printf("\n");
    return t_done("challenge_test");
}
