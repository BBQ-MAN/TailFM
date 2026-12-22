/* SPDX-License-Identifier: MPL-2.0 */
/* 설정과 진도의 저장 형식(D21·D54). app.c 가 lesson.c 뒤에서 포함하고, 단위 시험(settings_test)도 포함한다.
 * 진도 비트의 자리는 단계의 고정 번호(L_SLOT, content/lessons/slots.txt)라서 수업을 고쳐도 밀리지 않는다. */
#define SET_MAGIC 0x54464D31u            /* "TFM1" */
#define SET_VER 4
#define LANG_NONE 0xFFu
typedef struct {
    uint32_t magic;
    uint8_t lang;                        /* 0..TT_NLANG-1, 아직 안 골랐으면 LANG_NONE */
    uint8_t ver;
    uint8_t best;                        /* 소리 맞히기 최고 점수 */
    uint8_t bt;                          /* 블루투스: bit0 = 꺼 둠(0 이면 켜짐, 기본), bit1 = 처음 안내를 봤음 */
    uint8_t done[32];                    /* 푼 수업 단계(비트). 자리 = 단계의 고정 번호(ver 3 까지는 단계의 순서 번호였다) */
    uint8_t skip[32];                    /* 풀지 않고 넘긴 해 보기(비트). 나중에 풀면 푼 것이 우선(D15) */
} settings_t;
static settings_t set;
_Static_assert(sizeof(settings_t) == 72, "저장 형식이 바뀌면 옛 진도가 지워진다(D21): ver 을 올리고 옮겨 읽는 길을 일부러 만들 것");

static void settings_defaults_of(settings_t *s)
{
    uint32_t i;
    s->magic = SET_MAGIC;
    s->lang = LANG_NONE;
    s->ver = SET_VER;
    s->best = s->bt = 0;
    for (i = 0; i < sizeof s->done; i++)
        s->done[i] = s->skip[i] = 0;
}
static void settings_defaults(void) { settings_defaults_of(&set); }

/* 저장된 덩어리를 지금 형식으로 옮겨 읽는다. 읽을 수 없으면 기본값으로 시작하고 0 을 돌려준다.
 * ver 2: 둘러보기(0단원)가 맨 앞에 들어오기 전 순서 → 그만큼 뒤로 민다. ver 3: 순서 번호 = 고정 번호(slots.txt 를 지금 순서로 처음 만들었다)라 그대로. */
static int settings_adopt(settings_t *s, int n)
{
    if (n != (int)sizeof *s || s->magic != SET_MAGIC || (s->lang != LANG_NONE && s->lang >= TT_NLANG) || s->bt > 3u ||
        s->ver < 2 || s->ver > SET_VER) {
        settings_defaults_of(s);
        return 0;
    }
    if (s->ver == 2) {
        int shift = L_UNITS[0].n, i;
        uint8_t nd[32] = {0}, ns[32] = {0};
        for (i = 0; i + shift < 256; i++) {
            nd[(i + shift) >> 3] |= (uint8_t)(((s->done[i >> 3] >> (i & 7)) & 1u) << ((i + shift) & 7));
            ns[(i + shift) >> 3] |= (uint8_t)(((s->skip[i >> 3] >> (i & 7)) & 1u) << ((i + shift) & 7));
        }
        for (i = 0; i < 32; i++) {
            s->done[i] = nd[i];
            s->skip[i] = ns[i];
        }
    }
    s->ver = SET_VER;
    return 1;
}

static void settings_load(void)
{
    int n = plat_store_load(OBJ_SETTINGS, &set, sizeof set);
    settings_adopt(&set, n);
}

static int settings_save(void) { return plat_store_save(OBJ_SETTINGS, &set, sizeof set); }
