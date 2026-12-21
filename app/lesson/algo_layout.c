/* SPDX-License-Identifier: MPL-2.0 */
/* 알고리즘 도표의 상자 배치(순수 계산, 화면 비의존). lesson_ui.c 가 포함해 그리고,
 * tests/unit/algo_layout_test.c 가 32개 알고리즘 모두 상자끼리 겹치지 않는지 단언한다.
 * 좌표는 그림 칸의 왼쪽 위(0,0) 기준이다(가로 0..223, 세로 0..ALGO_H). */
#include "fm_engine.h"
#include "tt_text.h"

#define ALGO_W 224                       /* 그림 칸 폭 */
#define ALGO_H 66                        /* 위 상자 맨 위 ~ 아래 상자 맨 아래 */
#define ALGO_BW 22                       /* 상자 폭 */
#define ALGO_GAP 3                       /* 위아래 상자 사이 최소 빈칸(고른 상자의 테두리가 2칸 나와도 안 닿게) */

typedef struct {
    int16_t x[6], y[6];                  /* 상자 가운데 x, 맨 위 y */
    uint8_t rows, h;                     /* 줄 수, 상자 높이 */
} algo_box_t;

static void algo_layout(int algo, algo_box_t *o)
{
    int h[6] = {0}, row[6], cnt[6] = {0}, idx[6] = {0}, i, t, pass, rows = 1, bh, pitch;
    for (pass = 0; pass < 6; pass++)
        for (i = 0; i < 6; i++)
            for (t = 0; t < 6; t++)
                if ((fm_alg_sources(algo, t) >> i & 1) && h[i] < h[t] + 1)
                    h[i] = h[t] + 1;
    for (i = 0; i < 6; i++) {
        row[i] = h[i];
        if (row[i] + 1 > rows)
            rows = row[i] + 1;
        cnt[row[i]]++;
    }
    /* 숫자 글자(높이 10)가 상자 안에 들어가고 줄 사이에 ALGO_GAP 이 남는 가장 큰 높이 */
    bh = 16;
    while (rows > 1 && bh > 12 && (ALGO_H - bh) / (rows - 1) < bh + ALGO_GAP)
        bh--;
    pitch = rows > 1 ? (ALGO_H - bh) / (rows - 1) : 0;
    if (pitch > 28)
        pitch = 28;
    o->rows = (uint8_t)rows;
    o->h = (uint8_t)bh;
    for (i = 0; i < 6; i++)               /* 높이: 변조하는 줄이 위, 소리로 나가는 줄이 아래 */
        o->y[i] = (int16_t)(rows > 1 ? (rows - 1 - row[i]) * pitch : 24);
    for (t = 0; t < rows; t++) {          /* 가로: 맨 아래 줄은 고르게, 위 줄은 자기가 흔드는 오퍼레이터 위에(형제끼리는 나란히) */
        for (i = 0; i < 6; i++) {
            int tgt = -1, k, sib = 0, n = 0;
            if (row[i] != t)
                continue;
            if (t == 0) {
                o->x[i] = (int16_t)((idx[0] * 2 + 1) * ALGO_W / (cnt[0] * 2));
                idx[0]++;
                continue;
            }
            for (k = 0; k < 6 && tgt < 0; k++)
                if (fm_alg_sources(algo, k) >> i & 1)
                    tgt = k;
            for (k = 0; k < 6; k++)
                if (row[k] == t && (fm_alg_sources(algo, tgt) >> k & 1)) {
                    if (k < i)
                        sib++;
                    n++;
                }
            o->x[i] = (int16_t)(o->x[tgt] + (sib * 2 - (n - 1)) * 14);
        }
    }
}

/* 숫자 글자를 상자 세로 가운데에 놓는 글줄 맨 위 y(글자 높이·위치는 글꼴이 정한다) */
static int algo_digit_y(int font, int by, int bh)
{
    const tt_glyph_t *g = tt_find(font, '1');
    return g ? by + (bh - g->h) / 2 - g->yoff : by;
}
