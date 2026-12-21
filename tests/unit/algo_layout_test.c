/* SPDX-License-Identifier: MPL-2.0 */
/* 알고리즘 도표 시험: 32개 알고리즘 모두, 수업 그림 크기와 자유 연주 그림 크기(고른 상자 테두리 포함)에서
 * 상자끼리 겹치지 않고, 숫자 글자가 상자 안에 들어가며, 그림 칸 밖으로 나가지 않는다. */
#include <stdlib.h>
#include "t.h"
#include "tt_strings.h"
#include "algo_layout.c"

typedef struct { int x0, y0, x1, y1; } rect_t;     /* [x0,x1) x [y0,y1) */
static int hit(rect_t a, rect_t b) { return a.x0 < b.x1 && b.x0 < a.x1 && a.y0 < b.y1 && b.y0 < a.y1; }

/* margin: 고른 상자의 테두리가 사방으로 나오는 칸(수업 0, 자유 연주 2) */
static void check_size(const char *name, int margin, int *max_rows)
{
    int algo, font, bad = 0;
    for (algo = 0; algo < 32; algo++) {
        algo_box_t b;
        int i, j;
        algo_layout(algo, &b);
        if (b.rows > *max_rows)
            *max_rows = b.rows;
        for (i = 0; i < 6; i++) {
            rect_t r = {b.x[i] - ALGO_BW / 2, b.y[i], b.x[i] + ALGO_BW / 2, b.y[i] + b.h};
            /* 화면 좌표로: 그림 칸은 x 8.., y 34..(머리줄 26 아래), 소리 나가는 줄 아래의 가로선은 y 104 */
            if (r.x0 - margin + 8 < 8 - 8 || r.x1 + margin + 8 > 240 - 4 || r.y0 - margin + 34 < 28 || r.y1 + margin + 34 > 104) {
                printf("그림 칸 밖: %s 알고리즘 %d 오퍼레이터 %d\n", name, algo + 1, i + 1);
                bad++;
            }
            for (j = i + 1; j < 6; j++) {          /* 어느 상자가 골라져도(테두리 margin) 다른 상자와 안 닿는다 */
                rect_t s = {b.x[j] - ALGO_BW / 2, b.y[j], b.x[j] + ALGO_BW / 2, b.y[j] + b.h};
                rect_t ri = {r.x0 - margin, r.y0 - margin, r.x1 + margin, r.y1 + margin};
                rect_t sj = {s.x0 - margin, s.y0 - margin, s.x1 + margin, s.y1 + margin};
                if (hit(r, s) || hit(ri, s) || hit(r, sj)) {
                    printf("상자가 겹침: %s 알고리즘 %d 오퍼레이터 %d·%d\n", name, algo + 1, i + 1, j + 1);
                    bad++;
                }
            }
            for (font = 0; font < TT_NFONT; font++) {   /* 숫자 1..6 이 상자 안에 들어간다(고른 글꼴마다) */
                int d, ty = algo_digit_y(font, b.y[i], b.h);
                for (d = '1'; d <= '6'; d++) {
                    const tt_glyph_t *g = tt_find(font, (uint32_t)d);
                    int top = ty + g->yoff, bot = top + g->h;
                    int left = b.x[i] - tt_adv(font, (uint32_t)d) / 2 + g->xoff, right = left + g->w;
                    if (top < b.y[i] + 1 || bot > b.y[i] + b.h - 1 || left < r.x0 || right > r.x1) {
                        printf("숫자가 상자 밖: %s 알고리즘 %d 글꼴 %d 숫자 %c\n", name, algo + 1, font, d);
                        bad++;
                    }
                }
            }
        }
    }
    CHECK_EQ(bad, 0);
}

int main(void)
{
    int rows = 0;
    check_size("수업", 0, &rows);
    check_size("자유 연주", 2, &rows);
    printf("알고리즘 32개 × (수업·자유 연주) 상자 배치 검사, 가장 높은 쌓기 %d줄\n", rows);
    CHECK(rows <= 4);       /* 5줄 이상 쌓이는 알고리즘은 없다(상자 높이 12 미만이 되면 안 된다) */
    return t_done("algo_layout_test");
}
