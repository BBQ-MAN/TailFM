/* SPDX-License-Identifier: MPL-2.0 */
/* 글자 처리 시험: UTF-8, 줄바꿈, 모든 언어의 모든 문자열이 글리프를 갖고 칸 안에 들어가는지. */
#include <string.h>
#include "t.h"
#include "tt_text.h"
#include "tt_strings.h"

static int find_lang(const char *code)
{
    int i;
    for (i = 0; i < TT_NLANG; i++)
        if (!strcmp(TT_LANG_CODE[i], code))
            return i;
    return -1;
}

static void test_utf8(void)
{
    const char *s = "A한\xFF";
    CHECK_EQ(tt_next(&s), 'A');
    CHECK_EQ(tt_next(&s), 0xD55Cu);
    CHECK_EQ(tt_next(&s), '?');
    CHECK_EQ(tt_next(&s), 0);
}

static void test_wrap_basic(void)
{
    tt_line_t ln[8];
    int kr = TT_LANG_FONT[find_lang("ko")], n;
    int wsp = tt_adv(kr, ' '), wt = tt_width(kr, "Tail", 4), wf = tt_width(kr, "FM", 2);
    /* 한 줄에 들어가면 한 줄 */
    n = tt_wrap(kr, "Tail FM", 1000, 8, ln);
    CHECK_EQ(n, 1);
    CHECK_EQ(ln[0].len, 7);
    CHECK_EQ(ln[0].w, wt + wsp + wf);
    /* 공백에서 나뉘고, 줄 끝 공백은 폭에 넣지 않는다 */
    n = tt_wrap(kr, "Tail FM", wt + wsp + wf - 1, 8, ln);
    CHECK_EQ(n, 2);
    CHECK_EQ(ln[0].len, 4);
    CHECK_EQ(ln[0].w, wt);
    CHECK_EQ(ln[1].len, 2);
    CHECK(ln[1].s[0] == 'F');
    /* 강제 줄바꿈 */
    n = tt_wrap(kr, "Tail\nFM", 1000, 8, ln);
    CHECK_EQ(n, 2);
    CHECK_EQ(ln[1].w, wf);
    /* 한 낱말이 한 줄보다 길면 글자 사이에서 나눈다 */
    n = tt_wrap(kr, "TailFM", wt, 8, ln);
    CHECK(n >= 2);
    CHECK(ln[0].w <= wt);
    /* 필요한 줄 수는 maxlines 를 넘어도 알려 준다 */
    n = tt_wrap(kr, "Tail FM Tail FM Tail FM", wt, 2, ln);
    CHECK(n > 2);
    /* 한글은 띄어쓰기에서만 나눈다(어절 안은 그대로) */
    n = tt_wrap(kr, "배우기 자유", tt_width(kr, "배우기", 9), 8, ln);
    CHECK_EQ(n, 2);
    CHECK_EQ(ln[0].len, 9);
}

static void test_wrap_ja(void)
{
    tt_line_t ln[8];
    int ja = TT_LANG_FONT[find_lang("ja")], n, i;
    const char *s = "この部分はもうすぐできます。";
    const char *body = "この部分はもうすぐできます";
    int w = tt_width(ja, body, (uint32_t)strlen(body));
    n = tt_wrap(ja, s, w, 8, ln);          /* 。 가 줄 머리에 올 자리: 앞 글자와 함께 내려와야 한다 */
    CHECK_EQ(n, 2);
    for (i = 0; i < n; i++) {
        uint32_t c = 0;
        const char *p = ln[i].s;
        c = tt_next(&p);
        CHECK(c != 0x3002u);
        CHECK(ln[i].w <= w);
    }
    CHECK(tt_missing(ja, s) == 0);
}

/* 줄 머리에 오면 안 되는 글자(tt_text.c 의 no_start 와 같은 목록을 시험에서 따로 적어 서로 확인한다) */
static int is_no_start(uint32_t c)
{
    static const uint32_t T[] = {0x3001, 0x3002, 0xFF0C, 0xFF0E, 0xFF09, 0x300D, 0x300F, 0x3011, 0x30FC, 0x30FB, 0xFF01, 0xFF1F,
                                 0xFF1A, 0xFF1B, 0x3041, 0x3043, 0x3045, 0x3047, 0x3049, 0x3063, 0x3083, 0x3085, 0x3087, 0x30A1,
                                 0x30A3, 0x30A5, 0x30A7, 0x30A9, 0x30C3, 0x30E3, 0x30E5, 0x30E7, ',', '.', ')', '!', '?', ':', ';'};
    unsigned i;
    for (i = 0; i < sizeof T / sizeof T[0]; i++)
        if (T[i] == c)
            return 1;
    return 0;
}

static int is_hira(uint32_t c) { return c >= 0x3041u && c <= 0x309Fu; }

/* 표시(TT_BRK)가 있으면 거기서만 나뉜다: 「真ん中の」「中央の」 가 단어 중간에서 갈라지지 않는다 */
static void test_wrap_marks(void)
{
    tt_line_t ln[8];
    int ja = TT_LANG_FONT[find_lang("ja")], n;
    const char *s = "この部分は\x1f""もうすぐ\x1f""できます";
    int w1 = tt_width(ja, s, 15), w2 = tt_width(ja, "もうすぐ", 12), w3 = tt_width(ja, "できます", 12);
    CHECK_EQ(tt_width(ja, s, (uint32_t)strlen(s)), w1 + w2 + w3);      /* 표시는 폭 0 */
    CHECK(tt_missing(ja, s) == 0);
    n = tt_wrap(ja, s, w1 + w2, 8, ln);                  /* 끝 문절이 안 들어간다 -> 문절 경계에서만 나뉜다 */
    CHECK_EQ(n, 2);
    CHECK_EQ(ln[0].w, w1 + w2);
    CHECK_EQ(ln[1].w, w3);
    n = tt_wrap(ja, s, w2 + w3 - 1, 8, ln);
    CHECK_EQ(n, 3);
    CHECK_EQ(ln[0].w, w1);
    CHECK_EQ(ln[1].w, w2);
    n = tt_wrap(ja, s, w1 + w2 + w3, 8, ln);
    CHECK_EQ(n, 1);
}

/* 모든 언어의 모든 문자열: 글리프 100 %, 폭 넘침 0, 줄 수 한도 안 */
static void test_all_strings(void)
{
    int l, k, checked = 0, widest = 0;
    for (l = 0; l < TT_NLANG; l++) {
        int font = TT_LANG_FONT[l];
        CHECK(tt_missing(font, TT_LANG_NAME[l]) == 0);
        for (k = 0; k < TT_NSTR; k++) {
            tt_line_t ln[16];
            int n, i;
            const char *s = TT_STR[l][k];
            if (tt_missing(font, s)) {
                printf("글리프 없음: %s.%s\n", TT_LANG_CODE[l], TT_KEY[k]);
                CHECK(0);
            }
            n = tt_wrap(font, s, TT_LIMIT[k].w, 16, ln);
            if (n > TT_LIMIT[k].lines) {
                printf("줄 수 넘침: %s.%s (%d줄 > %d줄)\n", TT_LANG_CODE[l], TT_KEY[k], n, TT_LIMIT[k].lines);
                CHECK(0);
            }
            for (i = 0; i < n && i < 16; i++) {
                const char *q = ln[i].s;
                uint32_t c0 = tt_next(&q), c1;
                if (i > 0) {
                    if (is_no_start(c0)) {                 /* 줄 머리 금칙 */
                        printf("줄 머리 금칙 글자: %s.%s 줄 %d\n", TT_LANG_CODE[l], TT_KEY[k], i);
                        CHECK(0);
                    }
                    if (c0 == TT_BRK) {                    /* 일본어: 표시(문절 경계)에서 나뉘었다. 표시 뒤의 첫 글자로 다시 본다 */
                        c0 = tt_next(&q);
                        CHECK(!is_no_start(c0));
                        c1 = tt_next(&q);                  /* 첫 문절이 조사 한 글자(예: の)로 끝나면 안 된다 */
                        if (is_hira(c0) && (c1 == TT_BRK || c1 == 0)) {
                            printf("줄 머리 한 글자 문절: %s.%s 줄 %d\n", TT_LANG_CODE[l], TT_KEY[k], i);
                            CHECK(0);
                        }
                    } else {                               /* 그 밖의 줄바꿈은 공백이나 '\n' 뒤에서만(한 낱말이 한 줄보다 긴 경우의 강제 나눔 금지) */
                        char prevc = ln[i].s[-1];
                        if (prevc != ' ' && prevc != '\n') {
                            printf("낱말 중간에서 줄바꿈: %s.%s 줄 %d\n", TT_LANG_CODE[l], TT_KEY[k], i);
                            CHECK(0);
                        }
                    }
                }
                if (ln[i].w > TT_LIMIT[k].w) {
                    printf("폭 넘침: %s.%s 줄 %d (%d px > %d px)\n", TT_LANG_CODE[l], TT_KEY[k], i, ln[i].w, TT_LIMIT[k].w);
                    CHECK(0);
                }
                if (ln[i].w > widest)
                    widest = ln[i].w;
            }
            checked++;
        }
    }
    printf("문자열 %d개(언어 %d × 문장 %d) 검사, 가장 넓은 줄 %d px\n", checked, TT_NLANG, TT_NSTR, widest);
    CHECK(checked == TT_NLANG * TT_NSTR);
}

/* 아래 안내 줄(x=8 에서 그린다)의 실제 그려지는 오른쪽 끝(글자 상자의 삐져나옴 포함)이 화면 폭 안(오른쪽 여백 8)에 드는지.
 * 안내 줄은 ui_footer 로 그리는 h_* 와, 같은 자리에 번갈아 나오는 m_ 안내(잠김·좋아요·다시·듣기)다. */
static int right_edge(int font, const char *s, int x0)
{
    int x = x0, right = x0;
    uint32_t c;
    while ((c = tt_next(&s)) != 0) {
        const tt_glyph_t *g = tt_find(font, c);
        if (g && g->w && x + g->xoff + g->w > right)
            right = x + g->xoff + g->w;
        x += tt_adv(font, c);
    }
    return right > x ? right : x;
}

static void test_footers(void)
{
    int l, k, n = 0;
    for (l = 0; l < TT_NLANG; l++)
        for (k = 0; k < TT_NSTR; k++) {
            const char *key = TT_KEY[k];
            if (key[0] == 'h' || !strcmp(key, "m_locked") || !strcmp(key, "m_good") || !strcmp(key, "m_retry") || !strcmp(key, "m_listen") ||
                !strcmp(key, "m_skip") || !strcmp(key, "m_skipped") || !strcmp(key, "m_list_skip")) {
                int e = right_edge(TT_LANG_FONT[l], TT_STR[l][k], 8);
                if (e > 232) {
                    printf("안내 줄이 화면 오른쪽 여백에 걸림: %s.%s (오른쪽 끝 %d px > 232 px)\n", TT_LANG_CODE[l], key, e);
                    CHECK(0);
                }
                CHECK(tt_wrap(TT_LANG_FONT[l], TT_STR[l][k], 224, 4, (tt_line_t[4]){{0}}) == 1);   /* 한 줄 */
                n++;
            }
        }
    printf("아래 안내 줄 %d개(언어 %d) 오른쪽 끝 검사\n", n, TT_NLANG);
}


/* 상단 줄(D51): 오른쪽 위 배터리 %·볼륨 팝업·저장 권유가 3개 언어에서 넘치지 않는다 */
static void test_status_row(void)
{
    int l, k;
    for (l = 0; l < TT_NLANG; l++) {
        int f = TT_LANG_FONT[l];
        const char *c, *lang = TT_LANG_CODE[l];
        char b[64];
        tt_line_t ln[8];
        for (c = "0123456789%-"; *c; c++)
            if (!tt_find(f, (uint32_t)*c)) { printf("FAIL %s: 글리프 '%c' 없음\n", lang, *c); t_fail++; }
        t_n++;
        /* 배터리: 번개·플러그(8) + 간격(2) + "100%" 가 오른쪽 48 칸(제목은 176 까지) 안에 */
        CHECK(tt_width(f, "100%", 4) + 2 + 8 <= 48);
        CHECK(tt_width(f, "--%", 3) <= 48);
        /* 볼륨 팝업: 글자 칸 124(26 에서 막대 앞 6 칸 전까지) */
        strcpy(b, TT_STR[l][S_N_VOLUME]);
        strcat(b, " 100%");
        if (tt_width(f, b, (uint32_t)strlen(b)) > 124) { printf("FAIL %s: 볼륨 팝업 글 폭 %d > 124\n", lang, tt_width(f, b, (uint32_t)strlen(b))); t_fail++; }
        t_n++;
        /* 저장 권유: 폭 212 에 두 줄 안 */
        CHECK(tt_wrap(f, TT_STR[l][S_P_LOWBAT], 212, 8, ln) <= 2);
        /* 상단 줄: 제목(왼쪽)과 오른쪽 글(HDR_RX 180 에 오른쪽을 맞춘다) 사이에 3 칸 이상. 배터리는 184 부터 */
        {
            struct { const char *key; const char *right; } R[] = {{"t_groove", "BPM 300"}, {"t_gtut", "BPM 300"}, {"t_free", "OCT -2"}};
            for (k = 0; k < 3; k++) {
                int id, tw, rw = tt_width(f, R[k].right, (uint32_t)strlen(R[k].right));
                for (id = 0; id < TT_NSTR && strcmp(TT_KEY[id], R[k].key); id++)
                    ;
                CHECK(id < TT_NSTR);
                tw = tt_width(f, TT_STR[l][id], (uint32_t)strlen(TT_STR[l][id]));
                if (8 + tw + 3 > 180 - rw) { printf("FAIL %s: 제목 %s 폭 %d 와 오른쪽 글 %d 이 부딪힌다\n", lang, R[k].key, tw, rw); t_fail++; }
                t_n++;
            }
            for (k = 0; k < TT_NSTR; k++)
                if (TT_KEY[k][0] == 't')
                    CHECK(8 + tt_width(f, TT_STR[l][k], (uint32_t)strlen(TT_STR[l][k])) + 3 <= 184);   /* 모든 제목은 배터리 자리(184~) 앞에서 끝난다 */
            {
                for (k = 0; k < TT_NSTR && strcmp(TT_KEY[k], "t_chal"); k++)
                    ;
                CHECK(8 + tt_width(f, TT_STR[l][k], (uint32_t)strlen(TT_STR[l][k])) + 3 <= 180 - tt_width(f, "10", 2));   /* 라운드는 숫자만이어도 들어간다 */
            }
        }
    }
}

int main(void)
{
    test_utf8();
    test_wrap_basic();
    test_wrap_ja();
    test_wrap_marks();
    test_all_strings();
    test_footers();
    test_status_row();
    return t_done("text_test");
}
