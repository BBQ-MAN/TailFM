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

int main(void)
{
    test_utf8();
    test_wrap_basic();
    test_wrap_ja();
    test_all_strings();
    return t_done("text_test");
}
