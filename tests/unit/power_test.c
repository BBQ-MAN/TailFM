/* SPDX-License-Identifier: MPL-2.0 */
/* 배터리 % 와 볼륨 %: 환산, 이동 평균, 5 % 단위 이력, 상단 줄에 그릴 것, 손잡이 끝값 */
#include "t.h"
#include "../../app/play/power.c"

#include <string.h>

int main(void)
{
    int i, p, last;
    int32_t acc = 0;
    power_view_t v;
    /* 원시값 -> mV: 호스트 시뮬레이터의 '가득'(620) 약 4.0 V, 막대 문턱 531/561/591 은 3.43/3.62/3.81 V */
    CHECK_EQ(power_mv(0), 0);
    CHECK_EQ(power_mv(-5), 0);
    CHECK_NEAR(power_mv(620), 4000, 1);
    CHECK_NEAR(power_mv(531), 3426, 1);
    /* mV -> %: 끝값, 표의 점, 단조 증가, 사이 값 */
    CHECK_EQ(power_pct(0), 0);
    CHECK_EQ(power_pct(3300), 0);
    CHECK_EQ(power_pct(4200), 100);
    CHECK_EQ(power_pct(4500), 100);
    CHECK_EQ(power_pct(3840), 50);
    CHECK_EQ(power_pct(3950), 70);
    CHECK_EQ(power_pct(3945), 69);
    for (i = 3300, last = 0, p = 1; i <= 4300; i++) { if (power_pct(i) < last) p = 0; last = power_pct(i); }
    CHECK(p);
    /* 이동 평균: 일정한 값은 그대로, 튀는 값은 눌린다, 첫 값은 그대로 */
    CHECK_EQ(power_smooth(&acc, 3900), 3900);
    for (i = 0; i < 40; i++) p = power_smooth(&acc, 3900);
    CHECK_EQ(p, 3900);
    CHECK(power_smooth(&acc, 3700) > 3860);               /* 부하로 한 번 꺼진 값 */
    for (i = 0; i < 80; i++) p = power_smooth(&acc, 3700);
    CHECK_EQ(p, 3700);                                    /* 오래 가면 따라간다 */
    /* 5 % 단위 이력: 잡음 ±3 %는 표시가 안 바뀐다, 4 % 이상 가면 바뀐다 */
    CHECK_EQ(power_show(-1, 52), 50);
    CHECK_EQ(power_show(-1, 53), 55);
    CHECK_EQ(power_show(50, 53), 50);
    CHECK_EQ(power_show(50, 47), 50);
    CHECK_EQ(power_show(50, 54), 55);
    CHECK_EQ(power_show(50, 46), 45);
    CHECK_EQ(power_show(55, 54), 55);
    CHECK_EQ(power_show(55, 52), 55);                     /* 막 55 로 올랐다가 52 로 돌아와도 안 되돌아간다(51 이하면 내려간다) */
    CHECK_EQ(power_show(0, 2), 0);
    CHECK_EQ(power_show(100, 99), 100);
    { int s = power_show(-1, 60), flips = 0, k; for (k = 0; k < 200; k++) { int pct = 60 + ((k * 7) % 5) - 2, n = power_show(s, pct); if (n != s) flips++; s = n; } CHECK_EQ(flips, 0); }
    /* 상단 줄에 그릴 것 */
    power_view(0, 0, 85, &v); CHECK_EQ(v.icon, PW_ICON_NONE); CHECK(!strcmp(v.text, "85%")); CHECK_EQ(v.warn, 0);
    power_view(0, 0, 100, &v); CHECK(!strcmp(v.text, "100%"));
    power_view(0, 0, 5, &v); CHECK(!strcmp(v.text, "5%")); CHECK_EQ(v.warn, 2);
    power_view(0, 0, 0, &v); CHECK(!strcmp(v.text, "0%")); CHECK_EQ(v.warn, 2);
    power_view(0, 0, 15, &v); CHECK_EQ(v.warn, 1);
    power_view(0, 0, 20, &v); CHECK_EQ(v.warn, 0);
    power_view(1, 2, 40, &v); CHECK_EQ(v.icon, PW_ICON_BOLT); CHECK(!strcmp(v.text, "40%")); CHECK_EQ(v.warn, 0);   /* 충전 중: 번개, 경고 없음 */
    power_view(1, 2, 10, &v); CHECK_EQ(v.icon, PW_ICON_BOLT); CHECK_EQ(v.warn, 0);
    power_view(1, 1, 100, &v); CHECK_EQ(v.icon, PW_ICON_PLUG); CHECK(!strcmp(v.text, "100%"));
    power_view(1, -1, -1, &v); CHECK_EQ(v.icon, PW_ICON_PLUG); CHECK(!v.text[0]);                                 /* USB 전원만, 못 읽음: 플러그만 */
    power_view(0, -1, 70, &v); CHECK_EQ(v.icon, PW_ICON_NONE); CHECK(!strcmp(v.text, "70%"));
    power_view(0, -1, -1, &v); CHECK(!strcmp(v.text, "--%"));
    /* 볼륨: 끝에서 0·100 이 정확히, 가운데는 매끄럽게 */
    CHECK_EQ(vol_pct(0), 0);
    CHECK_EQ(vol_pct(51), 0);
    CHECK_EQ(vol_pct(VOL_LO), 0);
    CHECK_EQ(vol_pct(4096), 100);
    CHECK_EQ(vol_pct(4060), 100);
    CHECK_EQ(vol_pct(VOL_HI), 100);
    CHECK_EQ(vol_pct(2048), 50);
    CHECK_EQ(vol_pct(1000 + 2000), vol_pct(3000));
    for (i = 0, last = 0, p = 1; i <= 4096; i++) { int q = vol_pct(i); if (q < last || q - last > 1) p = 0; last = q; }
    CHECK(p);                                             /* 단조 증가, 한 번에 1 % 이하로만 뛴다 */
    CHECK(VOL_TH >= 4096 * 2 / 100);                      /* 문턱은 약 2 % */
    return t_done("power_test");
}
