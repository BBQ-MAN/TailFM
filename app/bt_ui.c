/* SPDX-License-Identifier: MPL-2.0 */
/* 블루투스 MIDI 화면(D7): 설정의 블루투스 줄, 켜기·끄기와 연결 상태, 건반 찾기, 처음 켜는 사람의 안내 한 화면.
 * app.c 가 free_ui.c 뒤에서 포함한다. 와이파이·블루투스 오디오는 쓰지 않는다. 연결 자체는 플랫폼(자체 스택)이 하고,
 * 들어온 MIDI 는 USB·TRS 와 같은 길(audio.c audio_midi_in)로 소리와 수업에 닿는다.
 * 장치 이름은 스택이 ASCII 로 정리해 준다(모르는 글자는 '?', bt/ble/ble_scan.c). */

static struct {
    uint8_t msg;                         /* 알림 문구(S_ 번호), 0 없음 */
    uint32_t msg_until;                  /* 알림을 보일 때까지(ms) */
    uint32_t seen;                       /* 마지막으로 그린 연결 상태(바뀌면 다시 그린다) */
} bt;

static int bt_on(void) { return tailfm_ble_on(); }

/* 연결 상태: 폰·컴퓨터 0 꺼짐/1 기다림/2 연결됨, 건반 0 없음/1 연결 중/2 연결됨 */
static int bt_pc_state(void) { return !bt_on() ? 0 : plat_ble_connected() ? 2 : 1; }
static int bt_dev_state(void) { return !bt_on() ? 0 : btdev_ready() ? 2 : btdev_busy() ? 1 : 0; }

static void bt_notice(int id, const char *a, const char *b)
{
    bt.msg = (uint8_t)id;
    bt.msg_until = plat_ms() + 3000u;
    ui.redraw = 1;
    app_say(a, b);
}

static void bt_toggle(void)
{
    set.bt ^= 1u;
    settings_save();
    plat_ble_enable(bt_on());
    app_say("BLUETOOTH", bt_on() ? "ON" : "OFF");
    ui.redraw = 1;
}

/* 설정에서 블루투스 줄을 열었다: 처음이면 안내 한 화면부터 */
static void bt_open(void) { goto_screen((set.bt & 2u) ? SC_BT : SC_BTINFO, 0); }

static void bt_input(uint32_t pressed, int32_t sel_turn)
{
    switch (ui.screen) {
    case SC_BTINFO:
        if (pressed & (1u << B_SEL)) {
            set.bt |= 2u;
            settings_save();
            goto_screen(SC_BT, 0);
        } else if (pressed & (1u << B_HOME)) {
            goto_screen(SC_SETTINGS, 1);
        }
        break;
    case SC_BT:
        if (pressed & (1u << B_SEL)) {
            if (ui.cur == 0)
                bt_toggle();
            else if (bt_on())
                goto_screen(SC_BTDEV, 0);
        } else if (pressed & (1u << B_HOME)) {
            goto_screen(SC_SETTINGS, 1);
        }
        break;
    case SC_BTDEV:
        if (sel_turn && !btdev_busy()) {
            btdev_choose(btdev_pick() + (sel_turn > 0 ? 1 : -1));
            ui.redraw = 1;
        }
        if (pressed & (1u << B_SEL)) {
            int ev = btdev_save();
            if (ev == BTDEV_CONNECTING)
                bt_notice(S_M_BT_CONNECTING, "KEYBOARD", btdev_word(ev));
            else if (ev == BTDEV_LET_GO)
                bt_notice(S_M_BT_KB_NONE, "KEYBOARD", btdev_word(ev));
            else
                bt_notice(S_M_BT_NONE, "KEYBOARD", btdev_word(ev));
        } else if (pressed & (1u << B_HOME)) {
            goto_screen(SC_BT, 1);
        }
        break;
    default: break;
    }
}

/* 매 프레임: 찾기 화면이 떠 있는 동안만 장치를 찾고, 일어난 일을 알린다 */
static void bt_frame(void)
{
    int ev;
    uint32_t s;
    btdev_page(ui.screen == SC_BTDEV && bt_on());
    while ((ev = btdev_event()) != BTDEV_NONE) {
        if (ev == BTDEV_CONNECTED)
            bt_notice(S_M_BT_CONNECTED, "KEYBOARD", btdev_word(ev));
        else if (ev == BTDEV_NO_ANSWER)
            bt_notice(S_M_BT_NOANS, "KEYBOARD", btdev_word(ev));
        else if (ev == BTDEV_LOST)
            bt_notice(S_M_BT_LOST, "KEYBOARD", btdev_word(ev));
        else
            ui.redraw = 1;
    }
    s = (uint32_t)bt_pc_state() | (uint32_t)bt_dev_state() << 2 | (uint32_t)bt_on() << 4 |
        (uint32_t)(plat_ble_passkey() >= 0) << 5 | (uint32_t)btdev_count() << 6 | (uint32_t)btdev_pick() << 10;
    if (s != bt.seen) {
        bt.seen = s;
        ui.redraw = 1;
    }
    if (bt.msg && (int32_t)(plat_ms() - bt.msg_until) >= 0) {
        bt.msg = 0;
        ui.redraw = 1;
    }
}

static void draw_bt_info(void)
{
    int f = cur_font();
    ui_header(f, str(S_T_BT_INFO));
    ui_para(8, 40, f, str(S_P_BT_INFO), SCR_W - 16, 3, COL_TXT);
    ui_para(8, 118, f, str(S_P_BT_INFO2), SCR_W - 16, 3, COL_TXT);
    ui_footer(f, str(S_H_BT_INFO));
}

static void draw_bt(void)
{
    static const uint16_t PC[3] = {S_M_BT_PC_OFF, S_M_BT_PC_WAIT, S_M_BT_PC_ON};
    static const uint16_t KB[3] = {S_M_BT_KB_NONE, S_M_BT_KB_BUSY, S_M_BT_KB_ON};
    int f = cur_font();
    ui_header(f, str(S_T_BT));
    ui_list_row(44, f, str(bt_on() ? S_M_BT_ON : S_M_BT_OFF), ui.cur == 0);
    ui_list_row(78, f, str(S_M_BT_FIND), ui.cur == 1);
    cv_rect(8, 118, SCR_W - 16, 1, COL_LINE);
    ui_text(8, 128, f, str(PC[bt_pc_state()]), bt_pc_state() == 2 ? COL_OK : COL_DIM);
    ui_text(8, 156, f, str(KB[bt_dev_state()]), bt_dev_state() == 2 ? COL_OK : COL_DIM);
    if (bt.msg)
        ui_text(8, 184, f, str(bt.msg), COL_ACC);
    ui_footer(f, str(S_H_SETTINGS));
}

static void draw_btdev(void)
{
    int f = cur_font(), i, n = btdev_count(), first, s = bt_dev_state();
    char name[24];
    ui_header(f, str(S_T_BTDEV));
    if (s) {                             /* 연결 중이거나 연결됨 */
        ui_text(8, 44, f, str(s == 2 ? S_M_BT_CONNECTED : S_M_BT_CONNECTING), COL_OK);
        ui_text(8, 72, f, btdev_name(), COL_TXT);
    } else if (n == 0) {
        ui_text(8, 44, f, str(S_M_BT_SCANNING), COL_TXT);
        ui_text(8, 72, f, str(S_M_BT_NONE), COL_DIM);
    } else {                             /* 찾은 장치: 다섯 줄 창 */
        first = btdev_pick() < 5 ? 0 : btdev_pick() - 4;
        for (i = first; i < n && i < first + 5; i++) {
            btdev_found(i, name, 0);
            ui_list_row(36 + (i - first) * 28, f, name, i == btdev_pick());
        }
    }
    if (plat_ble_passkey() >= 0) {       /* 건반이 번호를 물을 때(없으면 -1): 건반에서 입력한다 */
        char code[8];
        int32_t v = plat_ble_passkey(), d;
        for (d = 5; d >= 0; d--, v /= 10)
            code[d] = (char)('0' + v % 10);
        code[6] = 0;
        ui_para(8, 120, f, str(S_I_BT_CODE), SCR_W - 16, 2, COL_TXT);
        ui_text(8, 168, f, code, COL_ACC);
    } else if (bt.msg) {
        ui_text(8, 184, f, str(bt.msg), COL_ACC);
    }
    ui_footer(f, str(s ? S_H_BTDEV_ON : S_H_BTDEV));
}
