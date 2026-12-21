/* SPDX-License-Identifier: MPL-2.0 */
/* 오디오 쪽 연결부: 화면 쪽(app_frame)이 사건을 줄(큐)에 넣고, 오디오 인터럽트(app_render)가 블록 앞에서 꺼내 쓴다.
 * 패치는 시퀀스 번호로 감싼 공유 칸으로 넘긴다(쓰는 중에 읽으면 그 블록은 건너뛴다). */
#include "fm_engine.h"
#include "scope.h"

static fm_engine_t eng;
static scope_t scope;                     /* 실제 출력(MASTER 앞)을 떠 두는 고리 버퍼: 실시간 그래프의 재료 */

typedef struct {
    uint8_t t, a, b, c;
} aev_t;
enum { AE_NOTE_ON = 1, AE_NOTE_OFF, AE_ALL_OFF, AE_PANIC };
#define AQ_N 32u
static aev_t aq[AQ_N];
static volatile uint32_t aq_w, aq_r;
static fm_patch_t ap_shared;
static volatile uint32_t ap_seq;
static uint32_t ap_seen;
static float gain_now;                    /* MASTER 로 부드럽게 따라가는 이득(찰칵 소리 방지) */
static volatile uint32_t audio_notes;     /* 눌린 음 수(시험·화면용) */
static volatile int32_t audio_last_note = -1;
static volatile uint32_t audio_master_q12;   /* MASTER 다이얼의 지금 값(수업의 'MASTER 돌려 보기'가 바뀜을 알아챈다) */

/* 바깥(USB·TRS·블루투스)에서 들어온 눌린 음을 화면 쪽에 알리는 줄: 수업이 건반 대신 받는다. 가득 차면 버린다 */
#define EQ_N 16u
static uint8_t ext_q[EQ_N];
static volatile uint32_t ext_w, ext_r;
static int audio_ext_pop(void)
{
    uint32_t r = ext_r;
    if (r == ext_w)
        return -1;
    ext_r = r + 1u;
    return ext_q[r % EQ_N];
}

static void audio_push(uint8_t t, uint8_t a, uint8_t b)
{
    uint32_t w = aq_w;
    if (w - aq_r >= AQ_N)
        return;                           /* 가득 차면 버린다(사람 손으로는 일어나지 않는다) */
    aq[w % AQ_N].t = t;
    aq[w % AQ_N].a = a;
    aq[w % AQ_N].b = b;
    aq_w = w + 1u;
}

static void audio_note_on(uint8_t note, uint8_t vel)
{
    audio_push(AE_NOTE_ON, note, vel);
    audio_last_note = note;
    audio_notes++;
}
static void audio_note_off(uint8_t note) { audio_push(AE_NOTE_OFF, note, 0); }
static void audio_all_off(void) { audio_push(AE_ALL_OFF, 0, 0); }

static void audio_set_patch(const fm_patch_t *p)
{
    uint32_t i;
    const uint8_t *s = (const uint8_t *)p;
    uint8_t *d = (uint8_t *)&ap_shared;
    ap_seq++;                             /* 홀수: 쓰는 중 */
    for (i = 0; i < sizeof *p; i++)
        d[i] = s[i];
    ap_seq++;
}

static void audio_midi_in(void)           /* 오디오 인터럽트: USB·TRS·블루투스로 들어온 음(어느 길이든 같다) */
{
    uint32_t pkt;
    int port;
    while (plat_midi_in(&pkt, &port)) {
        uint32_t st = (pkt >> 8) & 0xFFu, d1 = (pkt >> 16) & 0x7Fu, d2 = pkt >> 24;
        if ((st & 0xF0u) == 0x90u && d2) {
            fm_note_on(&eng, (uint8_t)d1, (uint8_t)d2);
            audio_last_note = (int32_t)d1;
            if (ext_w - ext_r < EQ_N) {
                ext_q[ext_w % EQ_N] = (uint8_t)d1;
                ext_w++;
            }
        } else if ((st & 0xF0u) == 0x80u || (st & 0xF0u) == 0x90u) {
            fm_note_off(&eng, (uint8_t)d1);
        } else if ((st & 0xF0u) == 0xB0u && d1 == 123u) {
            fm_all_notes_off(&eng);
        }
    }
}

void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    uint32_t i, s1, s2;
    float target = (float)master_q12 * (1.0f / 4096.0f);
    audio_master_q12 = master_q12;
    /* 패치를 먼저 적용한다: 화면 쪽은 "패치 바꾸기 → 건반 누르기" 순서로 보내므로, 새 음이 새 패치로 시작해야 한다 */
    s1 = ap_seq;
    if (s1 != ap_seen && !(s1 & 1u)) {
        fm_patch_t tmp = ap_shared;
        s2 = ap_seq;
        if (s1 == s2) {
            fm_set_patch(&eng, &tmp);
            ap_seen = s1;
        }
    }
    while (aq_r != aq_w) {
        const aev_t *a = &aq[aq_r % AQ_N];
        if (a->t == AE_NOTE_ON)
            fm_note_on(&eng, a->a, a->b);
        else if (a->t == AE_NOTE_OFF)
            fm_note_off(&eng, a->a);
        else if (a->t == AE_ALL_OFF)
            fm_all_notes_off(&eng);
        else if (a->t == AE_PANIC)
            fm_panic(&eng);
        aq_r++;
    }
    audio_midi_in();
    fm_render(&eng, lr, n);
    scope_push(&scope, lr, n);
    for (i = 0; i < n; i++) {
        float g;
        gain_now += (target - gain_now) * 0.004f;
        g = gain_now;
        lr[2u * i] = (int32_t)((float)lr[2u * i] * g);
        lr[2u * i + 1u] = (int32_t)((float)lr[2u * i + 1u] * g);
    }
}

void app_panic(void) { fm_panic(&eng); }
