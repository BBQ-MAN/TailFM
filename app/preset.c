/* SPDX-License-Identifier: MPL-2.0 */
/* 음색 통합 목록: 번호 0..11 = 기본 음색(수업용, L_PRESET), 그 뒤 = 라이브러리(LIB_PATCH, 분류 순서), 맨 뒤 USER_N 칸 = 사용자가 저장한 음색.
 * 자유 연주의 음색 고르기·그루브박스의 트랙 음색이 모두 이 번호를 쓴다. app.c 가 lesson_ui.c 앞에서 포함한다. */
#include "library.h"

#define USER_N 16
#define USER_NAME 8
#define USER_MAGIC 0x55535231u                       /* "USR1" */
#define PRESET_N (L_NPRESET + LIB_N + USER_N)
#define NCATS (LIB_NCAT + 1)                         /* 분류 12(기본·피아노 …·드럼) + 사용자 */
#define CAT_USER LIB_NCAT

typedef struct {
    uint8_t used;
    char name[USER_NAME + 1];                        /* A-Z 0-9 - 공백(끝은 0) */
    fm_patch_t p;
} user_slot_t;
typedef struct {
    uint32_t magic;
    user_slot_t s[USER_N];
} user_store_t;
static user_store_t usr;
_Static_assert(sizeof(user_store_t) <= 3840, "사용자 음색 저장 개체가 한 개체 한도(3840 B)를 넘는다");

static void user_load(void)
{
    int i;
    if (plat_store_load(OBJ_USER, &usr, sizeof usr) != (int)sizeof usr || usr.magic != USER_MAGIC) {
        uint8_t *z = (uint8_t *)&usr;
        for (i = 0; i < (int)sizeof usr; i++)
            z[i] = 0;
        usr.magic = USER_MAGIC;
    }
}
static int user_save(void)
{
    int r;
    app_panic();                                    /* 플래시를 쓰는 동안 소리가 멈추므로 먼저 조용히 */
    r = plat_store_save(OBJ_USER, &usr, sizeof usr);
    return r;
}

static const fm_patch_t *unified_patch(int idx)
{
    if (idx < 0)
        idx = 0;
    if (idx < L_NPRESET)
        return &L_PRESET[idx];
    if (idx < L_NPRESET + LIB_N)
        return &LIB_PATCH[idx - L_NPRESET];
    idx -= L_NPRESET + LIB_N;
    if (idx < USER_N && usr.s[idx].used)
        return &usr.s[idx].p;
    return &L_PRESET[0];
}

/* 분류 c 의 번호 범위 [first, first+n) */
static void preset_cat_range(int c, int *first, int *n)
{
    int i, f = -1, k = 0;
    if (c == 0) {
        *first = 0; *n = L_NPRESET;
        return;
    }
    if (c == CAT_USER) {
        *first = L_NPRESET + LIB_N; *n = USER_N;
        return;
    }
    for (i = 0; i < LIB_N; i++)
        if (LIB_CAT[i] == c) {
            if (f < 0)
                f = i;
            k++;
        }
    *first = f < 0 ? L_NPRESET : L_NPRESET + f;
    *n = k;
}

static int preset_cat_of(int idx)
{
    if (idx < L_NPRESET)
        return 0;
    if (idx < L_NPRESET + LIB_N)
        return LIB_CAT[idx - L_NPRESET];
    return CAT_USER;
}

/* 이름: 기본·라이브러리는 문자열 번호, 사용자는 저장한 글자(없으면 USER n). 버퍼 b 에 복사해 돌려준다 */
static const char *preset_name(int idx, char *b)
{
    const char *s;
    int i = 0;
    if (idx < L_NPRESET)
        return str(L_PRESET_NAME[idx]);
    if (idx < L_NPRESET + LIB_N)
        return str(LIB_NAME[idx - L_NPRESET]);
    idx -= L_NPRESET + LIB_N;
    if (idx < USER_N && usr.s[idx].used) {
        for (s = usr.s[idx].name; *s && i < USER_NAME; s++)
            b[i++] = *s;
    } else {
        b[i++] = 'U'; b[i++] = 'S'; b[i++] = 'E'; b[i++] = 'R'; b[i++] = ' ';
        int_text(idx + 1, b + i);
        while (b[i])
            i++;
    }
    b[i] = 0;
    return b;
}

static const char *preset_desc(int idx)           /* 한 줄 설명(라이브러리만), 없으면 0 */
{
    if (idx >= L_NPRESET && idx < L_NPRESET + LIB_N)
        return str(LIB_DESC[idx - L_NPRESET]);
    return 0;
}

static const char *cat_name(int c) { return str(c == CAT_USER ? S_N_CAT_USER : LIB_CAT_NAME[c]); }
