/* SPDX-License-Identifier: MPL-2.0 */
/* 상단 줄(모든 화면 공통): 오른쪽 위 배터리 %, MASTER 를 돌리면 위쪽에 뜨는 볼륨 팝업, 배터리가 거의 없을 때 저장 권유.
 * app.c 가 포함한다(ui, str, cur_font 를 쓴다). 값 환산은 play/power.c(단위 시험). */

#define BATT_MS 500                       /* 배터리를 읽는 간격(플랫폼의 평균이 이미 1.6 초) */
#define LOW_SHOW_MS 5000                  /* 저장 권유가 떠 있는 시간 */
#define LOW_AGAIN_MS 60000                /* 5 % 이하로 계속 쓰면 이 간격으로 다시 */
#define POP_DRAW_MS 50                    /* 손잡이를 빨리 돌려도 팝업은 이 간격으로만 다시 그린다(전체 화면을 다시 그리므로) */

static struct {
    int32_t acc;                          /* 평균의 합(power_smooth) */
    int shown;                            /* 표시값(5 단위), -1 못 읽음 */
    int32_t raw;
    int usb, chg;
    uint32_t next, low_until, low_next;
    uint8_t low_on;
#ifdef PLAT_HOST
    uint8_t ovr;                          /* 시험: 값을 주입한다(batt 명령) */
    int32_t ovr_raw;
    int ovr_usb, ovr_chg;
#endif
} bat = {.shown = -1, .chg = -1};
static power_view_t bt_view = {PW_ICON_NONE, 0, "--%"};

static struct {
    uint8_t init, on, dirty;
    int32_t base;                         /* 마지막으로 팝업을 띄운(또는 따라간) 때의 손잡이 값 */
    int pct;
    uint32_t until, drawn;
} vol;

static int str_ne(const char *a, const char *b)
{
    while (*a && *a == *b)
        a++, b++;
    return *a != *b;
}

static void status_read(void)
{
    power_view_t nv;
    int mv, pct, shown = bat.shown;
    bat.raw = plat_battery_raw();
    bat.usb = plat_battery() == 4;
    bat.chg = plat_battery_charging();
#ifdef PLAT_HOST
    if (bat.ovr)
        bat.raw = bat.ovr_raw, bat.usb = bat.ovr_usb, bat.chg = bat.ovr_chg;
#endif
    if (bat.raw > 0) {
        mv = power_smooth(&bat.acc, power_mv(bat.raw));
        pct = power_pct(mv);
        shown = power_show(bat.shown, pct);
    }
    power_view(bat.usb, bat.chg, shown, &nv);
    if (shown != bat.shown || nv.icon != bt_view.icon || nv.warn != bt_view.warn || str_ne(nv.text, bt_view.text)) {
        bat.shown = shown;
        bt_view = nv;
        ui.redraw = 1;
    }
}

/* 메인 루프에서 프레임마다 한 번 */
static void status_frame(void)
{
    uint32_t now = plat_ms();
    int32_t pot = (int32_t)plat_master(), d;
    if ((int32_t)(now - bat.next) >= 0) {
        bat.next = now + BATT_MS;
        status_read();
        if (bt_view.warn == 2) {                                   /* 배터리로 도는 중 5 % 이하 */
            if (!bat.low_on || (int32_t)(now - bat.low_next) >= 0) {
                bat.low_on = 1;
                bat.low_until = now + LOW_SHOW_MS;
                bat.low_next = now + LOW_AGAIN_MS;
                ui.redraw = 1;
            }
        } else
            bat.low_on = 0;
    }
    if (bat.low_until && (int32_t)(now - bat.low_until) >= 0) {
        bat.low_until = 0;
        ui.redraw = 1;
    }
    /* 볼륨 팝업: 처음 본 값이 기준, 문턱 넘게 움직이면 뜨고 1.2 초 뒤 사라진다(떠 있는 동안은 1 % 움직임도 따라간다) */
    if (!vol.init) {
        vol.init = 1;
        vol.base = pot;
        vol.pct = vol_pct(pot);
    }
    d = pot > vol.base ? pot - vol.base : vol.base - pot;
    if (d >= (vol.on ? VOL_TH_ON : VOL_TH)) {
        int p = vol_pct(pot);
        vol.base = pot;
        vol.until = now + VOL_MS;
        if (!vol.on || p != vol.pct) {
            vol.on = 1;
            vol.pct = p;
            vol.dirty = 1;
        }
    }
    if (vol.on && (int32_t)(now - vol.until) >= 0) {
        vol.on = vol.dirty = 0;
        ui.redraw = 1;
    } else if (vol.dirty && (int32_t)(now - vol.drawn) >= POP_DRAW_MS) {
        vol.dirty = 0;
        vol.drawn = now;
        ui.redraw = 1;
    }
}

static uint32_t tx_len(const char *s)
{
    uint32_t n = 0;
    while (s[n])
        n++;
    return n;
}

static void draw_status(void)
{
    int f = cur_font();
    uint16_t col = bt_view.warn ? COL_BAD : bt_view.icon == PW_ICON_BOLT ? COL_OK : COL_DIM;
    int32_t x = 232;
    if (bt_view.text[0]) {
        x -= tt_width(f, bt_view.text, tx_len(bt_view.text));
        ui_text(x, 4, f, bt_view.text, col);
        x -= 2;
    }
    if (bt_view.icon == PW_ICON_BOLT) {                          /* 번개 */
        x -= 6;
        cv_rect(x + 3, 8, 3, 6, COL_OK);
        cv_rect(x + 1, 13, 5, 2, COL_OK);
        cv_rect(x, 14, 3, 6, COL_OK);
    } else if (bt_view.icon == PW_ICON_PLUG) {                   /* 플러그 */
        x -= 8;
        cv_rect(x + 1, 6, 2, 5, COL_DIM);
        cv_rect(x + 5, 6, 2, 5, COL_DIM);
        cv_rect(x, 11, 8, 6, COL_DIM);
        cv_rect(x + 3, 17, 2, 3, COL_DIM);
    }
}

static void draw_popup(void)
{
    int f = cur_font();
    char b[24];
    uint32_t n = 0;
    const char *w;
    int32_t tx = 26, bx = 156, bw = 56;
    if (!vol.on)
        return;
    for (w = str(S_N_VOLUME); *w && n < 14;)
        b[n++] = *w++;
    b[n++] = ' ';
    int_text(vol.pct, b + n);
    while (b[n])
        n++;
    b[n++] = '%';
    b[n] = 0;
    cv_rect(16, 0, 208, 27, COL_ACC);
    cv_rect(18, 2, 204, 23, COL_PANEL);
    ui_text(tx, 3, f, b, COL_TXT);
    cv_rect(bx - 1, 9, bw + 2, 10, COL_LINE);
    cv_rect(bx, 10, bw, 8, COL_BG);
    cv_rect(bx, 10, bw * vol.pct / 100, 8, COL_ACC);
}

static void draw_lowbat(void)
{
    int f = cur_font();
    if (!bat.low_until || ui.toast)
        return;
    cv_rect(6, 186, 228, 52, COL_BAD);
    cv_rect(8, 188, 224, 48, COL_PANEL);
    ui_para(14, 192, f, str(S_P_LOWBAT), 212, 2, COL_TXT);
}
