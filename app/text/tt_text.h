/* SPDX-License-Identifier: MPL-2.0 */
/* 글자 처리: UTF-8, 글리프 조회, 폭 계산, 줄바꿈. 플랫폼에 의존하지 않는다(호스트 단위 테스트에서도 쓴다).
 * 글리프 표는 tools/gen_content.py 가 만든 gen/tt_font.h. */
#pragma once
#include <stdint.h>
#include "tt_font.h"

/* 줄바꿈 가능 표시(폭 0, 그리지 않음). 변환기가 일본어 문절 경계에 넣는다. 한글·영어는 공백에서만 나눈다. */
#define TT_BRK 0x1Fu

typedef struct {
    const char *s;     /* 줄의 시작 */
    uint16_t len;      /* 바이트 수(끝의 공백은 뺀다) */
    uint16_t w;        /* 그린 폭(픽셀) */
} tt_line_t;

uint32_t tt_next(const char **p);                                   /* 다음 글자(코드포인트), 잘못된 바이트는 '?' */
const tt_glyph_t *tt_find(int font, uint32_t cp);                   /* 없으면 NULL */
int tt_adv(int font, uint32_t cp);                                  /* 보내는 폭; 없는 글자는 '?' 의 폭 */
int tt_width(int font, const char *s, uint32_t len);                /* 바이트 len 만큼의 폭 */
int tt_missing(int font, const char *s);                            /* 글리프가 없는 글자 수 */
/* s 를 폭 maxw 안에서 줄로 나눈다. 필요한 줄 수를 돌려주고, out 에는 앞의 maxlines 줄만 채운다.
 * 줄바꿈 위치: 공백 뒤, '\n', TT_BRK 표시. 그 밖의 곳은 한 낱말이 한 줄보다 길 때만(줄 머리에 못 오는 글자 앞은 피한다). */
int tt_wrap(int font, const char *s, int maxw, int maxlines, tt_line_t *out);
