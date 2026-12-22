/* SPDX-License-Identifier: MPL-2.0 */
/* 오디오 쪽 연결부: 화면 쪽(app_frame)이 사건을 줄(큐)에 넣고, 오디오 인터럽트(app_render)가 블록 앞에서 꺼내 쓴다.
 * 패치는 시퀀스 번호로 감싼 공유 칸으로 넘긴다(쓰는 중에 읽으면 그 블록은 건너뛴다). */
#include "fm_engine.h"
#include "scope.h"
#include "drum.h"
#include "groove.h"

static fm_engine_t eng;                   /* 자유 연주·수업의 소리 */
static fm_engine_t geng[GV_NOTE_TRACKS];  /* 그루브박스의 베이스·코드·리드(트랙마다 따로: D42) */
static drum_t drum;
static groove_t grv;                      /* 패턴과 박자 상태. 패턴은 화면 쪽이 바로 고치고, 시작·정지는 줄로 보낸다 */
static const fm_patch_t *unified_patch(int idx);   /* 음색 통합 목록(app.c 뒤쪽): 기본 12 + 라이브러리 + 사용자 */
static volatile uint8_t gv_mode;          /* 그루브박스 화면이 열려 있다: 건반이 고른 트랙의 엔진으로 간다 */
static volatile uint8_t gv_target;        /* 건반 대상: 0 자유 연주 엔진, 1~3 베이스·코드·리드, 4 드럼 */
static volatile uint8_t gv_patch_gen;     /* 음색 내용이 바뀌었다(사용자 칸 저장·편집): 트랙 엔진이 다시 읽는다 */
static scope_t scope;                     /* 실제 출력(MASTER 앞)을 떠 두는 고리 버퍼: 실시간 그래프의 재료 */

typedef struct {
    uint8_t t, a, b, c;
} aev_t;
enum { AE_NOTE_ON = 1, AE_NOTE_OFF, AE_ALL_OFF, AE_PANIC, AE_G_START, AE_G_STOP, AE_G_RELEASE, AE_DRUM };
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

static void audio_push(uint8_t t, uint8_t a, uint8_t b, uint8_t c)
{
    uint32_t w = aq_w;
    if (w - aq_r >= AQ_N)
        return;                           /* 가득 차면 버린다(사람 손으로는 일어나지 않는다) */
    aq[w % AQ_N].t = t;
    aq[w % AQ_N].a = a;
    aq[w % AQ_N].b = b;
    aq[w % AQ_N].c = c;
    aq_w = w + 1u;
}

/* 건반 눌림·뗌: 목표 엔진은 눌렀을 때 정해져 뗄 때도 같은 곳으로 간다(건반을 누른 채 트랙을 바꿔도 그 음을 그 엔진에서 끈다) */
static void audio_note_on_to(uint8_t target, uint8_t note, uint8_t vel)
{
    if (target == 4)
        audio_push(AE_DRUM, (uint8_t)(note % 6u), vel, 0);
    else
        audio_push(AE_NOTE_ON, note, vel, target);
    audio_last_note = note;
    audio_notes++;
}
static void audio_note_off_to(uint8_t target, uint8_t note)
{
    if (target != 4)
        audio_push(AE_NOTE_OFF, note, 0, target);
}
static void audio_note_on(uint8_t note, uint8_t vel) { audio_note_on_to(0, note, vel); }
static void audio_note_off(uint8_t note) { audio_note_off_to(0, note); }
static void audio_all_off(void) { audio_push(AE_ALL_OFF, 0, 0, 0); }
static void audio_groove_start(void) { audio_push(AE_G_START, 0, 0, 0); }
static void audio_groove_stop(void) { audio_push(AE_G_STOP, 0, 0, 0); }
static void audio_groove_release(int track) { audio_push(AE_G_RELEASE, (uint8_t)track, 0, 0); }

/* ---- 아르페지에이터: 누른 음을 돌아가며 한 음씩 낸다. 표본 단위로 센다(그루브박스와 같은 방식) ---- */
enum { ARP_UP, ARP_DOWN, ARP_UPDOWN, ARP_RANDOM, ARP_NMODE };
static const uint8_t ARP_RATE[8] = {3, 4, 6, 8, 10, 12, 16, 20};   /* 속도 칸 → 초당 음 수 */
static struct {
    volatile uint8_t on, mode, oct, rate;     /* 화면 쪽이 정한다: 모드 0..3, 옥타브 범위 1..4, 속도 0..7 */
    uint8_t held[12], vel[12], nheld;         /* 누른 음(낮은 음부터) */
    uint16_t idx;
    int8_t dir;
    uint8_t sounding, snote;
    float cd, gate;
    uint32_t rng;
} arp;

static int arp_len(void) { return arp.nheld * (arp.oct < 1 ? 1 : arp.oct > 4 ? 4 : arp.oct); }
static void arp_off_now(void)
{
    if (arp.sounding) {
        fm_note_off(&eng, arp.snote);
        arp.sounding = 0;
    }
}
static void arp_clear(void)
{
    arp_off_now();
    arp.nheld = 0;
    arp.idx = 0;
    arp.dir = 1;
    arp.cd = 0.0f;
}
static void arp_press(uint8_t note, uint8_t vel)
{
    int i, j;
    for (i = 0; i < arp.nheld && arp.held[i] < note; i++)
        ;
    if (i < arp.nheld && arp.held[i] == note)
        return;
    if (arp.nheld >= 12)
        return;
    for (j = arp.nheld; j > i; j--) {
        arp.held[j] = arp.held[j - 1];
        arp.vel[j] = arp.vel[j - 1];
    }
    arp.held[i] = note;
    arp.vel[i] = vel;
    if (!arp.nheld)
        arp.cd = 0.0f;                    /* 처음 누른 음은 곧바로 */
    arp.nheld++;
}
static void arp_release(uint8_t note)
{
    int i;
    for (i = 0; i < arp.nheld && arp.held[i] != note; i++)
        ;
    if (i == arp.nheld)
        return;
    for (; i + 1 < arp.nheld; i++) {
        arp.held[i] = arp.held[i + 1];
        arp.vel[i] = arp.vel[i + 1];
    }
    arp.nheld--;
}
static int arp_until(void)
{
    float m;
    if (!arp.sounding && !arp.nheld)
        return 0x7FFFFFFF;
    m = arp.nheld ? arp.cd : 1e9f;
    if (arp.sounding && arp.gate < m)
        m = arp.gate;
    return m < 1.0f ? 0 : m > 1e8f ? 0x7FFFFFFF : (int)m;
}
static void arp_advance(int n)
{
    arp.cd -= (float)n;
    arp.gate -= (float)n;
    if (arp.sounding && arp.gate < 1.0f)
        arp_off_now();
    if (arp.nheld && arp.cd < 1.0f) {
        int len = arp_len(), k;
        float period = 44100.0f / (float)ARP_RATE[arp.rate & 7u];
        uint8_t note;
        switch (arp.mode) {
        case ARP_DOWN:
            arp.idx = (uint16_t)(arp.idx % len);
            k = len - 1 - arp.idx;
            arp.idx = (uint16_t)((arp.idx + 1) % len);
            break;
        case ARP_UPDOWN:                  /* 오르고 내리되 끝 음은 두 번 치지 않는다 */
            if (len < 2) {
                k = 0;
            } else {
                int i = (int)(arp.idx % (uint32_t)(2 * len - 2));
                k = i < len ? i : 2 * len - 2 - i;
                arp.idx = (uint16_t)((i + 1) % (2 * len - 2));
            }
            break;
        case ARP_RANDOM:
            arp.rng = arp.rng * 1664525u + 1013904223u;
            k = (int)((arp.rng >> 16) % (uint32_t)len);
            break;
        default:
            arp.idx = (uint16_t)(arp.idx % len);
            k = arp.idx;
            arp.idx = (uint16_t)((arp.idx + 1) % len);
            break;
        }
        {
            int base = arp.held[k % arp.nheld] + 12 * (k / arp.nheld);
            note = (uint8_t)(base > 127 ? 127 : base);
        }
        arp_off_now();
        fm_note_on(&eng, note, arp.vel[k % arp.nheld]);
        arp.snote = note;
        arp.sounding = 1;
        arp.gate = period * 0.6f;
        arp.cd += period;
        if (arp.cd < 1.0f)
            arp.cd = period;
    }
}

/* ---- MIDI 클록 내보내기: 오디오가 사건 시각을 정해 두면 10 kHz 틱이 때가 되었을 때 보낸다(블록 하나의 떨림을 없애려고) ---- */
typedef struct { uint32_t due; uint8_t st; } rtq_t;
#define RT_N 64u
static rtq_t rtq[RT_N];
static volatile uint32_t rt_w, rt_r;
static uint32_t rt_vt;                    /* 지금 그리는 블록이 시작하는 시각(plat_ticks24) 추정 */
static uint32_t rt_blk_pos;               /* 블록 안 표본 위치(사건을 쪼개 그리는 동안) */
#define RT_MARGIN (3u * 1000u * PLAT_TICKS_PER_US)   /* 앞서 계산해 두는 여유 3 ms */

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

/* 그루브박스 사건 → 소리(오디오 인터럽트). 클록은 때를 정해 줄에 넣는다 */
static void rt_push(uint8_t st)
{
    uint32_t w = rt_w;
    float off = (float)rt_blk_pos * ((float)PLAT_TICKS_PER_US * 1e6f / 44100.0f);
    if (w - rt_r >= RT_N)
        return;
    rtq[w % RT_N].due = rt_vt + RT_MARGIN + (uint32_t)off;
    rtq[w % RT_N].st = st;
    rt_w = w + 1u;
}

static void gv_sink(void *ctx, const gev_t *e)
{
    (void)ctx;
    switch (e->type) {
    case GE_DRUM: drum_hit(&drum, e->a, e->b); break;
    case GE_ON: fm_note_on(&geng[e->track - 1], e->a, e->b); break;
    case GE_OFF: fm_note_off(&geng[e->track - 1], e->a); break;
    case GE_CLOCK: rt_push(0xF8u); break;
    case GE_START: rt_push(0xFAu); break;
    case GE_STOP: rt_push(0xFCu); break;
    default: break;
    }
}

/* 10 kHz 틱(app.h APP_TICK_FAST): 때가 된 클록을 USB 로 바로 보내고 블루투스에도 보낸다 */
void app_tick_fast(void)
{
    while (rt_r != rt_w) {
        const rtq_t *q = &rtq[rt_r % RT_N];
        uint32_t pkt = 0x0Fu | (uint32_t)q->st << 8;
#ifndef PLAT_HOST                         /* (시뮬레이터의 시계는 실제 시간이라 시뮬레이션 속도와 맞지 않는다: 바로 보낸다) */
        if ((int32_t)(plat_ticks24() - q->due) < 0)
            break;
#endif
        plat_midi_rt(pkt);
        plat_midi_send(pkt, TO_BLE);
        rt_r++;
    }
}

static void audio_midi_in(void)           /* 오디오 인터럽트: USB·TRS·블루투스로 들어온 음(어느 길이든 같다) */
{
    uint32_t pkt;
    int port;
    while (plat_midi_in(&pkt, &port)) {
        uint32_t st = (pkt >> 8) & 0xFFu, d1 = (pkt >> 16) & 0x7Fu, d2 = pkt >> 24;
        if (st >= 0xF8u) {                /* 시스템 실시간: 클록·시작·계속·정지 */
            groove_ext_clock(&grv, (uint8_t)st, gv_sink, 0);
        } else if ((st & 0xF0u) == 0x90u && d2) {
            fm_engine_t *te = gv_mode && gv_target >= 1 && gv_target <= 3 ? &geng[gv_target - 1] : &eng;
            if (gv_mode && gv_target == 4)
                drum_hit(&drum, (int)(d1 % 6u), (int)d2);
            else
                fm_note_on(te, (uint8_t)d1, (uint8_t)d2);
            audio_last_note = (int32_t)d1;
            if (ext_w - ext_r < EQ_N) {
                ext_q[ext_w % EQ_N] = (uint8_t)d1;
                ext_w++;
            }
        } else if ((st & 0xF0u) == 0x80u || (st & 0xF0u) == 0x90u) {
            fm_note_off(&eng, (uint8_t)d1);
            if (gv_mode && gv_target >= 1 && gv_target <= 3)
                fm_note_off(&geng[gv_target - 1], (uint8_t)d1);
        } else if ((st & 0xF0u) == 0xB0u && d1 == 123u) {
            fm_all_notes_off(&eng);
        }
    }
}

/* 패턴이 가리키는 음색·드럼 틀을 트랙 엔진에 올린다(패턴이 바뀌거나 음색 내용이 바뀌었을 때만) */
static void gv_apply_patches(void)
{
    static uint8_t seen[GV_NOTE_TRACKS] = {0xFF, 0xFF, 0xFF}, kit = 0xFF, gen = 0xFF, cur = 0xFF;
    const gpat_t *p = &grv.pat[grv.cur % GV_NPAT];
    int t;
    for (t = 0; t < GV_NOTE_TRACKS; t++)
        if (seen[t] != p->patch[t] || gen != gv_patch_gen || cur != grv.cur) {
            fm_set_patch(&geng[t], unified_patch(p->patch[t]));
            seen[t] = p->patch[t];
        }
    if (kit != p->kit) {
        drum_set_kit(&drum, p->kit);
        kit = p->kit;
    }
    gen = gv_patch_gen;
    cur = grv.cur;
}

static int gv_busy(void)
{
    int t;
    if (gv_mode || grv.running)
        return 1;
    for (t = 0; t < GV_NOTE_TRACKS; t++)
        if (fm_active_voices(&geng[t]))
            return 1;
    return drum_active(&drum);
}

static const uint16_t GV_LEVEL[4] = {230, 256, 240, 256};   /* 드럼·베이스·코드·리드 섞는 비율(/256). 트랙마다 256 을 넘기지 않는다(24비트 × 비율이 32비트를 넘는다). 드럼 순간 최대가 가장 커서 나머지를 올려도 한도기(0.8)에 걸리지 않게 드럼을 낮게 둔다(D57) */

static void gv_mix_add(int32_t *mix, const int32_t *src, uint32_t frames, uint32_t lv)
{
    uint32_t i;
    for (i = 0; i < 2u * frames; i++)
        mix[i] += (src[i] * (int32_t)lv) >> 8;       /* 24비트 × 256 은 32비트에 들어간다(기기에서는 64비트 곱을 피한다) */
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
    {
        uint32_t now = plat_ticks24();
        int32_t d = (int32_t)(rt_vt - now);
        if (d < 0 || d > (int32_t)(3u * RT_MARGIN))
            rt_vt = now;                  /* 시각 어긋남이 크면 다시 맞춘다 */
    }
    while (aq_r != aq_w) {
        const aev_t *a = &aq[aq_r % AQ_N];
        fm_engine_t *te = a->c >= 1 && a->c <= GV_NOTE_TRACKS ? &geng[a->c - 1] : &eng;
        if (a->t == AE_NOTE_ON) {
            if (a->c == 0 && arp.on)
                arp_press(a->a, a->b);
            else
                fm_note_on(te, a->a, a->b);
        } else if (a->t == AE_NOTE_OFF) {
            if (a->c == 0 && arp.on)
                arp_release(a->a);
            else
                fm_note_off(te, a->a);
        } else if (a->t == AE_DRUM)
            drum_hit(&drum, a->a, a->b);
        else if (a->t == AE_ALL_OFF) {
            int t;
            arp_clear();
            fm_hush(&eng);
            for (t = 0; t < GV_NOTE_TRACKS; t++)
                fm_hush(&geng[t]);
            drum_stop(&drum);
        } else if (a->t == AE_PANIC) {
            int t;
            fm_panic(&eng);
            for (t = 0; t < GV_NOTE_TRACKS; t++)
                fm_panic(&geng[t]);
            drum_stop(&drum);
        } else if (a->t == AE_G_START) {
            groove_start(&grv, gv_sink, 0);
        } else if (a->t == AE_G_STOP) {
            groove_stop(&grv, gv_sink, 0);
        } else if (a->t == AE_G_RELEASE) {
            groove_release_track(&grv, a->a, gv_sink, 0);
        }
        aq_r++;
    }
    audio_midi_in();
    if (!arp.on && (arp.nheld || arp.sounding))
        arp_clear();
    if (!gv_busy() && !arp.on && !arp.sounding) {         /* 평소(자유 연주·수업): 엔진 하나를 곧바로 그린다 */
        fm_render(&eng, lr, n);
    } else {
        static int32_t mix[2u * APP_BLOCK], tmp[2u * APP_BLOCK];
        uint32_t pos = 0;
        int t;
        gv_apply_patches();
        for (i = 0; i < 2u * n; i++)
            mix[i] = 0;
        while (pos < n) {                  /* 그루브박스·아르페지오 사건 경계에서 쪼개 그린다(표본 단위 박자) */
            int c = (int)(n - pos);
            if (grv.running) {
                int u = groove_until(&grv, c);
                c = u < c ? u : c;
            }
            {
                int u = arp.on ? arp_until() : 0x7FFFFFFF;
                c = u < c ? u : c;
            }
            if (c > 0) {
                fm_render(&eng, tmp, (uint32_t)c);
                gv_mix_add(mix + 2u * pos, tmp, (uint32_t)c, 256u);
                for (t = 0; t < GV_NOTE_TRACKS; t++)
                    if (fm_active_voices(&geng[t])) {
                        fm_render(&geng[t], tmp, (uint32_t)c);
                        gv_mix_add(mix + 2u * pos, tmp, (uint32_t)c, GV_LEVEL[t + 1]);
                    }
                if (drum_active(&drum)) {
                    drum_render(&drum, tmp, (uint32_t)c);
                    gv_mix_add(mix + 2u * pos, tmp, (uint32_t)c, GV_LEVEL[0]);
                }
            }
            pos += (uint32_t)c;
            rt_blk_pos = pos;
            if (grv.running)
                groove_advance(&grv, c, gv_sink, 0);
            if (arp.on)
                arp_advance(c);
        }
        rt_vt += (uint32_t)((float)n * ((float)PLAT_TICKS_PER_US * 1e6f / 44100.0f));
        for (i = 0; i < 2u * n; i++) {     /* 합친 소리의 마지막 부드러운 제한기: 0.8 까지는 그대로 */
            float x = (float)mix[i] * (1.0f / 8388608.0f), a = x < 0.0f ? -x : x, y = a;
            if (a > 0.8f) {
                float s3 = (a - 0.8f) * 2.5f;
                s3 = s3 > 1.0f ? 1.0f : s3;
                y = 0.8f + 0.2f * (2.0f * s3 - s3 * s3);
            }
            lr[i] = (int32_t)((x < 0.0f ? -y : y) * 8388607.0f);
        }
    }
    scope_push(&scope, lr, n);
    for (i = 0; i < n; i++) {
        float g;
        gain_now += (target - gain_now) * 0.004f;
        g = gain_now;
        lr[2u * i] = (int32_t)((float)lr[2u * i] * g);
        lr[2u * i + 1u] = (int32_t)((float)lr[2u * i + 1u] * g);
    }
}

void app_panic(void)
{
    int t;
    fm_panic(&eng);
    for (t = 0; t < GV_NOTE_TRACKS; t++)
        fm_panic(&geng[t]);
    drum_stop(&drum);
}

static void audio_engines_init(void)
{
    int t;
    fm_engine_init(&eng);
    for (t = 0; t < GV_NOTE_TRACKS; t++)
        fm_engine_init(&geng[t]);
    fm_set_voices(&geng[0], 2);           /* 베이스: 한 음 + 꼬리 */
    fm_set_voices(&geng[1], 4);           /* 코드: 4화음 */
    fm_set_voices(&geng[2], 4);           /* 리드 */
    drum_init(&drum);
    groove_init(&grv);
    arp.on = 0; arp.mode = ARP_UP; arp.oct = 1; arp.rate = 3; arp.rng = 12345u; arp.dir = 1;
}
