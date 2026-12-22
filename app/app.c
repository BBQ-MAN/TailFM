/* SPDX-License-Identifier: MPL-2.0 */
/* 꼬리FM(TailFM) 앱. 플랫폼(device/unity.c 또는 host/plat_host.c) 뒤에 포함되는 유니티 빌드의 한 조각이다. */
#include "fastmath.h"
#include "tt_text.c"
#include "perf.c"
#include "power.c"
#include "tt_strings.h"
#include "ui_draw.c"
#include "scope.c"
#include "audio.c"
#include "lesson.c"

/* ================================================================ 설정과 진도 === */
#include "settings.c"

/* 플랫폼이 부팅 때 묻는다(app.h APP_BLE_AT_BOOT): 설정을 읽은 뒤에 불린다 */
int tailfm_ble_on(void) { return !(set.bt & 1u); }

/* ================================================================== 화면 상태 === */
enum { SC_LANG, SC_MENU, SC_LEARN, SC_FREE, SC_SETTINGS, SC_RESET, SC_ABOUT, SC_STEP, SC_UDONE, SC_CHAL, SC_BT, SC_BTDEV, SC_BTINFO, SC_GROOVE, SC_N };
static struct {
    uint8_t screen;
    uint8_t cur;                         /* 목록에서 고른 줄 */
    uint8_t lang_from_settings;          /* 언어 화면을 설정에서 열었다 */
    uint8_t redraw;
    uint8_t toast;                       /* 쓰지 않는 버튼을 눌렀다: 그 버튼 번호 + 1, 0 없음 */
    uint32_t toast_until;
    uint32_t btn;                        /* 지난 입력 때 눌려 있던 버튼 */
} ui;

static fm_patch_t cur_patch;             /* 지금 소리 */
static struct {
    int8_t oct;                          /* -2..+2 */
    uint32_t keys;                       /* 눌린 건반(비트) */
    int16_t held[NKEYS];                 /* 건반마다 눌렀을 때의 음(옥타브를 바꿔도 같은 음을 놓는다) */
    uint8_t vel;                         /* 마지막 세기 */
    int16_t last;                        /* 마지막 음, -1 없음 */
} play;

static int cur_lang(void) { return set.lang < TT_NLANG ? set.lang : (ui.screen == SC_LANG ? ui.cur : 0); }
static int cur_font(void) { return TT_LANG_FONT[cur_lang()]; }
static const char *str(int id) { return TT_STR[cur_lang()][id]; }

static void goto_screen(int sc, int cur)
{
    ui.screen = (uint8_t)sc;
    ui.toast = 0;
    ui.cur = (uint8_t)cur;
    ui.redraw = 1;
}

/* 화면 읽기 프로그램(있을 때만): 고른 줄을 읽어 준다. 채널은 7비트 글자만 받으므로, 한글·가나 문장은 영어 문장으로 대신한다 */
static int is_ascii(const char *s)
{
    for (; *s; s++)
        if ((uint8_t)*s >= 0x80u)
            return 0;
    return 1;
}
static void speak_text(const char *a)
{
    if (ann_on() && is_ascii(a))
        ann_say(a, 0, ANN_NOW);
}
static void speak_id(int id)             /* 현재 언어 문장, 7비트가 아니면 영어 문장 */
{
    int l;
    if (!ann_on())
        return;
    if (is_ascii(str(id))) {
        speak_text(str(id));
        return;
    }
    for (l = 0; l < TT_NLANG; l++)
        if (TT_LANG_CODE[l][0] == 'e' && TT_LANG_CODE[l][1] == 'n')
            speak_text(TT_STR[l][id]);
}

void app_say(const char *a, const char *b)
{
    if (ann_on())
        ann_say(a, b, ANN_NOW);
}

#include "preset.c"

static void groove_load(void);            /* groove_ui.c */

static void pf_load(void);
void app_init(void)
{
    uint32_t i;
    audio_engines_init();
    fm_patch_init(&cur_patch);
    audio_set_patch(&cur_patch);
    for (i = 0; i < NKEYS; i++)
        play.held[i] = -1;
    play.last = -1;
    settings_load();
    user_load();
    groove_load();
    pf_load();
}

static void learn_key(int note);          /* lesson_ui.c */

/* 연주 보조(자유 연주 화면에서만 적용: 수업·소리 맞히기는 건반 그대로): 옮기기·세기 곡선·음계 고정·한 손가락 화음·홀드·아르페지오 */
static struct {
    int8_t transpose;                    /* -12..12 반음 */
    uint8_t vcurve, scale, root;         /* 세기 곡선, 음계(0 없음), 기준음 0..11 */
    uint8_t chord;                       /* 한 손가락 화음 PCH_* */
    uint8_t hold;                        /* 홀드(서스테인): 건반을 떼도 음이 이어진다 */
    uint8_t arp_on, amode, arate, aoct;  /* 아르페지오: 켬, 방식, 속도 0..7, 범위 1..4 */
} pf = {0, 0, 0, 0, 0, 0, 0, 0, 3, 1};

/* ---- 연주 설정 저장(D55): 따로 둔 개체 OBJ_PLAY. 바뀐 뒤 PF_SAVE_MS 동안 가만히 있고, 건반·홀드·그루브 재생이 없을 때 한꺼번에 한 번만 쓴다 ---- */
#define PF_SAVE_MS 3000u
static perf_cfg_t pf_saved;              /* 플래시에 있는 값(같으면 쓰지 않는다) */
static perf_cfg_t pf_seen;               /* 지난 프레임의 값(바뀐 때를 잡는다) */
static uint32_t pf_chg_ms;

static void pf_to_cfg(perf_cfg_t *c)
{
    c->magic = PERF_CFG_MAGIC; c->transpose = pf.transpose; c->vcurve = pf.vcurve; c->scale = pf.scale; c->root = pf.root;
    c->chord = pf.chord; c->amode = pf.amode; c->arate = pf.arate; c->aoct = pf.aoct;
}
static void pf_from_cfg(const perf_cfg_t *c)
{
    pf.transpose = c->transpose; pf.vcurve = c->vcurve; pf.scale = c->scale; pf.root = c->root;
    pf.chord = c->chord; pf.amode = c->amode; pf.arate = c->arate; pf.aoct = c->aoct;
}
static void pf_load(void)
{
    perf_cfg_t c;
    if (plat_store_load(OBJ_PLAY, &c, sizeof c) != (int)sizeof c || !perf_cfg_valid(&c, ARP_NMODE))
        perf_cfg_default(&c);                    /* 없거나 깨졌으면 처음 값 */
    pf_from_cfg(&c);
    pf_saved = pf_seen = c;
}
static void pf_reset(void)                       /* 연주 설정을 처음 값으로(홀드·아르페지오 켜짐은 그대로) */
{
    perf_cfg_t c;
    perf_cfg_default(&c);
    pf_from_cfg(&c);
}
#define SUS_N 24
static uint8_t sus_note[SUS_N];          /* 홀드로 이어지는 음(건반은 이미 뗐다) */
static uint8_t sus_n;
static uint8_t keyn[NKEYS];              /* 건반마다 눌러 낸 음 수(한 손가락 화음이면 3~4) */
static uint8_t keynote[NKEYS][PERF_MAX_CHORD];

static void sus_drop(int i)
{
    audio_note_off(sus_note[i]);
    plat_midi_send(0x08u | 0x80u << 8 | (uint32_t)sus_note[i] << 16, TO_USB | TO_BLE);
    sus_note[i] = sus_note[--sus_n];
}
static void sus_release_all(void)
{
    while (sus_n)
        sus_drop(0);
}
static void sus_forget(uint8_t note)     /* 같은 음을 다시 치면 이어지던 것은 먼저 끊고 새로 친다 */
{
    uint8_t i;
    for (i = 0; i < sus_n; i++)
        if (sus_note[i] == note) {
            sus_drop(i);
            return;
        }
}

/* 건반: 눌림·뗌을 소리와 USB-MIDI·블루투스 MIDI 로 보낸다. enable 0 이면 누르고 있던 것을 모두 놓는다 */
static void play_keys(int enable)
{
    uint32_t k, keys;
    int fp = ui.screen == SC_FREE;       /* 연주 보조는 자유 연주에서만 */
    touch_poll();
    keys = enable ? touch_keys() : 0u;
    if (!fp && sus_n)
        sus_release_all();
    for (k = 0; k < NKEYS; k++) {
        uint32_t bit = 1u << k;
        if ((keys & bit) && !(play.keys & bit)) {
            uint32_t v = touch_vel(k);
            int32_t note = 53 + (int32_t)k + 12 * play.oct;
            int notes[PERF_MAX_CHORD], n, i;
            if (v < 1u)
                v = 1u;
            if (fp) {
                note = clamp(note + pf.transpose, 0, 127);
                note = perf_snap(pf.scale, pf.root, (int)note);
                v = (uint32_t)perf_vel(pf.vcurve, (int)v);
                n = perf_chord(pf.chord, (int)note, notes);
            } else {
                notes[0] = (int)note;
                n = 1;
            }
            keyn[k] = (uint8_t)n;
            for (i = 0; i < n; i++) {
                keynote[k][i] = (uint8_t)notes[i];
                sus_forget((uint8_t)notes[i]);
                audio_note_on((uint8_t)notes[i], (uint8_t)v);
                plat_midi_send(0x09u | 0x90u << 8 | (uint32_t)notes[i] << 16 | v << 24, TO_USB | TO_BLE);
            }
            play.held[k] = (int16_t)note;
            play.vel = (uint8_t)v;
            play.last = (int16_t)note;
            if (ui.screen == SC_STEP)
                learn_key(note);
        } else if (!(keys & bit) && (play.keys & bit) && play.held[k] >= 0) {
            int i;
            for (i = 0; i < keyn[k]; i++) {
                if (pf.hold && fp && sus_n < SUS_N) {
                    sus_note[sus_n++] = keynote[k][i];       /* 홀드: 놓지 않고 이어 둔다 */
                } else {
                    audio_note_off(keynote[k][i]);
                    plat_midi_send(0x08u | 0x80u << 8 | (uint32_t)keynote[k][i] << 16, TO_USB | TO_BLE);
                }
            }
            play.held[k] = -1;
        }
    }
    if (keys != play.keys)
        ui.redraw = 1;
    play.keys = keys;
}

#include "status_ui.c"
#include "lesson_ui.c"
#include "free_ui.c"
#include "groove_ui.c"
#include "bt_ui.c"

/* ==================================================================== 입력 === */
#define MENU_N 6
static const uint16_t MENU_ID[MENU_N] = {S_M_LEARN, S_M_FREE, S_M_GROOVE, S_M_GTUT, S_M_CHAL, S_M_SETTINGS};   /* (S_ 번호는 키 이름순이라 직접 적는다) */

/* 지금 화면에서 쓰는 버튼(비트 = B_*). 버튼 LED·'쓰지 않는 버튼' 안내·시험이 모두 이 하나를 따른다.
 * 아래 안내 줄(ui.toml 의 h_*)에 이름이 나온 버튼은 모두 여기에 들어 있어야 한다(tests 가 대조) */
static uint32_t active_buttons(void)
{
    uint32_t m = 1u << B_SEL;
    switch (ui.screen) {
    case SC_LANG:
        if (set.lang < TT_NLANG)
            m |= 1u << B_HOME;
        break;
    case SC_MENU: break;
    case SC_STEP: m |= learn_buttons(); break;
    case SC_FREE:
        m |= 1u << B_HOME | 1u << B_OCTDN | 1u << B_OCTUP | 1u << B_FX | 1u << B_GLO | 1u << B_SAVE | 1u << B_ARP | 1u << B_PLAY;
        if (fr.page == PG_PLAY_A || fr.page == PG_PLAY_B)
            m |= 1u << B_EDIT;           /* EDIT: 연주 설정 처음 값(D55) */
        break;
    case SC_GROOVE:
        m |= 1u << B_HOME;
        if (gt.on)
            m |= gt_buttons();
        else if (ge.page == GP_MAIN)
            m |= 1u << B_PLAY | 1u << B_REC | 1u << B_ENV | 1u << B_LFO | 1u << B_GLO | 1u << B_EDIT | 1u << B_SAVE | 1u << B_SEQ | 1u << B_OCTDN | 1u << B_OCTUP;
        else if (ge.page != GP_EX)
            m |= 1u << B_GLO;
        break;
    case SC_CHAL: m |= 1u << B_HOME | 1u << B_PLAY; break;
    default: m |= 1u << B_HOME; break;
    }
    return m;
}

static const char *const BTN_NAME[NB] = {"FX", "SEL", "ENV", "LFO", "EDIT", "GLO", "HOME", "SAVE", "ARP", "SEQ", "PLAY", "REC", "OCT-", "OCT+"};

static void draw_toast(void)
{
    int f = cur_font(), b = ui.toast - 1, i, n = 0;
    char l1[64], l2[96];
    const char *w;
    uint32_t m = active_buttons();
    for (w = BTN_NAME[b]; *w;)
        l1[n++] = *w++;
    l1[n++] = ' ';
    for (w = str(S_M_BTN_OFF); *w && n < 60;)
        l1[n++] = *w++;
    l1[n] = 0;
    n = 0;
    for (w = str(S_M_BTN_USE); *w;)
        l2[n++] = *w++;
    for (i = 0; i < NB; i++)
        if (m >> i & 1u) {
            l2[n++] = ' ';
            for (w = BTN_NAME[i]; *w;)
                l2[n++] = *w++;
        }
    l2[n] = 0;
    cv_rect(6, 186, 228, 52, COL_ACC);
    cv_rect(8, 188, 224, 48, COL_PANEL);
    ui_text(14, 192, f, l1, COL_TXT);
    ui_text(14, 214, f, l2, COL_ACC);
}

/* 시험용: 앱이 받은 노브 칸 수(부호 있는 합)와 버튼 눌림 횟수. 개발용 읽기와 시험용 SysEx 가 읽는다 */
static int32_t dbg_enc[NE];
static uint16_t dbg_btn[NB];
static uint32_t dbg_led_keys;            /* 마지막으로 건반 불빛에 보낸 값 */

static void input(void)
{
    uint32_t btn = plat_buttons(), pressed = btn & ~ui.btn;
    int32_t e = plat_enc(EN_SELECT), k;
    int n = 0, was_free = ui.screen == SC_FREE, was_groove = ui.screen == SC_GROOVE;      /* 메뉴에서 SEL 로 들어온 같은 입력을 자유 연주가 또 받지 않게 */
    int32_t enc[NE];
    ui.btn = btn;
    for (k = 0; k < NB; k++)
        dbg_btn[k] = (uint16_t)(dbg_btn[k] + (pressed >> k & 1u));
    dbg_enc[EN_SELECT] += e;
    if (pressed & ~active_buttons() & ((1u << NB) - 1u)) {        /* 지금 쓰지 않는 버튼: 말없이 넘기지 않고 안내한다 */
        uint32_t bad = pressed & ~active_buttons();
        for (k = 0; k < NB && !(bad >> k & 1u); k++)
            ;
        ui.toast = (uint8_t)(k + 1);
        ui.toast_until = plat_ms() + 2500u;
        ui.redraw = 1;
    }
    for (k = 0; k < NE; k++) {           /* 노브의 움직임을 모아 두고(쓰지 않는 것도 비운다) */
        enc[k] = k == EN_SELECT ? 0 : plat_enc((int)k);
        dbg_enc[k] += enc[k];
    }
    switch (ui.screen) {
    case SC_LANG: n = TT_NLANG; break;
    case SC_LEARN: n = lesson_nunit(); break;
    case SC_MENU: n = MENU_N; break;
    case SC_SETTINGS: n = 4; break;
    case SC_BT: n = 2; break;
    case SC_RESET: n = 2; break;
    default: break;
    }
    if (e && n) {
        int c = clamp((int32_t)ui.cur + e, 0, n - 1);
        if (c != ui.cur) {
            ui.cur = (uint8_t)c;
            ui.redraw = 1;
            if (ui.screen == SC_LANG)
                speak_text(TT_LANG_ASCII[ui.cur]);
        }
    }
    if (ui.screen == SC_CHAL) {
        chal_input(pressed, enc);
        pressed = 0;
    }
    if (ui.screen == SC_BT || ui.screen == SC_BTDEV || ui.screen == SC_BTINFO) {
        bt_input(pressed, e);
        pressed = 0;
    }
    if (ui.screen == SC_STEP) {          /* 바깥(USB·TRS·블루투스)에서 온 음도 건반처럼 수업에 쓰인다 */
        int note;
        while ((note = audio_ext_pop()) >= 0)
            learn_key(note);
    } else {
        while (audio_ext_pop() >= 0)
            ;
    }
    if (ui.screen == SC_LEARN || ui.screen == SC_STEP || ui.screen == SC_UDONE) {
        learn_input(pressed, ui.screen == SC_STEP ? e : 0, enc);
        pressed = 0;                     /* 아래의 공통 처리를 건너뛴다 */
    }
    if (pressed & (1u << B_SEL)) {
        switch (ui.screen) {
        case SC_LANG:
            set.lang = ui.cur;
            settings_save();
            if (ui.lang_from_settings)
                goto_screen(SC_SETTINGS, 0);
            else
                goto_screen(SC_MENU, 0);
            break;
        case SC_MENU:
            if (ui.cur == 0) {
                goto_screen(SC_LEARN, learn_first_open());
            } else if (ui.cur == 1) {
                free_enter();
                goto_screen(SC_FREE, 0);
            } else if (ui.cur == 2) {
                groove_enter();
                goto_screen(SC_GROOVE, 0);
            } else if (ui.cur == 3) {            /* 비트 따라 만들기: 그루브박스를 열고 안내를 얹는다(D56) */
                groove_tut_open();
            } else if (ui.cur == 4) {
                chal_enter();
                goto_screen(SC_CHAL, 0);
            } else {
                goto_screen(SC_SETTINGS, 0);
            }
            break;
        case SC_SETTINGS:
            if (ui.cur == 0) {
                ui.lang_from_settings = 1;
                goto_screen(SC_LANG, set.lang < TT_NLANG ? set.lang : 0);
            } else if (ui.cur == 1) {
                bt_open();
            } else if (ui.cur == 2) {
                goto_screen(SC_RESET, 1);   /* 처음 고른 칸은 '그만두기' */
            } else {
                goto_screen(SC_ABOUT, 0);
            }
            break;
        case SC_RESET:
            if (ui.cur == 0) {
                uint32_t i;
                for (i = 0; i < sizeof set.done; i++)
                    set.done[i] = set.skip[i] = 0;
                set.best = 0;
                settings_save();
            }
            goto_screen(SC_SETTINGS, 2);
            break;
        case SC_ABOUT: goto_screen(SC_SETTINGS, 3); break;
        default: break;
        }
    }
    if ((pressed & (1u << B_HOME)) && ui.screen == SC_FREE && fr.page >= PG_PLAY_A) {     /* 연주 설정·음색 고르기·저장 화면에서는 한 단계 뒤로 */
        fr.page = PG_VAL;
        ui.redraw = 1;
        pressed &= ~(1u << B_HOME);
    }
    if ((pressed & (1u << B_HOME)) && ui.screen == SC_GROOVE) {
        if (gt.on) {                     /* 따라 하기 그만두기: 원래 패턴을 되돌리고 그루브박스에 남는다 */
            gt_end();
        } else if (ge.page != GP_MAIN) {
            ge.page = GP_MAIN;
            ui.redraw = 1;
        } else {
            groove_leave();
            goto_screen(SC_MENU, 2);
        }
        pressed &= ~(1u << B_HOME);
    }
    if ((pressed & (1u << B_HOME)) && set.lang < TT_NLANG) {
        switch (ui.screen) {
        case SC_FREE:
        case SC_SETTINGS: goto_screen(SC_MENU, ui.screen == SC_FREE ? 1 : 5); break;
        case SC_LANG: goto_screen(ui.lang_from_settings ? SC_SETTINGS : SC_MENU, 0); break;
        case SC_RESET: goto_screen(SC_SETTINGS, 2); break;
        case SC_ABOUT: goto_screen(SC_SETTINGS, 3); break;
        default: break;
        }
    }
    if (ui.screen == SC_FREE && was_free) {
        free_input(pressed, e, enc);
        if (pressed & (1u << B_OCTDN))
            play.oct = (int8_t)clamp(play.oct - 1, -2, 2), ui.redraw = 1;
        if (pressed & (1u << B_OCTUP))
            play.oct = (int8_t)clamp(play.oct + 1, -2, 2), ui.redraw = 1;
    }
    if (ui.screen == SC_GROOVE && was_groove) {
        groove_input(pressed, e, enc);
        if (ui.screen == SC_GROOVE) {
            if (pressed & (1u << B_OCTDN))
                play.oct = (int8_t)clamp(play.oct - 1, -2, 2), ui.redraw = 1;
            if (pressed & (1u << B_OCTUP))
                play.oct = (int8_t)clamp(play.oct + 1, -2, 2), ui.redraw = 1;
            groove_keys();
        }
    } else {
        play_keys(ui.screen == SC_FREE || ui.screen == SC_STEP || ui.screen == SC_CHAL);
    }
    perf_sync();
    pf_autosave();
    plat_glow(1);
    dbg_led_keys = ui.screen == SC_GROOVE ? groove_leds() : play.keys | (ui.screen == SC_STEP ? lesson_leds(&L.l) : 0u);
    plat_leds(active_buttons(), dbg_led_keys);
}

void app_input_only(void) { input(); }
void app_redraw(void) { ui.redraw = 1; }

/* ==================================================================== 화면 === */
static void draw_lang(void)
{
    int i, f;
    cv_rect(8, 26, SCR_W - 16, 1, COL_LINE);
    ui_text(8, 4, TT_LANG_FONT[ui.cur], TT_STR[ui.cur][S_T_LANG], COL_ACC);
    for (i = 0; i < TT_NLANG; i++) {
        int32_t y = 40 + i * 30;
        if (i == ui.cur)
            cv_rect(8, y, SCR_W - 16, 26, COL_ACC);
        ui_text(20, y + 4, TT_LANG_FONT[i], TT_LANG_NAME[i], i == ui.cur ? COL_BG : COL_TXT);
    }
    f = TT_LANG_FONT[ui.cur];
    ui_footer(f, TT_STR[ui.cur][S_H_LANG]);
}

static void draw_menu(void)
{
    int i, f = cur_font();
    ui_header(f, str(S_T_APP));
    for (i = 0; i < MENU_N; i++)
        ui_list_row(34 + i * 29, f, str(MENU_ID[i]), i == ui.cur);
    ui_footer(f, str(S_H_MENU));
}

static void draw_settings(void)
{
    static const uint16_t ID[4] = {S_M_SET_LANG, S_M_SET_BT, S_M_SET_RESET, S_M_SET_ABOUT};
    int i, f = cur_font();
    ui_header(f, str(S_T_SETTINGS));
    for (i = 0; i < 4; i++)
        ui_list_row(44 + i * 34, f, str(ID[i]), i == ui.cur);
    ui_footer(f, str(S_H_SETTINGS));
}

static void draw_reset(void)
{
    int f = cur_font();
    ui_header(f, str(S_T_RESET));
    ui_para(8, 40, f, str(S_Q_RESET), SCR_W - 16, 3, COL_TXT);
    ui_list_row(120, f, str(S_O_YES), ui.cur == 0);
    ui_list_row(150, f, str(S_O_NO), ui.cur == 1);
    ui_footer(f, str(S_H_ASK));
}

static void draw_about(void)
{
    int f = cur_font();
    ui_header(f, str(S_T_ABOUT));
    ui_para(8, 40, f, str(S_P_ABOUT), SCR_W - 16, 3, COL_TXT);
    ui_footer(f, str(S_H_ABOUT));
}

static void draw(void)
{
    cv_begin(SCR_W, 240, COL_BG);
    scr_reset();
    switch (ui.screen) {
    case SC_LANG: draw_lang(); break;
    case SC_MENU: draw_menu(); break;
    case SC_LEARN: draw_learn_list(); break;
    case SC_STEP: draw_step(); break;
    case SC_UDONE: draw_unit_done(); break;
    case SC_CHAL: draw_chal(); break;
    case SC_FREE: draw_free(); break;
    case SC_SETTINGS: draw_settings(); break;
    case SC_RESET: draw_reset(); break;
    case SC_ABOUT: draw_about(); break;
    case SC_BT: draw_bt(); break;
    case SC_BTDEV: draw_btdev(); break;
    case SC_BTINFO: draw_bt_info(); break;
    case SC_GROOVE: draw_groove(); break;
    default: break;
    }
    draw_status();
    if (ui.toast)
        draw_toast();
    draw_lowbat();
    draw_popup();
    cv_blit(0, 0);
    live_drawn();
}

void app_ui_init(void)
{
    touch_on(1);
    lcd_fill(0, 0, 240, 240, COL_BG);
    goto_screen(set.lang < TT_NLANG ? SC_MENU : SC_LANG, 0);
}

static struct {
    uint32_t n, us_sum, us_max;          /* 화면 전체를 다시 그린 횟수, 걸린 시간(마이크로초) 합·최대 */
} full;

void app_frame(void)
{
    static uint8_t last_screen = 0xFF, last_cur = 0xFF;
    input();
    learn_frame();
    bt_frame();
    groove_frame();
    status_frame();
    if (sv.saved_until && (int32_t)(plat_ms() - sv.saved_until) >= 0) {
        sv.saved_until = 0;
        ui.redraw = 1;
    }
    if (ui.toast && (int32_t)(plat_ms() - ui.toast_until) >= 0) {
        ui.toast = 0;
        ui.redraw = 1;
    }
    if (ui.screen != last_screen || ui.cur != last_cur) {
        last_screen = ui.screen;
        last_cur = ui.cur;
        ui.redraw = 1;
        if (ui.screen == SC_MENU)
            speak_id(MENU_ID[ui.cur]);
    }
    if (ui.redraw) {
        uint32_t t0 = plat_ticks24(), dt;
        ui.redraw = 0;
        draw();
        dt = (plat_ticks24() - t0) / PLAT_TICKS_PER_US;
        full.n++;
        full.us_sum += dt;
        if (dt > full.us_max)
            full.us_max = dt;
    }
    live_tick();
}

/* ---- 개발용 읽기: fm1_remote.py log 에 우리 줄이 찍힌다(한 줄 40자 이내) ---- */
static char *put_u(char *p, const char *name, uint32_t v)
{
    char t[11];
    int n = 0;
    while (*name)
        *p++ = *name++;
    do {
        t[n++] = (char)('0' + v % 10u);
        v /= 10u;
    } while (v);
    while (n)
        *p++ = t[--n];
    *p++ = ' ';
    return p;
}

void app_log(void (*line)(const char *t))
{
    char b[41], *p = b;
    p = put_u(p, "cpu%", plat_cpu_pct());
    p = put_u(p, "xrun", plat_xruns());
    p = put_u(p, "voices", (uint32_t)fm_active_voices(&eng));
    p = put_u(p, "up_s", plat_ms() / 1000u);
    *p = 0;
    line(b);
    p = b;
    p = put_u(p, "band_n", live.n);
    p = put_u(p, "avg_us", live.n ? live.us_sum / live.n : 0);
    p = put_u(p, "max_us", live.us_max);
    *p = 0;
    line(b);
    p = b;
    p = put_u(p, "blit_avg", live.n ? live.blit_sum / live.n : 0);
    p = put_u(p, "blit_max", live.blit_max);
    *p = 0;
    line(b);
    p = b;
    p = put_u(p, "full_n", full.n);
    p = put_u(p, "avg_us", full.n ? full.us_sum / full.n : 0);
    p = put_u(p, "max_us", full.us_max);
    *p = 0;
    line(b);
    p = b;
    p = put_u(p, "batt_raw", (uint32_t)bat.raw);
    p = put_u(p, "pct", (uint32_t)(bat.shown < 0 ? 0 : bat.shown));
    p = put_u(p, "chg", (uint32_t)(bat.chg + 1));
    *p = 0;
    line(b);
    p = put_u(p, "knob", plat_master());
    *p = 0;
    line(b);
}

/* ============================================================ 시험 도구 === */
#if defined(PLAT_HOST) || FM1B_MIRROR
/* 시뮬레이터의 expect 와 기기의 시험용 SysEx 가 같은 이름으로 앱 상태를 읽는다 */

/* (기기에는 libc 가 없다: 이름 비교는 직접) */
static int nm_num(const char *s)             /* 10진수 읽기(기기 빌드에는 libc 의 atoi 가 없다) */
{
    int v = 0;
    while (*s >= '0' && *s <= '9')
        v = v * 10 + *s++ - '0';
    return v;
}

static int nm_eq(const char *a, const char *b)
{
    while (*a && *a == *b)
        a++, b++;
    return *a == *b ? 0 : 1;
}
static int nm_pre(const char *a, const char *b, int n)
{
    for (; n > 0; n--, a++, b++)
        if (*a != *b || !*a)
            return *a != *b;
    return 0;
}

static uint32_t hash_mark, hash_pat[GV_NPAT];                   /* host 의 mark_hash 명령이 적어 둔 패턴 지문(저장 → 재시작 뒤 같은지 비교) */

int app_expect(const char *what, int *got)
{
    if (!nm_eq(what, "lang"))
        *got = set.lang == LANG_NONE ? -1 : set.lang;
    else if (!nm_eq(what, "buttons"))
        *got = (int)active_buttons();
    else if (!nm_eq(what, "toast"))
        *got = ui.toast ? ui.toast - 1 : -1;
    else if (!nm_eq(what, "screen"))
        *got = ui.screen;
    else if (!nm_eq(what, "cursor"))
        *got = ui.cur;
    else if (!nm_eq(what, "note"))
        *got = play.last;
    else if (!nm_eq(what, "oct"))
        *got = play.oct;
    else if (!nm_eq(what, "voices"))
        *got = fm_active_voices(&eng);
    else if (!nm_eq(what, "score"))
        *got = ch.score;
    else if (!nm_eq(what, "round"))
        *got = ch.round;
    else if (!nm_eq(what, "best_pos"))
        *got = set.best > 0;
    else if (!nm_eq(what, "score_pos"))
        *got = ch.score > 0;
    else if (!nm_eq(what, "preset"))
        *got = fr.preset;
    else if (!nm_eq(what, "fr_page"))
        *got = fr.page;
    else if (!nm_eq(what, "fr_op"))
        *got = fr.op;
    else if (!nm_pre(what, "enc", 3) && what[3] >= '0' && what[3] <= '6' && !what[4])   /* 앱이 받은 노브 칸 수(EN_* 순서) */
        *got = (int)dbg_enc[what[3] - '0'];
    else if (!nm_pre(what, "btn", 3) && what[3] >= '0' && what[3] <= '9' && (!what[4] || (!what[5] && what[3] == '1' && what[4] <= '3')))   /* 버튼 눌림 횟수(B_* 순서) */
        *got = dbg_btn[what[4] ? 10 + what[4] - '0' : what[3] - '0'];
    else if ((what[0] == 'c' || what[0] == 'q') && what[1] >= '0' && what[1] <= '9' && what[2] == '.' && what[3] >= '0' && what[3] <= '6' && !what[4])   /* c<종류>.<오퍼레이터>: 자유 연주의 값, q: 수업의 값 */
        *got = lesson_param_get(what[0] == 'c' ? &cur_patch : &L.l.patch, LP_PID(what[1] - '0', what[3] - '0'));
    else if (!nm_eq(what, "g_run"))              /* 그루브박스: 재생 중, 방금 친 단계, 패턴, 트랙, 화면, 고른 칸 … */
        *got = grv.running;
    else if (!nm_eq(what, "g_step"))
        *got = grv.played;
    else if (!nm_eq(what, "g_pat"))
        *got = grv.cur;
    else if (!nm_eq(what, "g_track"))
        *got = ge.track;
    else if (!nm_eq(what, "g_page"))
        *got = ge.page;
    else if (!nm_eq(what, "g_cursor"))
        *got = ge.cur;
    else if (!nm_eq(what, "g_len"))
        *got = gp()->len;
    else if (!nm_eq(what, "g_bpm"))
        *got = gp()->tempo;
    else if (!nm_eq(what, "g_swing"))
        *got = gp()->swing;
    else if (!nm_eq(what, "g_mute"))
        *got = grv.mute;
    else if (!nm_eq(what, "g_solo"))
        *got = grv.solo;
    else if (!nm_eq(what, "g_chain"))
        *got = grv.chain_on;
    else if (!nm_eq(what, "g_rec"))
        *got = ge.rec;
    else if (!nm_eq(what, "g_ext"))
        *got = grv.ext_run;
    else if (!nm_eq(what, "g_clock"))
        *got = grv.clock_src == CLK_EXT ? 2 : grv.clock_out;
    else if (!nm_eq(what, "g_hash"))
        *got = (int)(groove_hash() & 0x7FFFFFFFu);
    else if (!nm_eq(what, "g_lane"))
        *got = ge.lane;
    else if (!nm_eq(what, "gt_on"))                /* 따라 하기: 켜짐·단계·판정·저장 칸·저장함·빈 칸 수·위쪽 표의 레인 칸(gt_l<레인>.<칸>) */
        *got = gt.on;
    else if (!nm_eq(what, "gt_step"))
        *got = gt.step;
    else if (!nm_eq(what, "gt_solved"))
        *got = gt.on ? gt_solved() : -1;
    else if (!nm_eq(what, "gt_dest"))
        *got = gt.dest;
    else if (!nm_eq(what, "gt_saved"))
        *got = gt.saved;
    else if (!nm_eq(what, "gt_empty"))
        *got = gt.nempty;
    else if (!nm_eq(what, "gt_work"))
        *got = gt.work;
    else if (!nm_eq(what, "g_cur_pat"))
        *got = grv.cur;
    else if (what[0] == 'g' && what[1] == 'l' && what[2] >= '0' && what[2] <= '5' && what[3] == '.')   /* gl<레인>.<칸>: 드럼 레인 칸이 켜졌나 */
        *got = (grv.pat[grv.cur].drum[nm_num(what + 4) & 31] >> (what[2] - '0')) & 1;
    else if (!nm_eq(what, "key_leds"))               /* 건반 불빛으로 보낸 마지막 값(눌러야 할 건반 안내 시험) */
        *got = (int)dbg_led_keys;
    else if (what[0] == 'g' && what[1] == '_' && what[2] == 's' && what[3] == 'a' && what[4] == 'm' && what[5] == 'e' && what[6] >= '0' && what[6] <= '9')   /* g_same<패턴>: 그 패턴이 mark_hash 때 그대로인가 */
        *got = groove_pat_hash1(nm_num(what + 6) % GV_NPAT) == hash_pat[nm_num(what + 6) % GV_NPAT];
    else if (!nm_eq(what, "g_hash_mark"))
        *got = groove_hash() == hash_mark;
    else if (what[0] == 'g' && (what[1] == 's' || what[1] == 'n') && what[2] >= '0' && what[2] <= '3' && what[3] == '.' && what[4] >= '0' && what[4] <= '9' && (!what[5] || (what[5] >= '0' && what[5] <= '9' && !what[6])))
    {                                            /* gs<트랙>.<칸>: 그 칸이 켜졌나, gn: 그 칸의 음(드럼은 레인 비트) */
        int tr = what[2] - '0', st = what[4] - '0';
        const gpat_t *gq = &grv.pat[grv.cur];
        if (what[5])
            st = st * 10 + what[5] - '0';
        if (st >= GV_MAXSTEP)
            return 0;
        if (what[1] == 's')
            *got = tr == 0 ? (gq->drum[st] & GV_LANE_MASK) != 0 : gq->n[tr - 1][st].len != 0;
        else
            *got = tr == 0 ? gq->drum[st] & GV_LANE_MASK : gq->n[tr - 1][st].note;
    }
    else if (!nm_eq(what, "pf_hold"))
        *got = pf.hold;
    else if (!nm_eq(what, "pf_arp"))
        *got = arp.on;
    else if (!nm_eq(what, "pf_trans"))
        *got = pf.transpose;
    else if (!nm_eq(what, "pf_scale"))
        *got = pf.scale;
    else if (!nm_eq(what, "pf_vc"))
        *got = pf.vcurve;
    else if (!nm_eq(what, "pf_chord"))
        *got = pf.chord;
    else if (!nm_eq(what, "pf_root"))
        *got = pf.root;
    else if (!nm_eq(what, "pf_amode"))
        *got = pf.amode;
    else if (!nm_eq(what, "pf_arate"))
        *got = pf.arate;
    else if (!nm_eq(what, "pf_aoct"))
        *got = pf.aoct;
    else if (!nm_eq(what, "pf_page"))
        *got = fr.page;
    else if (!nm_eq(what, "user_n")) {
        int u;
        *got = 0;
        for (u = 0; u < USER_N; u++)
            *got += usr.s[u].used;
    }
    else if (!nm_eq(what, "preset_n"))
        *got = PRESET_N;
    else if (!nm_eq(what, "cpu"))             /* 오디오 부하 %, 끊김(xrun), 그리는 시간(µs): 실기기 측정(device_run.py) */
        *got = (int)plat_cpu_pct();
    else if (!nm_eq(what, "xrun"))
        *got = (int)plat_xruns();
    else if (!nm_eq(what, "band_n"))
        *got = (int)live.n;
    else if (!nm_eq(what, "band_avg"))
        *got = (int)(live.n ? live.us_sum / live.n : 0);
    else if (!nm_eq(what, "band_max"))
        *got = (int)live.us_max;
    else if (!nm_eq(what, "blit_avg"))
        *got = (int)(live.n ? live.blit_sum / live.n : 0);
    else if (!nm_eq(what, "blit_max"))
        *got = (int)live.blit_max;
    else if (!nm_eq(what, "full_n"))
        *got = (int)full.n;
    else if (!nm_eq(what, "full_avg"))
        *got = (int)(full.n ? full.us_sum / full.n : 0);
    else if (!nm_eq(what, "full_max"))
        *got = (int)full.us_max;
#ifndef PLAT_HOST
    else if (what[0] == 'p' && (what[1] == 'e' || what[1] == 'd' || what[1] == 'b') && what[2] >= '0' && what[2] <= '9' && (!what[3] || (!what[4] && what[2] == '1' && what[3] <= '3')))   /* 패널 보정표: 역할 → 노브·버튼 번호, 노브 방향 */
    {
        int k = what[3] ? 10 + what[3] - '0' : what[2] - '0';
        if ((what[1] == 'b' && k < NB) || (what[1] != 'b' && k < NE))
            *got = what[1] == 'e' ? panel.enc[k] : what[1] == 'd' ? panel.dir[k] : panel.btn[k];
        else
            return 0;
    }
#endif
    else if (!nm_eq(what, "master"))
        *got = (int)audio_master_q12;
    else if (!nm_eq(what, "knob"))             /* MASTER 손잡이 자리 0..4096(master 는 소리에 걸리는 이득) */
        *got = (int)plat_master();
    else if (!nm_eq(what, "vol_pct"))          /* 볼륨 팝업이 가리키는 % (떠 있지 않아도 마지막 값) */
        *got = vol.pct;
    else if (!nm_eq(what, "vol_on"))
        *got = vol.on;
    else if (!nm_eq(what, "batt_raw"))
        *got = (int)bat.raw;
    else if (!nm_eq(what, "batt_pct"))         /* 화면에 보이는 %(5 단위), -1 못 읽음 */
        *got = bat.shown;
    else if (!nm_eq(what, "batt_chg"))
        *got = bat.chg;
    else if (!nm_eq(what, "batt_usb"))
        *got = bat.usb;
    else if (!nm_eq(what, "batt_icon"))
        *got = bt_view.icon;
    else if (!nm_eq(what, "batt_warn"))
        *got = bt_view.warn;
    else if (!nm_eq(what, "low_on"))           /* 저장 권유가 떠 있다 */
        *got = bat.low_until != 0;
    else if (!nm_eq(what, "lock"))           /* 해 보기 잠김 안내가 떠 있다 */
        *got = L.lock_until != 0;
    else if (what[0] && what[1] >= '1' && what[1] <= '4' && !what[2] && (what[0] == 'r' || what[0] == 'l'))   /* r1..r4, l1..l4: 고른 오퍼레이터의 엔벨로프 값 */
        *got = what[0] == 'r' ? cur_patch.op[fr.op].eg.r[what[1] - '1'] : cur_patch.op[fr.op].eg.l[what[1] - '1'];
    else if (!nm_eq(what, "algo"))
        *got = cur_patch.algo + 1;
    else if (!nm_eq(what, "unit"))
        *got = L.l.unit;
    else if (!nm_eq(what, "step"))
        *got = L.l.step;
    else if (!nm_eq(what, "solved"))
        *got = L.l.solved;
    else if (!nm_eq(what, "pick"))
        *got = L.l.pick;
    else if (!nm_eq(what, "wrong"))
        *got = L.l.wrong;
    else if (!nm_eq(what, "done"))
        *got = lesson_unit_complete(set.done, ui.cur < lesson_nunit() ? ui.cur : 0);
    else if (!nm_eq(what, "skipped")) {        /* 넘긴 채로 남은 단계 수(전체) */
        int u;
        *got = 0;
        for (u = 0; u < lesson_nunit(); u++)
            *got += lesson_unit_skips(set.done, set.skip, u);
    } else if (!nm_eq(what, "unit_skips"))      /* 목록에서 고른 단원의 넘긴 단계 수 */
        *got = lesson_unit_skips(set.done, set.skip, ui.cur < lesson_nunit() ? ui.cur : 0);
    else if (!nm_eq(what, "skip_arm"))
        *got = L.skip_arm;
    else if (!nm_eq(what, "bt_on"))         /* 설정의 블루투스(1 켜짐) */
        *got = bt_on();
    else if (!nm_eq(what, "bt_seen"))       /* 처음 안내를 봤다 */
        *got = (set.bt >> 1) & 1;
    else if (!nm_eq(what, "bt_pc"))         /* 폰·컴퓨터: 0 꺼짐 1 기다림 2 연결됨 */
        *got = bt_pc_state();
    else if (!nm_eq(what, "bt_dev"))        /* 건반: 0 없음 1 연결 중 2 연결됨 */
        *got = bt_dev_state();
    else
        return 0;
    return 1;
}

/* 시험용 SysEx: F0 7D 54 46 op ... F7. 답은 F0 7D 54 46 10 "이름=값" F7(7비트 글자)
 *   1 언어       진도·설정을 지우고 그 언어를 고른 채 메뉴로(0x7F: 언어를 안 고른 처음 상태, 언어 화면)
 *   6            그리는 시간 통계를 0 으로
 *   2 단원 단계  그 단원의 그 단계를 처음 들어온 상태로 연다(앞 단계를 풀지 않아도)
 *   3 화면 [단원] 0 메뉴, 1 단원 목록(고른 줄=단원), 2 자유 연주, 3 소리 맞히기
 *   5 이름...    app_expect 의 이름으로 읽는다(답: "이름=값", 모르는 이름은 "이름=?") */
int app_sysex(const uint8_t *p, uint32_t n)
{
    uint8_t f[48];
    uint32_t i = 0, k;
    int v = 0;
    if (n < 4u || p[0] != 0x7Du || p[1] != 0x54u || p[2] != 0x46u)
        return 0;
    switch (p[3]) {
    case 6:                                  /* 그리는 시간 통계를 0 으로(새로 재기 시작) */
        live.n = live.us_sum = live.us_max = live.blit_sum = live.blit_max = 0;
        full.n = full.us_sum = full.us_max = 0;
        break;
    case 1:
        settings_defaults();
        set.lang = n > 4u && p[4] < TT_NLANG ? p[4] : (n > 4u && p[4] == 0x7Fu ? LANG_NONE : 0);
        ui.lang_from_settings = 0;
        settings_save();
        fm_patch_init(&cur_patch);               /* 처음 켠 것처럼: 자유 연주·도전·옥타브도 처음 값으로 */
        fr.preset = fr.op = fr.page = 0;
        play.oct = 0;
        if (ui.screen == SC_GROOVE)
            groove_leave();
        pf_reset(); pf.hold = pf.arp_on = 0;
        sus_release_all();
        ch.phase = ch.round = ch.score = 0;
        seq_stop();
        audio_all_off();
        audio_set_patch(&cur_patch);
        seq_cur = &cur_patch;
        goto_screen(set.lang < TT_NLANG ? SC_MENU : SC_LANG, 0);
        break;
    case 2:
        if (n >= 6u && p[4] < lesson_nunit() && p[5] < lesson_unit(p[4])->n)
            learn_open_at(p[4], p[5]);
        break;
    case 3:
        if (n < 5u)
            break;
        if (ui.screen == SC_GROOVE)
            groove_leave();
        seq_stop();
        audio_all_off();
        audio_set_patch(&cur_patch);
        seq_cur = &cur_patch;
        if (p[4] == 1)
            goto_screen(SC_LEARN, n > 5u && p[5] < lesson_nunit() ? p[5] : 0);
        else if (p[4] == 2) {
            free_enter();
            goto_screen(SC_FREE, 0);
        } else if (p[4] == 3) {
            chal_enter();
            goto_screen(SC_CHAL, 0);
        } else
            goto_screen(SC_MENU, 0);
        break;
    case 5: {
        char name[16];
        for (k = 0; 4u + k < n && k < sizeof name - 1u; k++)
            name[k] = (char)p[4u + k];
        name[k] = 0;
        f[i++] = 0xF0; f[i++] = 0x7D; f[i++] = 0x54; f[i++] = 0x46; f[i++] = 0x10;
        for (k = 0; name[k] && i < 30u; k++)
            f[i++] = (uint8_t)name[k];
        f[i++] = '=';
        if (!app_expect(name, &v)) {
            f[i++] = '?';
        } else {
            char t[12];
            int m = 0;
            uint32_t u = v < 0 ? (uint32_t)-v : (uint32_t)v;
            if (v < 0)
                f[i++] = '-';
            do {
                t[m++] = (char)('0' + u % 10u);
                u /= 10u;
            } while (u);
            while (m)
                f[i++] = (uint8_t)t[--m];
        }
        f[i++] = 0xF7;
        plat_sysex_send(f, i);
        break;
    }
    default: break;
    }
    return 1;
}
#endif

#ifdef PLAT_HOST
static int host_fails;

/* screen_has 글 / screen_not 글 / screen_dump: 지금 화면에 그린 글을 확인한다 */
int app_host_cmd(const char *cmd, const char *a, const char *b, const char *c, const char *d)
{
    const char *t;
    int want;
    (void)d;
    if (!strcmp(cmd, "batt")) {              /* batt RAW [충전 [USB]]: 배터리 값을 주입한다(충전 -1 모름·0·1·2, USB 0·1). batt off: 풀기 */
        bat.ovr = 0;
        if (a && strcmp(a, "off")) {
            bat.ovr = 1;
            bat.ovr_raw = (int32_t)atoi(a);
            bat.ovr_chg = b ? atoi(b) : 0;
            bat.ovr_usb = c ? atoi(c) : 0;
        }
        bat.acc = 0, bat.shown = -1, bat.next = 0;
        printf("  ok batt %s\n", a ? a : "");
        return 1;
    }
    if (!strcmp(cmd, "store_junk")) {        /* store_junk N: 저장 개체 N 에 쓰레기를 쓴다(깨진 저장 데이터 시험, D54) */
        uint8_t junk[200];
        int i;
        for (i = 0; i < (int)sizeof junk; i++)
            junk[i] = 0xA5;
        i = a ? atoi(a) : 0;
        printf("  ok store_junk %d rc %d\n", i, plat_store_save((uint32_t)i, junk, sizeof junk));
        return 1;
    }
    if (!strcmp(cmd, "mark_hash")) {
        hash_mark = groove_hash();
        groove_pat_hashes(hash_pat);
        printf("  ok mark_hash %08x\n", (unsigned)hash_mark);
        return 1;
    }
    if (!strcmp(cmd, "screen_dump")) {
        printf("screen[%d]:\n%s", ui.screen, scr_log);
        return 1;
    }
    want = !strcmp(cmd, "screen_has");
    if (!want && strcmp(cmd, "screen_not"))
        return 0;
    t = plat_host_line;
    while (*t == ' ')
        t++;
    while (*t && *t != ' ')
        t++;
    while (*t == ' ')
        t++;
    {
        char text[160];
        uint32_t n = 0;
        while (t[n] && t[n] != '\n' && t[n] != '\r' && n < sizeof text - 1u) {
            text[n] = t[n];
            n++;
        }
        text[n] = 0;
        if ((strstr(scr_log, text) != 0) == want) {
            printf("  ok %s \"%s\"\n", cmd, text);
        } else {
            printf("FAIL %s \"%s\" (화면: %s)\n", cmd, text, scr_log);
            host_fails++;
        }
    }
    return 1;
}

int app_host_fails(void) { return host_fails; }

void app_host_reboot(void)
{
    perf_cfg_t c;
    perf_cfg_default(&c);
    pf_from_cfg(&c);
    pf.hold = pf.arp_on = 0;
    sus_n = 0;
}
#endif
