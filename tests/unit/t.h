/* SPDX-License-Identifier: MPL-2.0 */
/* 아주 작은 단위 테스트 도구 */
#pragma once
#include <stdio.h>
static int t_fail, t_n;
#define CHECK(c) do { t_n++; if (!(c)) { t_fail++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)
#define CHECK_EQ(a, b) do { long long a_ = (long long)(a), b_ = (long long)(b); t_n++; \
    if (a_ != b_) { t_fail++; printf("FAIL %s:%d: %s == %s (%lld vs %lld)\n", __FILE__, __LINE__, #a, #b, a_, b_); } } while (0)
#define CHECK_NEAR(a, b, tol) do { double a_ = (double)(a), b_ = (double)(b); t_n++; \
    if (!(a_ >= b_ - (tol) && a_ <= b_ + (tol))) { t_fail++; \
        printf("FAIL %s:%d: %s ~ %s (%g vs %g, tol %g)\n", __FILE__, __LINE__, #a, #b, a_, b_, (double)(tol)); } } while (0)
static int t_done(const char *name)
{
    printf("%s: 단언 %d개, 실패 %d개\n", name, t_n, t_fail);
    return t_fail ? 1 : 0;
}
