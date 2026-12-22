/* SPDX-License-Identifier: MPL-2.0 */
/* 그루브박스 화면(SC_GROOVE): 박자 칸 편집·재생·녹음·저장. 시퀀서 핵심은 groove/groove.c, 소리는 audio.c. app.c 가 free_ui.c 뒤에서 포함한다.
 * 화면(ge.page): 0 본 화면, 1·2 설정(GLO), 3 예제 박자(EDIT). 건반 0~15번 = 박자 칸 16개, 16번부터 = 연주(녹음 대상) */
#include "groove_ex.h"

enum { GP_MAIN, GP_SET_A, GP_SET_B, GP_EX };
static struct {
    uint8_t page;
    uint8_t track;                       /* 0 드럼, 1 베이스, 2 코드, 3 리드 */
    uint8_t cur;                         /* 고른 칸 0..31 */
    uint8_t lane;                        /* 드럼 레인(KNOB1) */
    uint8_t tnote[GV_NOTE_TRACKS];       /* 새로 켜는 칸의 음 */
    uint8_t rec;                         /* 녹음 대기 */
    uint8_t ex;                          /* 예제 목록의 고른 줄 */
    uint8_t chain_len;                   /* SEQ 로 켤 때 이어붙일 패턴 수 */
    uint8_t clr_arm;                     /* SEL 을 한 번 눌렀다(한 번 더 누르면 비운다) */
    uint32_t msg_until;                  /* 아래 줄 알림을 보이는 시각 */
    uint8_t msg;                         /* 0 없음, 1 저장, 2 불러옴, 3 비울지 묻는 중 */
    int8_t last_played;                  /* 마지막으로 그린 재생 위치 */
    uint8_t keyn[NKEYS];                 /* 건반마다 켠 음(0 없음) */
    uint8_t keyt[NKEYS];
} ge = {0, 1, 0, 0, {36, 48, 60}, 0, 0, 4, 0, 0, 0, -2, {0}, {0}};

#define GS_MAGIC 0x47563031u             /* "GV01" */
typedef struct {
    uint32_t magic;
    gpat_t p[GV_NPAT / 2];
} gstore_t;
typedef struct {
    uint32_t magic;
    uint8_t cur, chain_len, chain_on, clock_src, clock_out, rec_len, mute, solo;
    uint8_t chain[GV_CHAIN_MAX];
    uint8_t ui_chain_len, pad[3];
} gsettings_t;
static gstore_t gst;
_Static_assert(sizeof(gstore_t) <= 3840, "그루브 패턴 개체가 한 개체 한도를 넘는다");

static const uint8_t GOBJ[2] = {OBJ_GROOVE_A, OBJ_GROOVE_B};
static const uint16_t GT_NAME[4] = {S_N_GT_DRUM, S_N_GT_BASS, S_N_GT_CHORD, S_N_GT_LEAD};
static const uint16_t LANE_NAME[6] = {S_N_LN_KICK, S_N_LN_SNARE, S_N_LN_HATC, S_N_LN_HATO, S_N_LN_CLAP, S_N_LN_TOM};
static const uint8_t TRACK_BASE[4] = {0, 36, 48, 60};         /* 건반 16번의 음: 베이스 C2, 코드 C3, 리드 C4 */

static void groove_default_pattern(int i)
{
    if (i < GROOVE_EX_N)
        grv.pat[i] = GROOVE_EX[i];
    else
        groove_pat_clear(&grv.pat[i]);
}

/* 부팅: 저장된 패턴이 있으면 그것을, 없거나 깨졌으면 예제를 앞 칸부터 채운다 */
static void groove_load(void)
{
    int h, i;
    gsettings_t gs;
    for (h = 0; h < 2; h++) {
        int ok = plat_store_load(GOBJ[h], &gst, sizeof gst) == (int)sizeof gst && gst.magic == GS_MAGIC;
        for (i = 0; i < GV_NPAT / 2; i++) {
            int idx = h * (GV_NPAT / 2) + i;
            if (ok && groove_pat_valid(&gst.p[i]))
                grv.pat[idx] = gst.p[i];
            else
                groove_default_pattern(idx);
        }
    }
    if (plat_store_load(OBJ_GROOVE_S, &gs, sizeof gs) == (int)sizeof gs && gs.magic == GS_MAGIC && gs.cur < GV_NPAT &&
        gs.chain_len >= 1 && gs.chain_len <= GV_CHAIN_MAX && gs.clock_src <= CLK_EXT && gs.rec_len >= 1 && gs.rec_len <= 8) {
        grv.cur = gs.cur; grv.chain_len = gs.chain_len; grv.chain_on = gs.chain_on & 1u;
        grv.clock_src = gs.clock_src; grv.clock_out = gs.clock_out & 1u; grv.rec_len = gs.rec_len;
        grv.mute = gs.mute & 15u; grv.solo = gs.solo & 15u;
        for (i = 0; i < GV_CHAIN_MAX; i++)
            grv.chain[i] = gs.chain[i] % GV_NPAT;
        ge.chain_len = gs.ui_chain_len >= 1 && gs.ui_chain_len <= GV_CHAIN_MAX ? gs.ui_chain_len : 4;
    }
}

static int groove_save(void)
{
    int h, i, r = 0;
    gsettings_t gs;
    app_panic();                         /* 플래시를 쓰는 동안 소리가 멈추므로 먼저 조용히 */
    for (h = 0; h < 2; h++) {
        gst.magic = GS_MAGIC;
        for (i = 0; i < GV_NPAT / 2; i++)
            gst.p[i] = grv.pat[h * (GV_NPAT / 2) + i];
        r |= plat_store_save(GOBJ[h], &gst, sizeof gst);
    }
    gs.magic = GS_MAGIC; gs.cur = grv.cur; gs.chain_len = grv.chain_len; gs.chain_on = grv.chain_on;
    gs.clock_src = grv.clock_src; gs.clock_out = grv.clock_out; gs.rec_len = grv.rec_len;
    gs.mute = grv.mute; gs.solo = grv.solo; gs.ui_chain_len = ge.chain_len;
    for (i = 0; i < GV_CHAIN_MAX; i++)
        gs.chain[i] = grv.chain[i];
    gs.pad[0] = gs.pad[1] = gs.pad[2] = 0;
    r |= plat_store_save(OBJ_GROOVE_S, &gs, sizeof gs);
    return r;
}

static uint32_t groove_hash(void)        /* 패턴 전체의 지문(시험: 저장 → 재시작 뒤 같은지) */
{
    const uint8_t *p = (const uint8_t *)grv.pat;
    uint32_t h = 2166136261u, i;
    for (i = 0; i < sizeof grv.pat; i++)
        h = (h ^ p[i]) * 16777619u;
    return h;
}

static void gt_abort(void);
static uint32_t groove_pat_hash1(int n)               /* 패턴 하나의 지문(시험: 어느 패턴이 그대로인지) */
{
    const uint8_t *p = (const uint8_t *)&grv.pat[n];
    uint32_t h = 2166136261u;
    int i;
    for (i = 0; i < (int)sizeof(gpat_t); i++)
        h = (h ^ p[i]) * 16777619u;
    return h;
}
static void groove_pat_hashes(uint32_t *out)
{
    int n;
    for (n = 0; n < GV_NPAT; n++)
        out[n] = groove_pat_hash1(n);
}

static gpat_t *gp(void) { return &grv.pat[grv.cur]; }
static int g_page16(void) { return (grv.running && grv.played >= 0 ? grv.played : ge.cur) / 16; }

static int step_on(int track, int step)
{
    const gpat_t *p = &grv.pat[grv.cur];
    if (step >= p->len)
        return 0;
    return track == 0 ? (p->drum[step] >> ge.lane) & 1 : p->n[track - 1][step].len != 0;
}

static void groove_set_track(int t)
{
    int k;
    for (k = 0; k < NKEYS; k++)          /* 누르고 있던 음은 그 트랙에서 끝낸다 */
        if (ge.keyn[k]) {
            audio_note_off_to(ge.keyt[k], ge.keyn[k]);
            ge.keyn[k] = 0;
        }
    ge.track = (uint8_t)t;
    gv_target = (uint8_t)(t == 0 ? 4 : t);
    ui.redraw = 1;
}

static void groove_enter(void)
{
    gv_mode = 1;
    ge.page = GP_MAIN;
    ge.cur = 0;
    ge.msg = 0;
    ge.last_played = -2;
    groove_set_track(ge.track);
    audio_all_off();
}

static void groove_leave(void)
{
    gt_abort();
    audio_groove_stop();
    audio_all_off();
    gv_mode = 0;
    gv_target = 0;
    ge.rec = 0;
}

static void groove_toast(int m)
{
    ge.msg = (uint8_t)m;
    ge.msg_until = plat_ms() + 2500u;
    ui.redraw = 1;
}

#include "groove_tut.c"

static void groove_tut_open(void)                   /* 그루브박스를 열고 따라 하기를 시작한다(메뉴·15단원 끝에서) */
{
    groove_enter();
    gt_start();
    goto_screen(SC_GROOVE, 0);
}

/* 건반 0~15: 박자 칸을 켜고 끈다 */
static void step_press(int k)
{
    gpat_t *p = gp();
    int st = g_page16() * 16 + k;
    if (st >= p->len)
        return;
    ge.cur = (uint8_t)st;
    if (ge.track == 0) {
        p->drum[st] ^= (uint8_t)(1u << ge.lane);
        if (!(p->drum[st] & GV_LANE_MASK))
            p->drum[st] = 0;             /* 악센트만 남지 않게 */
    } else {
        gstep_t *n = &p->n[ge.track - 1][st];
        if (n->len) {
            n->len = 0;
        } else {
            n->note = ge.tnote[ge.track - 1];
            n->vel = 96;
            n->len = grv.rec_len ? grv.rec_len : 1;
        }
    }
    ui.redraw = 1;
}

static void groove_keys(void)
{
    uint32_t k, keys;
    touch_poll();
    keys = touch_keys();
    for (k = 0; k < NKEYS; k++) {
        uint32_t bit = 1u << k;
        if ((keys & bit) && !(play.keys & bit)) {
            uint32_t v = touch_vel(k);
            if (v < 1u)
                v = 1u;
            if (ge.page != GP_MAIN)
                continue;
            if (k < 16) {
                step_press((int)k);
            } else if (ge.track == 0) {            /* 드럼: 16번부터 6개 건반 = 레인 */
                int lane = (int)k - 16;
                if (lane < 6) {
                    audio_note_on_to(4, (uint8_t)lane, (uint8_t)v);
                    ge.keyn[k] = 0;
                    if (ge.rec) {
                        if (grv.running) {
                            groove_rec_drum(&grv, lane, (int)v);
                        } else {
                            gp()->drum[ge.cur % gp()->len] |= (uint8_t)(1u << lane);
                            ge.cur = (uint8_t)((ge.cur + 1) % gp()->len);
                        }
                    }
                    play.last = (int16_t)(TRACK_BASE[0] + lane);
                }
            } else {
                int note = clamp((int)TRACK_BASE[ge.track] + ((int)k - 16) + 12 * play.oct, 0, 127);
                audio_note_on_to((uint8_t)ge.track, (uint8_t)note, (uint8_t)v);
                ge.keyn[k] = (uint8_t)note;
                ge.keyt[k] = (uint8_t)ge.track;
                play.last = (int16_t)note;
                if (ge.rec) {
                    if (grv.running) {
                        groove_rec_note(&grv, ge.track, note, (int)v);
                    } else {                       /* 멈춰 있으면 칸 입력: 고른 칸에 쓰고 한 칸 앞으로 */
                        gstep_t *n = &gp()->n[ge.track - 1][ge.cur % gp()->len];
                        n->note = (uint8_t)note; n->vel = (uint8_t)v; n->len = grv.rec_len ? grv.rec_len : 1;
                        ge.cur = (uint8_t)((ge.cur + 1) % gp()->len);
                    }
                }
            }
        } else if (!(keys & bit) && (play.keys & bit)) {
            if (ge.keyn[k]) {
                audio_note_off_to(ge.keyt[k], ge.keyn[k]);
                ge.keyn[k] = 0;
            }
        }
    }
    if (keys != play.keys)
        ui.redraw = 1;
    play.keys = keys;
}

static void groove_input(uint32_t pressed, int32_t sel_turn, const int32_t *enc)
{
    gpat_t *p = gp();
    int d;
    if (gt.on) {                          /* 따라 하기 중: 안내가 쓰는 입력만 받는다(D56) */
        gt_input(pressed, sel_turn, enc);
        return;
    }
    if (ge.page == GP_EX) {
        if (sel_turn) {
            ge.ex = (uint8_t)clamp((int)ge.ex + sel_turn, 0, GROOVE_EX_N - 1);
            ui.redraw = 1;
        }
        if (pressed & (1u << B_SEL)) {
            *p = GROOVE_EX[ge.ex];
            ge.page = GP_MAIN;
            groove_toast(2);
        }
        return;
    }
    if (pressed & (1u << B_GLO)) {
        ge.page = ge.page == GP_MAIN ? GP_SET_A : ge.page == GP_SET_A ? GP_SET_B : GP_MAIN;
        ui.redraw = 1;
        return;
    }
    if (ge.page == GP_SET_A) {
        static const uint8_t LENS[3] = {8, 16, 32};
        int li = p->len == 8 ? 0 : p->len == 16 ? 1 : 2;
        li = clamp(li + (int)enc[EN_K1], 0, 2);
        p->len = LENS[li];
        p->swing = (uint8_t)clamp(p->swing + (int)enc[EN_K2], 50, 75);
        p->chord_type = (uint8_t)clamp(p->chord_type + (int)enc[EN_K3], 0, CH_N - 1);
        {
            int c = grv.clock_src == CLK_EXT ? 2 : grv.clock_out ? 1 : 0;
            c = clamp(c + (int)enc[EN_K4], 0, 2);
            grv.clock_src = c == 2 ? CLK_EXT : CLK_INT;
            grv.clock_out = c == 1;
            if (c == 2 && grv.running && !grv.ext_run)
                audio_groove_stop();     /* 바깥 시계로 바꾸면 시작 신호를 기다린다 */
        }
        if (enc[EN_K1] | enc[EN_K2] | enc[EN_K3] | enc[EN_K4])
            ui.redraw = 1;
        if (ge.cur >= p->len)
            ge.cur = 0;
        return;
    }
    if (ge.page == GP_SET_B) {
        ge.chain_len = (uint8_t)clamp(ge.chain_len + (int)enc[EN_K1], 1, GV_CHAIN_MAX);
        grv.rec_len = (uint8_t)clamp(grv.rec_len + (int)enc[EN_K2], 1, 8);
        if (enc[EN_K1] | enc[EN_K2])
            ui.redraw = 1;
        return;
    }
    /* ---- 본 화면 ---- */
    if (pressed & (1u << B_EDIT)) {
        ge.page = GP_EX;
        ui.redraw = 1;
        return;
    }
    if (sel_turn) {
        groove_set_track(clamp((int)ge.track + sel_turn, 0, 3));
        ge.clr_arm = 0;
    }
    if (pressed & (1u << B_PLAY)) {
        if (grv.running)
            audio_groove_stop();
        else
            audio_groove_start();
        ui.redraw = 1;
    }
    if (pressed & (1u << B_REC)) {
        ge.rec ^= 1u;
        ui.redraw = 1;
    }
    if (pressed & (1u << B_ENV)) {
        grv.mute ^= (uint8_t)(1u << ge.track);
        if (grv.mute >> ge.track & 1u)
            audio_groove_release(ge.track);
        ui.redraw = 1;
    }
    if (pressed & (1u << B_LFO)) {
        grv.solo ^= (uint8_t)(1u << ge.track);
        {
            int t;
            for (t = 1; t <= GV_NOTE_TRACKS; t++)
                if (!groove_audible(&grv, t))
                    audio_groove_release(t);
        }
        ui.redraw = 1;
    }
    if (pressed & (1u << B_SEQ)) {       /* 이어붙이기: 지금 패턴부터 N개를 차례로 */
        grv.chain_on ^= 1u;
        if (grv.chain_on) {
            int i;
            grv.chain_len = ge.chain_len;
            for (i = 0; i < grv.chain_len; i++)
                grv.chain[i] = (uint8_t)((grv.cur + i) % GV_NPAT);
            grv.chain_pos = 0;
        }
        ui.redraw = 1;
    }
    if (pressed & (1u << B_SAVE)) {
        groove_save();
        groove_toast(1);
    }
    if (pressed & (1u << B_SEL)) {       /* 이 줄 비우기: 한 번 더 눌러야 비운다 */
        if (ge.clr_arm) {
            int s;
            for (s = 0; s < GV_MAXSTEP; s++) {
                if (ge.track == 0)
                    p->drum[s] = 0;
                else
                    p->n[ge.track - 1][s].len = 0;
            }
            ge.clr_arm = 0;
            ge.msg = 0;
            audio_groove_release(ge.track);
        } else {
            ge.clr_arm = 1;
            groove_toast(3);
        }
        ui.redraw = 1;
    }
    if ((d = (int)enc[EN_ALGO]) != 0) {   /* ALGORITHM 노브: 패턴 고르기 */
        groove_set_pattern(&grv, clamp((int)(grv.pending >= 0 ? grv.pending : grv.cur) + d, 0, GV_NPAT - 1), 0, 0);
        ui.redraw = 1;
    }
    if ((d = (int)enc[EN_PRESET]) != 0) { /* PRESETS 노브: 트랙의 음색(드럼은 세트) */
        if (ge.track == 0)
            p->kit = (uint8_t)clamp(p->kit + d, 0, DRUM_KITS - 1);
        else
            p->patch[ge.track - 1] = (uint8_t)wrap_i(p->patch[ge.track - 1] + d, PRESET_N);
        ui.redraw = 1;
    }
    if ((d = (int)enc[EN_K4]) != 0) {
        p->tempo = (uint8_t)clamp(p->tempo + d, 40, 240);
        ui.redraw = 1;
    }
    {                                     /* KNOB1~3: 고른 칸의 음·세기·길이(드럼: 레인·악센트) */
        int on = ge.cur < p->len;
        if (ge.track == 0) {
            if (enc[EN_K1])
                ge.lane = (uint8_t)clamp(ge.lane + (int)enc[EN_K1], 0, 5);
            if (enc[EN_K2] && on && (p->drum[ge.cur] & GV_LANE_MASK)) {
                p->drum[ge.cur] ^= GV_ACCENT;
            }
        } else {
            gstep_t *n = &p->n[ge.track - 1][ge.cur % p->len];
            if (enc[EN_K1]) {
                ge.tnote[ge.track - 1] = (uint8_t)clamp(ge.tnote[ge.track - 1] + (int)enc[EN_K1], 0, 127);
                if (n->len)
                    n->note = ge.tnote[ge.track - 1];
            }
            if (enc[EN_K2] && n->len)
                n->vel = (uint8_t)clamp(n->vel + 4 * (int)enc[EN_K2], 1, 127);
            if (enc[EN_K3] && n->len)
                n->len = (uint8_t)clamp(n->len + (int)enc[EN_K3], 1, 32);
        }
        if (enc[EN_K1] | enc[EN_K2] | enc[EN_K3])
            ui.redraw = 1;
    }
}

/* 건반 불빛: 켜진 칸 + 재생 위치(그 자리 불빛을 뒤집는다) */
static uint32_t groove_leds(void)
{
    uint32_t m = 0;
    int k, pg = g_page16(), d = gt.on ? gt_diff() : 0;
    if (ge.page != GP_MAIN)
        return play.keys;
    if (d)                                /* 따라 하기: 눌러야 할 건반만 켠다 */
        return (uint32_t)d | (play.keys & ~0xFFFFu);
    for (k = 0; k < 16; k++) {
        int on = step_on(ge.track, pg * 16 + k);
        if (grv.running && grv.played >= 0 && grv.played == pg * 16 + k)
            on = !on;
        m |= (uint32_t)on << k;
    }
    return m | (play.keys & ~0xFFFFu);
}

/* ------------------------------------------------------------------ 그리기 --- */
static const uint16_t GCOL[4] = {RGB(255, 176, 64), RGB(96, 170, 255), RGB(96, 222, 144), RGB(255, 130, 200)};

static void box(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c)
{
    cv_rect(x, y, w, 1, c);
    cv_rect(x, y + h - 1, w, 1, c);
    cv_rect(x, y, 1, h, c);
    cv_rect(x + w - 1, y, 1, h, c);
}

static void put_str(char *b, int *k, const char *s)
{
    while (*s && *k < 38)
        b[(*k)++] = *s++;
    b[*k] = 0;
}

/* 세로 자리: 글 한 줄은 y+5 ~ y+18 에 그려진다(아래로 내려오는 g·y 포함). 칸 표의 테두리(47~)와 아래 안내 줄 위의 선(212~)에 닿지 않아야 한다 */
#define GR_TEXT_H 19
#define GR_PAT_Y 27                      /* 패턴 줄 */
#define GR_GRID_Y 48                     /* 칸 표 첫 줄 */
#define GT_ROW_Y 191                     /* 따라 하기의 값 줄(맞춘 칸·저장할 칸) */
_Static_assert(GR_PAT_Y + GR_TEXT_H <= GR_GRID_Y - 1, "패턴 이름이 칸 표에 가린다");
_Static_assert(GT_ROW_Y + GR_TEXT_H <= 212, "값 줄이 안내 줄 위의 선에 닿는다");

/* 위쪽 박자 표(헤더·패턴 줄·4트랙×16칸). tut = 따라 하기: 제목·단계 막대·눌러야 할 칸 표시 */
static void groove_grid_draw(int f, int tut)
{
    char t[40], v[16];
    int k = 0, tr, s, pg = g_page16(), diff = tut ? gt_diff() : 0;
    const gpat_t *p = gp();
    ui_header(f, str(tut ? S_T_GTUT : S_T_GROOVE));
    if (tut)
        cv_rect(8, 26, (SCR_W - 16) * (gt.step + 1) / GT_N, 2, COL_ACC);
    int_text(p->tempo, v);
    put_str(t, &k, "BPM ");
    put_str(t, &k, v);
    ui_text_right(HDR_RX, 4, f, t, grv.running ? COL_OK : COL_DIM);
    /* 패턴 줄 */
    k = 0;
    t[0] = 'P';
    k = 1;
    int_text(grv.cur + 1, t + k);
    while (t[k])
        k++;
    if (grv.pending >= 0) {
        t[k++] = '>';
        int_text(grv.pending + 1, t + k);
        while (t[k])
            k++;
    }
    t[k++] = ' ';
    t[k] = 0;
    put_str(t, &k, str(p->origin < GROOVE_EX_N ? GROOVE_EX_NAME[p->origin] : S_N_GR_CUSTOM));
    ui_text(8, GR_PAT_Y, f, t, COL_TXT);
    {
        int32_t x = 232;
        if (ge.rec && !tut) {
            x -= 36;
            ui_text(x, GR_PAT_Y, f, "REC", COL_BAD);
        }
        if (grv.chain_on && !tut) {
            char c[12];
            int q = 0;
            put_str(c, &q, "CHAIN ");
            int_text(grv.chain_len, c + q);
            x -= 80;
            ui_text(x, GR_PAT_Y, f, c, COL_OK);
        }
    }
    /* 칸 표 */
    for (tr = 0; tr < 4; tr++) {
        int32_t y = GR_GRID_Y + tr * 22;
        uint16_t col = GCOL[tr];
        int muted = !groove_audible(&grv, tr), solo = grv.solo >> tr & 1;
        static const char *const TL[4] = {"DR", "BS", "CH", "LD"};
        if (tr == ge.track)
            cv_rect(2, y - 2, 4, 18, col);
        ui_text(8, y - 1, f, TL[tr], muted ? COL_LINE : COL_TXT);
        if (solo)
            cv_rect(8, y + 16, 22, 2, col);
        for (s = 0; s < 16; s++) {
            int st = pg * 16 + s, on, head = grv.running && grv.played == st;
            int32_t x = 34 + s * 12;
            if (st >= p->len) {
                cv_rect(x, y, 10, 14, COL_BG);
                box(x, y, 10, 14, COL_PANEL);
                continue;
            }
            if (tr == 0)
                on = (p->drum[st] & GV_LANE_MASK) != 0;
            else
                on = p->n[tr - 1][st].len != 0;
            cv_rect(x, y, 10, 14, on ? (muted ? COL_DIM : col) : COL_PANEL);
            if (on && tr == 0 && (p->drum[st] & GV_ACCENT))
                cv_rect(x + 3, y + 3, 4, 8, COL_BG);
            if (tut && tr == (GT_STEPS[gt.step].arg >> 4) && (diff >> s & 1))      /* 눌러야 할 칸: 켜야 하면 주황, 꺼야 하면 빨강 */
                box(x - 1, y - 1, 12, 16, on ? COL_BAD : COL_ACC);
            else if (head)
                box(x - 1, y - 1, 12, 16, COL_TXT);
            else if (tr == ge.track && st == ge.cur)
                box(x - 1, y - 1, 12, 16, col);
        }
    }
}

static void draw_groove_main(int f)
{
    char nb[24];
    int k = 0;
    const gpat_t *p = gp();
    groove_grid_draw(f, 0);
    /* 고른 트랙의 값 */
    {
        int tr_ = ge.track;
        uint16_t col = GCOL[tr_];
        const gstep_t *n = tr_ ? &p->n[tr_ - 1][ge.cur % p->len] : 0;
        int inst_y = 134;
        char q[40];
        k = 0;
        put_str(q, &k, str(GT_NAME[tr_]));
        q[k++] = ' ';
        q[k] = 0;
        if (grv.mute >> tr_ & 1u)
            put_str(q, &k, "M");
        if (grv.solo >> tr_ & 1u)
            put_str(q, &k, "S");
        ui_text(8, inst_y, f, q, col);
        if (tr_ == 0) {
            static const uint16_t KN[3] = {S_N_KIT_0, S_N_KIT_1, S_N_KIT_2};
            ui_text_right(232, inst_y, f, str(KN[p->kit % 3]), COL_TXT);
        } else {
            ui_text_right(232, inst_y, f, preset_name(p->patch[tr_ - 1], nb), COL_TXT);
        }
        if (tr_ == 0) {
            int on = p->drum[ge.cur % p->len] >> ge.lane & 1;
            row_text(154, f, "KNOB1", str(S_N_GR_LANE), str(LANE_NAME[ge.lane]), on ? col : COL_TXT);
            row_text(172, f, "KNOB2", str(S_N_GR_ACC), (p->drum[ge.cur % p->len] & GV_ACCENT) ? str(S_N_ON) : str(S_N_OFF), COL_TXT);
        } else {
            char nn[8], vv[8], ll[8];
            note_name(n->len ? n->note : ge.tnote[tr_ - 1], nn);
            row_text(154, f, "KNOB1", str(S_N_GR_NOTE), nn, n->len ? col : COL_DIM);
            int_text(n->len ? n->vel : 0, vv);
            row_text(172, f, "KNOB2", str(S_N_GR_VEL), n->len ? vv : "-", COL_TXT);
            int_text(n->len, ll);
            row_text(190, f, "KNOB3", str(S_N_GR_LEN), n->len ? ll : "-", COL_TXT);
        }
    }
    if (ge.msg && (int32_t)(plat_ms() - ge.msg_until) < 0) {
        const char *m = ge.msg == 1 ? str(S_N_MSG_SAVED) : ge.msg == 2 ? str(S_N_MSG_LOADED) : str(S_H_GCLEAR);
        cv_rect(8, 212, SCR_W - 16, 28, COL_BG);
        ui_text(8, 218, f, m, COL_OK);
        return;
    }
    ui_footer(f, str(S_H_GROOVE));
}

static void draw_groove_tut(int f)
{
    const gtstep_t *g = &GT_STEPS[gt.step];
    int solved = gt_solved(), act = g->kind != GTK_INFO;
    uint16_t id = g->kind == GTK_SAVE && !gt.nempty ? S_P_GT_NOSLOT : g->text;
    groove_grid_draw(f, 1);
    ui_para_p(8, 132, f, str(id), 224, 3, act && solved ? COL_OK : COL_TXT, LPITCH);
    if (g->kind == GTK_KEYS) {                       /* 맞춘 칸 수 */
        char c[12];
        int n = 0, have = 0, k;
        for (k = 0; k < 16; k++) {
            n += g->need >> k & 1;
            have += (g->need >> k & 1) && (gt_cells(g->arg >> 4, g->arg & 15) >> k & 1);
        }
        int_text(have, c);
        k = 0;
        while (c[k])
            k++;
        c[k++] = '/';
        int_text(n, c + k);
        row_text(GT_ROW_Y, f, "", str(S_N_GT_CELLS), c, solved ? COL_OK : COL_TXT);
    } else if (g->kind == GTK_SAVE && gt.nempty) {   /* 저장할 빈 칸 */
        char c[8];
        c[0] = 'P';
        int_text(gt.dest + 1, c + 1);
        row_text(GT_ROW_Y, f, "ALGORITHM", str(S_N_GT_SLOT), c, gt.saved ? COL_OK : COL_ACC);
    }
    if (ge.msg == 4 && (int32_t)(plat_ms() - ge.msg_until) < 0) {
        cv_rect(8, 212, SCR_W - 16, 28, COL_BG);
        ui_text(8, 218, f, str(S_H_GT_ARM), COL_ACC);
        return;
    }
    if (ge.msg == 1 && (int32_t)(plat_ms() - ge.msg_until) < 0) {
        cv_rect(8, 212, SCR_W - 16, 28, COL_BG);
        ui_text(8, 218, f, str(S_N_MSG_SAVED), COL_OK);
        return;
    }
    ui_footer(f, str(act && !solved ? S_H_GT_SKIP : S_H_GT_NEXT));
}

static void draw_groove_set(int f)
{
    const gpat_t *p = gp();
    char v[24];
    int b = ge.page == GP_SET_B;
    ui_header(f, str(b ? S_T_GSET_B : S_T_GSET_A));
    if (!b) {
        static const uint16_t CHN[4] = {S_N_CH_NONE, S_N_CH_MAJOR, S_N_CH_MINOR, S_N_CH_7TH};
        static const uint16_t CKN[3] = {S_N_CK_INT, S_N_CK_OUT, S_N_CK_EXT};
        char sw[8];
        int_text(p->len, v);
        row_text(48, f, "KNOB1", str(S_N_GS_STEPS), v, COL_TXT);
        int_text(p->swing, sw);
        {
            int k = 0;
            while (sw[k])
                k++;
            sw[k++] = '%';
            sw[k] = 0;
        }
        row_text(78, f, "KNOB2", str(S_N_GS_SWING), sw, COL_TXT);
        row_text(108, f, "KNOB3", str(S_N_GS_CHORD), str(CHN[p->chord_type % 4]), COL_TXT);
        row_text(138, f, "KNOB4", str(S_N_GS_CLOCK), str(CKN[grv.clock_src == CLK_EXT ? 2 : grv.clock_out ? 1 : 0]), COL_TXT);
    } else {
        int_text(ge.chain_len, v);
        row_text(48, f, "KNOB1", str(S_N_GS_CHAIN), v, COL_TXT);
        int_text(grv.rec_len, v);
        row_text(78, f, "KNOB2", str(S_N_GS_RLEN), v, COL_TXT);
    }
    ui_footer(f, str(S_H_GSET));
}

static void draw_groove_ex(int f)
{
    int i, first = clamp((int)ge.ex - 3, 0, GROOVE_EX_N > 7 ? GROOVE_EX_N - 7 : 0);
    ui_header(f, str(S_T_GEX));
    for (i = 0; i < 7 && first + i < GROOVE_EX_N; i++) {
        char b[8];
        int idx = first + i, on = idx == ge.ex;
        ui_list_row(34 + i * 25, f, str(GROOVE_EX_NAME[idx]), on);
        int_text(GROOVE_EX[idx].tempo, b);
        ui_text_right(224, 37 + i * 25, f, b, on ? COL_BG : COL_DIM);
    }
    ui_footer(f, str(S_H_GEX));
}

static void draw_groove(void)
{
    int f = cur_font();
    if (gt.on)
        draw_groove_tut(f);
    else if (ge.page == GP_MAIN)
        draw_groove_main(f);
    else if (ge.page == GP_EX)
        draw_groove_ex(f);
    else
        draw_groove_set(f);
}

/* 매 프레임: 재생 위치가 움직였거나 알림이 끝났으면 다시 그린다 */
static void groove_frame(void)
{
    if (ui.screen != SC_GROOVE)
        return;
    if (gt.on)
        gt_frame();
    if (grv.played != ge.last_played) {
        ge.last_played = grv.played;
        ui.redraw = 1;
    }
    if (ge.msg && (int32_t)(plat_ms() - ge.msg_until) >= 0) {
        ge.msg = 0;
        ge.clr_arm = 0;
        ui.redraw = 1;
    }
}
