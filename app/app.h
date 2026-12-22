/* SPDX-License-Identifier: MPL-2.0 */
/* 꼬리FM(TailFM): 앱이 플랫폼(fm1-base)과 맺는 약속. device/unity.c 와 host/plat_host.c 가 읽는다. */
#pragma once
#include <stdint.h>
#include "plat.h"

#define APP_NAME "TAILFM"
#define APP_BATTERY_RAW                  /* 배터리 원시값·충전 상태(상단 줄의 %) */
#define APP_SPLASH_RGB RGB(255, 176, 64)
#define APP_BLOCK 128u                   /* 오디오 한 블록의 프레임 수: 44.1 kHz 에서 2.9 ms */
#define APP_TOUCH                        /* 건반의 세기(velocity)를 쓴다 (lib/touch.h) */
#define APP_CANVAS_PX (240u * 240u)      /* 화면 전체를 한 번에 그린다(풀 RAM 115 KB) */

/* 저장 공간: 설정+진도, 플랫폼의 패널 보정, 블루투스의 주소와 본딩(플랫폼이 쓴다) */
enum { OBJ_SETTINGS, OBJ_PANEL, OBJ_BLE, OBJ_USER, OBJ_GROOVE_A, OBJ_GROOVE_B, OBJ_GROOVE_S, OBJ_PLAY, OBJ_NOBJ };
/* 새 개체(사용자 음색, 그루브 패턴 8+8, 그루브 설정, 연주 설정)는 데이터 영역 0xD0000~0xD9FFF(개체마다 4 KiB 두 칸). 번호는 이 순서를 지킨다 */
#define APP_STORE_MAP {0xFC000u, 0xDC000u, 0xDE000u, 0xD0000u, 0xD2000u, 0xD4000u, 0xD6000u, 0xD8000u}

/* MIDI 클록 내보내기(그루브박스): 10 kHz 틱에서 때가 된 클록을 보낸다 */
#define APP_TICK_FAST
void app_tick_fast(void);

/* 블루투스 MIDI(D7): 장치 찾기 화면(lib/btdev.h)과, 켜고 끈 설정을 부팅 때 따른다 */
#define APP_BTDEV
#define APP_BLE_AT_BOOT (tailfm_ble_on())
int tailfm_ble_on(void);

/* 화면 미러링(시험용 빌드 FM1B_MIRROR=1): 컴퓨터가 화면 일부를 놓치면 다음 프레임에 전체를 다시 그린다 */
#define APP_REDRAW
void app_redraw(void);

/* 개발용 읽기(fm1_remote.py log): 오디오 부하·끊김·화면 그리는 시간. 실기기 측정용 */
#define APP_LOG
void app_log(void (*line)(const char *t));

/* 시험용 SysEx(F0 7D 54 46 ...): 기기에서 체감 시험을 돌릴 때 앱 상태를 읽고 단계로 옮긴다(tools/device_run.py).
 * 호스트 시뮬레이터와 시험 빌드(FM1B_MIRROR=1)에만 있다 — 릴리스 이미지에는 들어가지 않는다 */
#if defined(PLAT_HOST) || FM1B_MIRROR
#define APP_SYSEX
int app_sysex(const uint8_t *p, uint32_t n);
#endif

void app_init(void);                     /* 부팅: 엔진, 저장된 설정 */
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12);   /* 오디오 인터럽트: 스테레오 n 프레임, 24비트 */
void app_panic(void);                    /* 지금 조용히(플래시를 다시 쓰기 전) */
void app_ui_init(void);                  /* 스플래시 다음 첫 화면 */
void app_frame(void);                    /* 화면과 입력, 초당 약 60번 */
void app_input_only(void);               /* 프레임 사이: 입력만 */
void app_say(const char *a, const char *b);   /* 짧은 알림(화면 읽기 프로그램에도) */

/* 호스트 시뮬레이터의 시험 도구(스크립트의 expect 와 우리 명령) */
#define APP_HOST_EXPECT
int app_expect(const char *what, int *got);
#define APP_HOST_CMD
int app_host_cmd(const char *cmd, const char *a, const char *b, const char *c, const char *d);
/* 시뮬레이터의 reboot: 전원을 껐다 켜면 RAM 이 잊는 것(연주 설정 따위)을 잊는다. 저장된 것만 남아야 "껐다 켜도 남는다"는 시험이 참이다 */
#define APP_HOST_REBOOT
void app_host_reboot(void);
#define APP_HOST_FAILS
int app_host_fails(void);
