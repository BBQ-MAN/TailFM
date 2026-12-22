/* SPDX-License-Identifier: MPL-2.0 */
/* 설정·진도 저장 형식 시험(D21·D54): 단계의 고정 번호, 옛 형식 옮겨 읽기, 깨진 데이터는 기본값. */
#include <stdlib.h>
#include <string.h>
#include "t.h"
#include "../../app/lesson/lesson.c"
#define OBJ_SETTINGS 0
static void *stash;
static int plat_store_load(int obj, void *dst, unsigned max) { (void)obj; (void)max; memcpy(dst, stash, 72); return 72; }
static int plat_store_save(int obj, const void *src, unsigned n) { (void)obj; (void)n; memcpy(stash, src, 72); return 0; }
#include "../../app/settings.c"

static void touch_tables(void)
{
    (void)TT_LANG_CODE; (void)TT_LANG_NAME; (void)TT_LANG_ASCII; (void)TT_LANG_FONT;
    (void)TT_LIMIT; (void)TT_KEY; (void)TT_STR;
}

static int bit_of(const uint8_t *b, int k) { return (b[k >> 3] >> (k & 7)) & 1; }
static void set_bit(uint8_t *b, int k) { b[k >> 3] |= (uint8_t)(1u << (k & 7)); }

static void test_slots(void)
{
    static uint8_t seen[256];
    int u, s, n = 0;
    for (u = 0; u < lesson_nunit(); u++)
        for (s = 0; s < lesson_unit(u)->n; s++) {
            int k = lesson_step_slot(u, s);
            CHECK(k >= 0 && k < 256);
            CHECK(!seen[k]);                               /* 같은 자리를 두 단계가 쓰지 않는다 */
            seen[k] = 1;
            n++;
        }
    CHECK_EQ(n, L_NSTEP);
}

/* 한 단계를 풀면 그 단계의 자리(슬롯)에만 비트가 서고, 단원 판정이 그 자리를 본다 */
static void test_unit_bits(void)
{
    uint8_t done[32] = {0}, skip[32] = {0};
    int u = lesson_nunit() - 1, s;
    for (s = 0; s < lesson_unit(u)->n; s++) {
        CHECK(!lesson_unit_complete(done, u));
        set_bit(done, lesson_step_slot(u, s));
    }
    CHECK(lesson_unit_complete(done, u));
    CHECK(lesson_unit_handled(done, skip, u));
    CHECK(!lesson_unit_complete(done, 0));                 /* 다른 단원은 그대로 */
}

/* 옛 형식: ver 3 은 그대로, ver 2 는 0단원 길이만큼 뒤로, 설정 값(언어·점수·블루투스)은 보존 */
static void test_migrate(void)
{
    settings_t s;
    int i, shift = L_UNITS[0].n;
    memset(&s, 0, sizeof s);
    s.magic = SET_MAGIC; s.lang = 1; s.ver = 3; s.best = 77; s.bt = 2;
    set_bit(s.done, 0); set_bit(s.done, 5); set_bit(s.done, 141); set_bit(s.skip, 7);
    CHECK_EQ(settings_adopt(&s, sizeof s), 1);
    CHECK_EQ(s.ver, SET_VER);
    CHECK(s.lang == 1 && s.best == 77 && s.bt == 2);
    for (i = 0; i < 256; i++) {
        CHECK_EQ(bit_of(s.done, i), i == 0 || i == 5 || i == 141);
        CHECK_EQ(bit_of(s.skip, i), i == 7);
    }
    memset(&s, 0, sizeof s);
    s.magic = SET_MAGIC; s.lang = 0; s.ver = 2; s.best = 9;
    set_bit(s.done, 0); set_bit(s.done, 12); set_bit(s.skip, 3);
    CHECK_EQ(settings_adopt(&s, sizeof s), 1);
    CHECK_EQ(s.ver, SET_VER);
    for (i = 0; i < 256; i++) {
        CHECK_EQ(bit_of(s.done, i), i == shift || i == 12 + shift);
        CHECK_EQ(bit_of(s.skip, i), i == 3 + shift);
    }
    CHECK_EQ(s.best, 9);
    CHECK_EQ(settings_adopt(&s, sizeof s), 1);             /* 지금 형식은 그대로 읽는다(두 번 읽어도 같다) */
    CHECK_EQ(bit_of(s.done, shift), 1);
}

/* 깨진 저장 데이터: 기본값으로 시작하고 진도는 비어 있다 */
static void test_corrupt(void)
{
    settings_t s, d;
    int i, tries = 0;
    settings_defaults_of(&d);
    for (i = 0; i < 8; i++) {
        memset(&s, 0xA5, sizeof s);                        /* 쓰레기 */
        s.magic = SET_MAGIC;
        s.ver = SET_VER;
        s.lang = 0; s.bt = 0;
        switch (i) {
        case 0: s.magic ^= 1u; break;                      /* 이름표가 다르다 */
        case 1: s.ver = 1; break;                          /* 알 수 없는 옛 버전 */
        case 2: s.ver = SET_VER + 1; break;                /* 더 새로운 버전(되돌린 펌웨어) */
        case 3: s.lang = 9; break;
        case 4: s.bt = 4; break;
        case 5: memset(&s, 0xFF, sizeof s); break;         /* 지워진 플래시 */
        case 6: memset(&s, 0, sizeof s); break;
        default: break;
        }
        if (i == 7) {                                      /* 크기가 다르다(옛 1회차 40 B 형식) */
            CHECK_EQ(settings_adopt(&s, 40), 0);
        } else {
            CHECK_EQ(settings_adopt(&s, sizeof s), 0);
        }
        CHECK(!memcmp(&s, &d, sizeof s));
        tries++;
    }
    CHECK_EQ(tries, 8);
}

/* 저장 → 읽기 한 바퀴(저장소 대역) */
static void test_roundtrip(void)
{
    settings_t store;
    stash = &store;
    settings_defaults();
    set.lang = 2; set.best = 40;
    set_bit(set.done, lesson_step_slot(1, 0));
    CHECK_EQ(settings_save(), 0);
    memset(&set, 0xFF, sizeof set);
    settings_load();
    CHECK(set.lang == 2 && set.best == 40 && set.ver == SET_VER);
    CHECK(bit_of(set.done, lesson_step_slot(1, 0)));
    CHECK(!bit_of(set.done, lesson_step_slot(1, 1)));
}

int main(void)
{
    touch_tables();
    test_slots();
    test_unit_bits();
    test_migrate();
    test_corrupt();
    test_roundtrip();
    return t_done("settings_test");
}
