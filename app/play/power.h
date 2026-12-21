/* SPDX-License-Identifier: MPL-2.0 */
/* 상단 줄의 배터리 %와 볼륨 팝업: 값 환산만 하는 순수 함수들(장치와 무관, 호스트에서 단위 시험) */
#pragma once
#include <stdint.h>

/* ---- 배터리: ADC 원시값(10비트, plat_battery_raw) → 전압 → % ----
 * 전압 = 원시값 x 6.452 mV: ADC 기준 3.3 V, 분압 1:2 로 본 가정이다(기기 회로도 없음; 실기기 USB 충전 완료 값으로 확인: D52). */
#define PW_MV_PER_1000 6452
#define PW_STEP 5                                  /* 표시는 5 % 단위 */
#define PW_WARN 15                                 /* 이하: 색으로 경고 */
#define PW_LOW 5                                   /* 이하: 저장 권유 */
int power_mv(int32_t raw);                         /* 밀리볼트(원시값 <= 0 이면 0) */
int power_pct(int mv);                             /* 0..100(리튬이온 1셀 표를 이어 그은 값) */
int power_smooth(int32_t *acc, int mv);            /* 4초 정도의 이동 평균(반올림한 mV). 첫 값은 그대로 */
int power_show(int shown, int pct);                /* 표시값(5 단위, 없으면 -1)을 추정값 쪽으로: 4 % 이상 벗어나야 바뀐다 */

/* 상단 줄에 그릴 것 */
enum { PW_ICON_NONE, PW_ICON_BOLT, PW_ICON_PLUG };
typedef struct {
    uint8_t icon;                                  /* PW_ICON_* */
    uint8_t warn;                                  /* 0 보통, 1 15 % 이하, 2 5 % 이하 */
    char text[8];                                  /* "85%", "--%", 비어 있음(플러그만) */
} power_view_t;
/* usb: 컴퓨터가 전원을 준다(plat_battery()==4), chg: plat_battery_charging()(-1 모름, 0 배터리로, 1 5 V 있고 충전기 안 돎, 2 충전 중),
 * shown: power_show 의 값(-1 아직 못 읽음) */
void power_view(int usb, int chg, int shown, power_view_t *v);

/* ---- 볼륨: MASTER 손잡이(0..4096) → 0..100 % ---- */
#define VOL_LO 64                                  /* 이 아래는 0 %, 이 위(4096 - VOL_HI)는 100 %: 손잡이 끝에서 정확히 0·100 이 나오게 */
#define VOL_HI 4032
#define VOL_TH 82                                  /* 팝업을 띄우는 움직임(약 2 %): 손잡이 흔들림은 넘기지 않는다 */
#define VOL_TH_ON 41                               /* 팝업이 떠 있는 동안 값을 따라가는 움직임(약 1 %) */
#define VOL_MS 1200                                /* 팝업이 떠 있는 시간 */
int vol_pct(int32_t pot);
