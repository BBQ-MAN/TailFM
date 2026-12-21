/* SPDX-License-Identifier: MPL-2.0 */
#include "tt_text.h"

uint32_t tt_next(const char **p)
{
    const uint8_t *s = (const uint8_t *)*p;
    uint32_t c = s[0];
    if (c == 0)
        return 0;
    if (c < 0x80u) {
        *p += 1;
        return c;
    }
    if ((c & 0xE0u) == 0xC0u && (s[1] & 0xC0u) == 0x80u) {
        *p += 2;
        return ((c & 0x1Fu) << 6) | (s[1] & 0x3Fu);
    }
    if ((c & 0xF0u) == 0xE0u && (s[1] & 0xC0u) == 0x80u && (s[2] & 0xC0u) == 0x80u) {
        *p += 3;
        return ((c & 0x0Fu) << 12) | ((s[1] & 0x3Fu) << 6) | (s[2] & 0x3Fu);
    }
    *p += 1;                                   /* 잘못된 바이트나 BMP 밖의 글자: '?' */
    return '?';
}

const tt_glyph_t *tt_find(int font, uint32_t cp)
{
    const tt_font_t *f = &TT_FONTS[font];
    uint32_t lo = 0, hi = f->n;
    while (lo < hi) {                          /* 표는 코드포인트 순서 */
        uint32_t mid = (lo + hi) / 2u;
        if (f->g[mid].cp == cp)
            return &f->g[mid];
        if (f->g[mid].cp < cp)
            lo = mid + 1u;
        else
            hi = mid;
    }
    return 0;
}

int tt_adv(int font, uint32_t cp)
{
    const tt_glyph_t *g = tt_find(font, cp);
    if (!g)
        g = tt_find(font, '?');
    return g ? g->adv : 0;
}

int tt_width(int font, const char *s, uint32_t len)
{
    const char *e = s + len;
    int w = 0;
    while (s < e)
        w += tt_adv(font, tt_next(&s));
    return w;
}

int tt_missing(int font, const char *s)
{
    int n = 0;
    uint32_t c;
    while ((c = tt_next(&s)) != 0)
        if (c != '\n' && !tt_find(font, c))
            n++;
    return n;
}

/* 한글은 띄어쓰기로만 나눈다. 가나·한자·전각 기호는 글자 사이에서 나눌 수 있다. */
static int is_cjk(uint32_t c) { return (c >= 0x3000u && c <= 0x9FFFu) || (c >= 0xFF00u && c <= 0xFFEFu); }
static int no_start(uint32_t c)        /* 줄 머리에 오면 안 되는 글자 */
{
    static const uint16_t T[] = {0x3001, 0x3002, 0xFF0C, 0xFF0E, 0xFF09, 0x300D, 0x300F, 0x3011, 0x30FC, 0x30FB,
                                 0xFF01, 0xFF1F, 0xFF1A, 0xFF1B, 0x3041, 0x3043, 0x3045, 0x3047, 0x3049, 0x3063,
                                 0x3083, 0x3085, 0x3087, 0x30A1, 0x30A3, 0x30A5, 0x30A7, 0x30A9, 0x30C3, 0x30E3,
                                 0x30E5, 0x30E7};
    uint32_t i;
    for (i = 0; i < sizeof T / sizeof T[0]; i++)
        if (T[i] == c)
            return 1;
    return 0;
}
static int no_end(uint32_t c) { return c == 0x300Cu || c == 0x300Eu || c == 0x3010u || c == 0xFF08u; }

int tt_wrap(int font, const char *s, int maxw, int maxlines, tt_line_t *out)
{
    const char *line = s, *p = s;
    const char *brk = 0;                       /* 줄을 나눌 수 있는 곳(그 글자 앞) */
    int w = 0, n = 0;                          /* w: 줄의 지금까지 폭(끝 공백 포함) */
    uint32_t prev = 0;
    int guard = 4000;

#define EMIT(end)                                                              \
    do {                                                                       \
        if (n < maxlines) {                                                    \
            const char *e_ = (end);                                            \
            while (e_ > line && e_[-1] == ' ')                                 \
                e_--;                                                          \
            out[n].s = line;                                                   \
            out[n].len = (uint16_t)(e_ - line);                                \
            out[n].w = (uint16_t)tt_width(font, line, (uint32_t)(e_ - line));  \
        }                                                                      \
        n++;                                                                   \
    } while (0)

    while (guard-- > 0) {
        const char *at = p;
        uint32_t c = tt_next(&p);
        int a;
        if (c == 0)
            break;
        if (c == '\n') {
            EMIT(at);
            line = p;
            w = 0;
            brk = 0;
            prev = 0;
            continue;
        }
        if (c == ' ' && w == 0 && at == line) {   /* 줄 머리의 공백은 버린다 */
            line = p;
            continue;
        }
        a = tt_adv(font, c);
        if (prev && (prev == ' ' || ((is_cjk(prev) || is_cjk(c)) && !no_start(c) && !no_end(prev)))) {
            brk = at;                          /* prev 와 c 사이는 나눌 수 있다 */
        }
        if (c != ' ' && w + a > maxw && at > line) {
            if (brk && brk > line) {           /* 마지막으로 나눌 수 있던 곳에서 */
                EMIT(brk);
                line = brk;
                w = tt_width(font, line, (uint32_t)(at - line));
            } else {                           /* 한 낱말이 한 줄보다 길면 글자 사이에서 */
                EMIT(at);
                line = at;
                w = 0;
            }
            while (*line == ' ' && line < at)  /* 새 줄 머리의 공백은 버린다 */
                w -= tt_adv(font, ' '), line++;
            brk = 0;
        }
        w += a;
        prev = c;
    }
    if (p > line || n == 0)
        EMIT(p);
#undef EMIT
    return n;
}
