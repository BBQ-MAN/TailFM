/* SPDX-License-Identifier: MPL-2.0 */
/* 그루브박스 시퀀서 핵심(D42). 장치와 무관한 순수 C: 박자를 표본 단위로 세고, 때가 되면 사건(드럼 치기·음 켜기/끄기·MIDI 클록)을 낸다.
 * 소리를 직접 내지 않는다. 오디오 쪽이 `groove_until` 로 다음 사건까지 표본 수를 받아 그만큼 그리고 `groove_advance` 를 부른다. */
#pragma once
#include <stdint.h>

#define GV_SR 44100
#define GV_TRACKS 4                     /* 0 드럼, 1 베이스, 2 코드, 3 리드 */
#define GV_NOTE_TRACKS 3
#define GV_MAXSTEP 32
#define GV_NPAT 16                      /* 사용자 패턴 수(플래시 개체 둘, 개체당 8) */
#define GV_CHAIN_MAX 16
#define GV_LANE_MASK 0x3F               /* 드럼 한 단계의 아래 6비트 = 레인, 0x80 = 악센트 */
#define GV_ACCENT 0x80

enum { GT_DRUM, GT_BASS, GT_CHORD, GT_LEAD };
enum { CH_NONE, CH_MAJOR, CH_MINOR, CH_SEVENTH, CH_N };   /* 코드 트랙이 한 음으로 누르면 쌓는 화음 */

typedef struct { uint8_t note, vel, len; } gstep_t;       /* len = 단계 수, 0 이면 쉼표 */

typedef struct {
    uint8_t len;                        /* 8·16·32 */
    uint8_t tempo;                      /* BPM 40..240 */
    uint8_t swing;                      /* 50..75 (%) */
    uint8_t chord_type;
    uint8_t patch[GV_NOTE_TRACKS];      /* 베이스·코드·리드의 음색 번호(통합 목록 색인) */
    uint8_t kit;
    uint8_t origin;                     /* 0xFF = 직접 만든 것, 아니면 예제 번호(이름 표시용) */
    uint8_t drum[GV_MAXSTEP];
    gstep_t n[GV_NOTE_TRACKS][GV_MAXSTEP];
} gpat_t;

enum { GE_DRUM, GE_ON, GE_OFF, GE_CLOCK, GE_START, GE_STOP };
typedef struct { uint8_t type, track, a, b; } gev_t;      /* DRUM a=레인 b=세기 · ON a=음 b=세기 · OFF a=음 */
typedef void (*gsink_t)(void *ctx, const gev_t *e);

enum { CLK_INT, CLK_EXT };

typedef struct {
    gpat_t pat[GV_NPAT];
    uint8_t cur;                        /* 지금 재생(편집) 중인 패턴 */
    int8_t pending;                     /* 패턴 끝에서 바꿀 패턴, -1 없음 */
    uint8_t chain[GV_CHAIN_MAX];
    uint8_t chain_len, chain_on, chain_pos;
    uint8_t mute, solo;                 /* 트랙 비트마스크 */
    uint8_t clock_src;                  /* CLK_INT / CLK_EXT */
    uint8_t clock_out;                  /* 1 이면 MIDI 클록을 내보낸다(내부 시계일 때) */
    uint8_t rec_len;                    /* 녹음 때 음 길이(단계) */
    /* 실행 상태 */
    uint8_t running;
    uint8_t step;                       /* 다음에 칠 단계 */
    int8_t played;                      /* 방금 친 단계(재생 위치 표시), -1 없음 */
    uint8_t gate[GV_NOTE_TRACKS];       /* 켜진 음이 꺼질 때까지 남은 단계 */
    uint8_t held[GV_NOTE_TRACKS][4];    /* 켜진 음(코드는 최대 4개) */
    uint8_t nheld[GV_NOTE_TRACKS];
    int64_t step_cd, tick_cd;           /* 다음 단계·다음 클록까지 남은 시간(1/65536 표본) */
    int64_t elapsed;                    /* 마지막 단계에서 지난 시간(녹음 양자화용) */
    uint8_t ext_run;                    /* 바깥 시계로 도는 중 */
    uint32_t ext_n;                     /* 시작 이후 받은 클록 수 */
    int64_t ext_est;                    /* 클록 간격 추정(1/65536 표본) */
    int64_t ext_age;                    /* 마지막 클록 이후 시간 */
} groove_t;

void groove_init(groove_t *g);
void groove_pat_clear(gpat_t *p);
int64_t groove_step_fp(int bpm);        /* 16분음표 한 단계의 길이(1/65536 표본) */
int groove_pat_valid(const gpat_t *p);  /* 플래시에서 읽은 값 검사(범위 밖이면 0) */

void groove_start(groove_t *g, gsink_t s, void *ctx);
void groove_stop(groove_t *g, gsink_t s, void *ctx);          /* 켜진 음을 모두 끄고 멈춘다 */
int groove_until(const groove_t *g, int max);                  /* 다음 사건까지 그려도 되는 표본 수(≤max) */
void groove_advance(groove_t *g, int n, gsink_t s, void *ctx);

void groove_ext_clock(groove_t *g, uint8_t status, gsink_t s, void *ctx);   /* 0xF8 클록 · 0xFA 시작 · 0xFB 계속 · 0xFC 정지 */

int groove_audible(const groove_t *g, int track);
void groove_release_track(groove_t *g, int track, gsink_t s, void *ctx);    /* 그 트랙의 켜진 음을 끈다(뮤트 직후 등) */
void groove_set_pattern(groove_t *g, int idx, gsink_t s, void *ctx);        /* 멈춰 있으면 곧바로, 돌고 있으면 패턴 끝에서 */
int groove_rec_step(const groove_t *g);                       /* 지금 누르면 들어갈 단계(가장 가까운 단계) */
void groove_rec_note(groove_t *g, int track, int note, int vel);
void groove_rec_drum(groove_t *g, int lane, int vel);
