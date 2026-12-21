/* SPDX-License-Identifier: MPL-2.0 */
/* 화면 그리기 도구: 글자(2비트 글리프 혼합), 문단, 목록. 플랫폼의 gfx.c(cv_*)가 먼저 포함되어 있어야 한다. */
#include "tt_text.h"

/* ---- 색 ---- */
#define COL_BG RGB(10, 12, 20)
#define COL_TXT RGB(236, 238, 246)
#define COL_DIM RGB(128, 136, 156)
#define COL_LINE RGB(48, 54, 72)
#define COL_ACC RGB(255, 176, 64)       /* 꼬리 주황: 제목·선택 */
#define COL_ACC_DK RGB(88, 58, 14)
#define COL_OK RGB(96, 222, 144)
#define COL_BAD RGB(255, 110, 96)
#define COL_BLUE RGB(96, 170, 255)
#define COL_GHOST RGB(38, 66, 108)       /* 스펙트럼의 잔상(봉우리 유지) */
#define COL_PANEL RGB(22, 26, 40)

#define SCR_W 240
#define HDR_RX 180                      /* 상단 줄의 오른쪽 글자 끝(그 오른쪽은 배터리 표시 자리) */
#define LINE_PITCH (TT_LINE_H + 4)

/* ---- 시험용: 지금 화면에 그린 글을 모아 둔다(호스트 시뮬레이터만) ---- */
#ifdef PLAT_HOST
static char scr_log[4096];
static uint32_t scr_n;
static uint8_t scr_muted;                      /* 그림 띠만 다시 그릴 때는 글을 또 적지 않는다 */
static void scr_reset(void) { scr_n = 0; scr_log[0] = 0; }
static void scr_mute(int on) { scr_muted = (uint8_t)on; }
static void scr_add(const char *s, uint32_t len)
{
    uint32_t i;
    if (scr_muted || scr_n + len + 2u >= sizeof scr_log)
        return;
    for (i = 0; i < len; i++)
        if ((uint8_t)s[i] != TT_BRK)           /* 줄바꿈 표시는 시험 기록에서 뺀다 */
            scr_log[scr_n++] = s[i];
    scr_log[scr_n++] = '\n';
    scr_log[scr_n] = 0;
}
#else
static void scr_reset(void) {}
static void scr_mute(int on) { (void)on; }
static void scr_add(const char *s, uint32_t len) { (void)s; (void)len; }
#endif

static void px_over(int32_t x, int32_t y, uint16_t c, uint32_t a)   /* 투명도 a(1..3, 3 = 불투명) 로 겹친다 */
{
    uint16_t *p;
    int32_t bg, w, r, g, b, cr, cg, cb;
    if ((uint32_t)x >= cv_w || (uint32_t)y >= cv_h)
        return;
    p = &cv_px[(uint32_t)y * cv_w + (uint32_t)x];
    if (a >= 3u) {
        *p = swap16(c);
        return;
    }
    bg = swap16(*p);
    w = a == 1u ? 90 : 170;
    cr = (c >> 11) & 31, cg = (c >> 5) & 63, cb = c & 31;
    r = ((bg >> 11) & 31) + (((cr - ((bg >> 11) & 31)) * w) >> 8);
    g = ((bg >> 5) & 63) + (((cg - ((bg >> 5) & 63)) * w) >> 8);
    b = (bg & 31) + (((cb - (bg & 31)) * w) >> 8);
    *p = swap16((uint32_t)((r << 11) | (g << 5) | b));
}

static int glyph_draw(int font, uint32_t cp, int32_t x, int32_t y, uint16_t col)   /* 그리고 보내는 폭을 돌려준다 */
{
    const tt_glyph_t *g;
    uint32_t r, c, i;
    const uint8_t *bits;
    if (cp == TT_BRK)
        return 0;                              /* 줄바꿈 표시는 그리지 않는다 */
    g = tt_find(font, cp);
    if (!g)
        g = tt_find(font, '?');
    if (!g)
        return 0;
    bits = TT_FONTS[font].bits + g->off;
    i = 0;
    for (r = 0; r < g->h; r++)
        for (c = 0; c < g->w; c++, i++) {
            uint32_t a = (bits[i >> 2] >> ((i & 3u) * 2u)) & 3u;
            if (a)
                px_over(x + g->xoff + (int32_t)c, y + g->yoff + (int32_t)r, col, a);
        }
    return g->adv;
}

static int32_t text_at(int32_t x, int32_t y, int font, const char *s, uint32_t len, uint16_t col)   /* 끝 x 를 돌려준다 */
{
    const char *e = s + len;
    while (s < e)
        x += glyph_draw(font, tt_next(&s), x, y, col);
    return x;
}

/* 한 줄(길이 -1 = 끝까지). 시험 기록에는 전체 글을 한 번 남긴다 */
static int32_t ui_text(int32_t x, int32_t y, int font, const char *s, uint16_t col)
{
    uint32_t n = 0;
    while (s[n])
        n++;
    scr_add(s, n);
    return text_at(x, y, font, s, n, col);
}

static void ui_text_center(int32_t cx, int32_t y, int font, const char *s, uint16_t col)
{
    uint32_t n = 0;
    while (s[n])
        n++;
    scr_add(s, n);
    text_at(cx - tt_width(font, s, n) / 2, y, font, s, n, col);
}

static void ui_text_right(int32_t rx, int32_t y, int font, const char *s, uint16_t col)
{
    uint32_t n = 0;
    while (s[n])
        n++;
    scr_add(s, n);
    text_at(rx - tt_width(font, s, n), y, font, s, n, col);
}

/* 문단: 폭 maxw 안에서 줄을 나눠 그린다. 그린 줄 수를 돌려준다 */
static int ui_para_p(int32_t x, int32_t y, int font, const char *s, int32_t maxw, int maxlines, uint16_t col, int pitch)
{
    tt_line_t ln[8];
    int n = tt_wrap(font, s, maxw, maxlines > 8 ? 8 : maxlines, ln), i;
    uint32_t len = 0;
    while (s[len])
        len++;
    scr_add(s, len);
    for (i = 0; i < n && i < maxlines && i < 8; i++)
        text_at(x, y + i * pitch, font, ln[i].s, ln[i].len, col);
    return n;
}

static int ui_para(int32_t x, int32_t y, int font, const char *s, int32_t maxw, int maxlines, uint16_t col)
{
    return ui_para_p(x, y, font, s, maxw, maxlines, col, LINE_PITCH);
}

static void ui_header(int font, const char *title)
{
    ui_text(8, 4, font, title, COL_ACC);
    cv_rect(8, 26, SCR_W - 16, 1, COL_LINE);
}

static void ui_footer_c(int font, const char *hint, uint16_t col)
{
    cv_rect(8, 212, SCR_W - 16, 1, COL_LINE);
    ui_text(8, 218, font, hint, col);
}
static void ui_footer(int font, const char *hint) { ui_footer_c(font, hint, COL_DIM); }

/* 목록: 항목마다 한 줄, 고른 항목은 주황 막대 */
static void ui_list_row(int32_t y, int font, const char *s, int on)
{
    if (on)
        cv_rect(8, y, SCR_W - 16, 24, COL_ACC);
    ui_text(16, y + 3, font, s, on ? COL_BG : COL_TXT);
}

/* ---- 건반 그림: 27건반(F3..G5). held = 눌린 건반 비트, mark = 안내할 건반 비트(파란 테두리) ---- */
static void ui_keyboard(int32_t x0, int32_t y0, uint32_t held, uint32_t mark)
{
    static const uint8_t WK[16] = PLAT_WHITE_KEYS, BK[11] = PLAT_BLACK_KEYS;
    static const uint8_t AT[11] = {0, 1, 2, 4, 5, 7, 8, 9, 11, 12, 14};   /* 검은 건반이 붙는 흰 건반 */
    uint32_t i;
    for (i = 0; i < 16u; i++) {
        int32_t x = x0 + (int32_t)i * 14;
        uint16_t c = (held >> WK[i] & 1u) ? COL_ACC : RGB(222, 224, 232);
        cv_rect(x, y0, 13, 40, c);
        if (mark >> WK[i] & 1u) {
            cv_rect(x, y0, 13, 2, COL_BLUE);
            cv_rect(x + 3, y0 + 30, 7, 7, COL_BLUE);
        }
    }
    for (i = 0; i < 11u; i++) {
        int32_t x = x0 + (int32_t)AT[i] * 14 + 9;
        uint16_t c = (held >> BK[i] & 1u) ? COL_ACC : RGB(30, 32, 44);
        cv_rect(x, y0, 9, 24, c);
        if (mark >> BK[i] & 1u) {
            cv_rect(x, y0, 9, 2, COL_BLUE);
            cv_rect(x + 2, y0 + 15, 5, 5, COL_BLUE);
        }
    }
}

static void note_name(int32_t note, char *b)    /* "C#4" */
{
    static const char *const N[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    const char *s = N[note % 12];
    int32_t o = note / 12 - 1;
    uint32_t n = 0;
    while (*s)
        b[n++] = *s++;
    if (o < 0) {
        b[n++] = '-';
        o = -o;
    }
    b[n++] = (char)('0' + o % 10);
    b[n] = 0;
}

static void int_text(int32_t v, char *b)        /* 부호 있는 정수, 채움 없음 */
{
    char t[12];
    int n = 0;
    uint32_t u = (uint32_t)(v < 0 ? -v : v);
    do
        t[n++] = (char)('0' + u % 10u);
    while ((u /= 10u) && n < 11);
    if (v < 0)
        *b++ = '-';
    while (n)
        *b++ = t[--n];
    *b = 0;
}
