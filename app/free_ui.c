/* SPDX-License-Identifier: MPL-2.0 */
/* 자유 연주 편집기(음색 고르기·알고리즘·오퍼레이터 값)와 "소리 맞히기" 도전 화면. app.c 가 lesson_ui.c 뒤에서 포함한다. */
#include "challenge.c"

static struct {
    uint8_t preset, op;                  /* 고른 음색 번호, 편집 중인 오퍼레이터 0..5 */
    uint8_t page;                        /* 0 값(비율·레벨·디튠·피드백)+알고리즘 그림, 1 엔벨로프 속도 R1~R4, 2 엔벨로프 레벨 L1~L4(D17), 3 값+소리 그림(물결·스펙트럼) */
} fr;
static struct {
    fm_patch_t target, mine;
    uint8_t phase;                       /* 0 맞추는 중, 1 결과 */
    uint8_t round, score;
    uint32_t rng;
} ch;

#define CH_NOTE 57                       /* 도전에서 들려주는 음: A3 */

/* ---- 자유 연주 ----
 * 화면(fr.page): 0 값+알고리즘 그림, 1 엔벨로프 속도, 2 엔벨로프 레벨, 3 값+소리 그림, 4·5 연주 설정(GLO), 6 음색 고르기(FX), 7 소리 저장(SAVE) */
enum { PG_VAL, PG_R, PG_L, PG_SCOPE, PG_PLAY_A, PG_PLAY_B, PG_BROWSE, PG_SAVE };
static const char NAME_CH[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-";
#define NAME_NCH ((int)sizeof NAME_CH - 1)
static struct {
    uint8_t slot, pos;                   /* 저장할 칸 0..USER_N-1, 이름 글자 자리 0..7 */
    uint8_t ch[USER_NAME];               /* NAME_CH 안의 번호 */
    uint32_t saved_until;                /* 저장했다는 알림을 보이는 시각(0 이면 없음) */
} sv;

static void free_enter(void)
{
    fr.page = 0;
    seq_cur = &cur_patch;
    audio_set_patch(&cur_patch);
}

static void free_apply_preset(void)
{
    cur_patch = *unified_patch(fr.preset);
    audio_set_patch(&cur_patch);
    ui.redraw = 1;
}

static int wrap_i(int v, int n) { return ((v % n) + n) % n; }

/* 연주 설정이 소리 쪽(아르페지오)에 반영되게: 매 프레임. 자유 연주 밖에서는 아르페지오를 끈다 */
static void perf_sync(void)
{
    arp.mode = pf.amode;
    arp.rate = pf.arate;
    arp.oct = pf.aoct;
    arp.on = (uint8_t)(pf.arp_on && ui.screen == SC_FREE);
}

static void pf_autosave(void)
{
    perf_cfg_t c;
    pf_to_cfg(&c);
    if (!perf_cfg_eq(&c, &pf_seen)) {
        pf_seen = c;
        pf_chg_ms = plat_ms();
    }
    if (perf_cfg_eq(&c, &pf_saved) || plat_ms() - pf_chg_ms < PF_SAVE_MS)
        return;
    if (play.keys || sus_n || pf.hold || grv.running || seq.n)     /* 소리가 나는 동안은 미룬다(쓰는 동안 소리가 멈춘다) */
        return;
    app_panic();
    if (plat_store_save(OBJ_PLAY, &c, sizeof c) == 0)
        pf_saved = c;
    else
        pf_chg_ms = plat_ms();                   /* 실패하면 잠시 뒤 다시 */
}

static void save_open(void)
{
    int i, first = 0, k = 0;
    for (i = 0; i < USER_N; i++)
        if (!usr.s[i].used) {
            first = i;
            break;
        }
    sv.slot = (uint8_t)first;
    sv.pos = 0;
    for (i = 0; i < USER_NAME; i++)
        sv.ch[i] = 0;
    {
        const char *nm = "SOUND";
        for (; nm[k]; k++)
            sv.ch[k] = (uint8_t)(nm[k] - 'A' + 1);
    }
    if (usr.s[sv.slot].used)
        for (i = 0; i < USER_NAME; i++) {
            const char *q = usr.s[sv.slot].name;
            int c;
            sv.ch[i] = 0;
            for (c = 0; c < NAME_NCH; c++)
                if (q[i] && NAME_CH[c] == q[i])
                    sv.ch[i] = (uint8_t)c;
        }
    fr.page = PG_SAVE;
    ui.redraw = 1;
}

static void save_commit(void)
{
    user_slot_t *u = &usr.s[sv.slot];
    int i, n = 0;
    for (i = 0; i < USER_NAME; i++)
        u->name[i] = NAME_CH[sv.ch[i]];
    for (i = USER_NAME - 1; i >= 0 && u->name[i] == ' '; i--)
        ;
    n = i + 1;
    if (n == 0) {
        const char *d = "SOUND";
        for (n = 0; d[n]; n++)
            u->name[n] = d[n];
    }
    u->name[n] = 0;
    u->p = cur_patch;
    u->used = 1;
    user_save();
    gv_patch_gen++;                       /* 그루브박스 트랙이 같은 칸을 쓰고 있으면 새 내용을 읽는다 */
    fr.preset = (uint8_t)(L_NPRESET + LIB_N + sv.slot);
    sv.saved_until = plat_ms() + 2500u;
    fr.page = PG_VAL;
    ui.redraw = 1;
}

static void free_input(uint32_t pressed, int32_t sel_turn, const int32_t *enc)
{
    static const uint8_t KR[4] = {EN_K1, EN_K2, EN_K3, EN_K4};
    int ch_ = 0, d, i;
    if (pressed & (1u << B_FX)) {         /* FX: 음색 고르기 */
        fr.page = fr.page == PG_BROWSE ? PG_VAL : PG_BROWSE;
        ui.redraw = 1;
        pressed &= ~(1u << B_SEL);
    } else if (pressed & (1u << B_GLO)) { /* GLO: 연주 설정 1 → 2 → 닫기 */
        fr.page = fr.page == PG_PLAY_A ? PG_PLAY_B : fr.page == PG_PLAY_B ? PG_VAL : PG_PLAY_A;
        ui.redraw = 1;
        pressed &= ~(1u << B_SEL);
    } else if ((pressed & (1u << B_SAVE)) && fr.page != PG_SAVE) {
        save_open();
        pressed &= ~(1u << B_SEL);
    }
    if ((pressed & (1u << B_EDIT)) && (fr.page == PG_PLAY_A || fr.page == PG_PLAY_B)) {      /* EDIT: 연주 설정을 처음 값으로 */
        pf_reset();
        ui.redraw = 1;
    }
    if (pressed & (1u << B_ARP)) {
        pf.arp_on ^= 1u;
        ui.redraw = 1;
    }
    if (pressed & (1u << B_PLAY)) {       /* PLAY/STOP: 홀드 */
        pf.hold ^= 1u;
        if (!pf.hold)
            sus_release_all();
        ui.redraw = 1;
    }
    if (fr.page == PG_SAVE) {
        if ((d = (int)enc[EN_K1]) != 0) {
            sv.pos = (uint8_t)clamp((int32_t)sv.pos + d, 0, USER_NAME - 1);
            ui.redraw = 1;
        }
        if ((d = (int)enc[EN_K2]) != 0) {
            sv.ch[sv.pos] = (uint8_t)wrap_i(sv.ch[sv.pos] + d, NAME_NCH);
            ui.redraw = 1;
        }
        if ((d = (int)enc[EN_PRESET]) != 0) {
            sv.slot = (uint8_t)wrap_i(sv.slot + d, USER_N);
            ui.redraw = 1;
        }
        if (pressed & (1u << B_SEL))
            save_commit();
        return;
    }
    if (fr.page == PG_PLAY_A || fr.page == PG_PLAY_B) {
        if (fr.page == PG_PLAY_A) {
            pf.transpose = (int8_t)clamp(pf.transpose + (int)enc[EN_K1], -12, 12);
            pf.vcurve = (uint8_t)clamp(pf.vcurve + (int)enc[EN_K2], 0, VC_N - 1);
            pf.scale = (uint8_t)clamp(pf.scale + (int)enc[EN_K3], 0, SCL_N - 1);
            pf.root = (uint8_t)wrap_i(pf.root + (int)enc[EN_K4], 12);
        } else {
            pf.chord = (uint8_t)clamp(pf.chord + (int)enc[EN_K1], 0, PCH_N - 1);
            pf.amode = (uint8_t)clamp(pf.amode + (int)enc[EN_K2], 0, ARP_NMODE - 1);
            pf.arate = (uint8_t)clamp(pf.arate + (int)enc[EN_K3], 0, 7);
            pf.aoct = (uint8_t)clamp(pf.aoct + (int)enc[EN_K4], 1, 4);
        }
        if (enc[EN_K1] | enc[EN_K2] | enc[EN_K3] | enc[EN_K4])
            ui.redraw = 1;
        if (pressed & (1u << B_SEL)) {
            fr.page = PG_VAL;
            ui.redraw = 1;
        }
        return;
    }
    if (fr.page == PG_BROWSE) {
        int c = preset_cat_of(fr.preset), first, n;
        if (sel_turn) {                   /* SELECT: 분류 건너뛰기(음색이 없는 분류는 건너뛴다) */
            int k = c, st = sel_turn > 0 ? 1 : -1, t;
            for (t = 0; t < NCATS; t++) {
                k = clamp(k + st, 0, NCATS - 1);
                preset_cat_range(k, &first, &n);
                if (n > 0 || k == 0 || k == NCATS - 1)
                    break;
            }
            preset_cat_range(k, &first, &n);
            if (n > 0 && k != c) {
                fr.preset = (uint8_t)first;
                free_apply_preset();
            }
        }
        if ((d = (int)enc[EN_PRESET]) != 0) {
            c = preset_cat_of(fr.preset);
            preset_cat_range(c, &first, &n);
            if (n > 0) {
                fr.preset = (uint8_t)(first + wrap_i(fr.preset - first + d, n));
                free_apply_preset();
            }
        }
        if (pressed & (1u << B_SEL)) {
            fr.page = PG_VAL;
            ui.redraw = 1;
        }
        return;
    }
    if (pressed & (1u << B_SEL)) {        /* SEL: 값 → 엔벨로프 속도 → 엔벨로프 레벨 → 소리 그림 → 값 */
        fr.page = (uint8_t)((fr.page + 1) % 4);
        ui.redraw = 1;
    }
    if (sel_turn) {
        int op = clamp((int32_t)fr.op + sel_turn, 0, 5);
        if (op != fr.op) {
            fr.op = (uint8_t)op;
            ui.redraw = 1;
        }
    }
    if ((d = (int)enc[EN_PRESET]) != 0) {
        fr.preset = (uint8_t)wrap_i((int)fr.preset + d, PRESET_N);
        cur_patch = *unified_patch(fr.preset);
        ch_ = 1;
    }
    ch_ |= lesson_param_nudge(&cur_patch, LP_PID(K_ALGO, 0), (int)enc[EN_ALGO]);
    if (fr.page == 0 || fr.page == 3) {
        ch_ |= lesson_param_nudge(&cur_patch, LP_PID(K_RATIO, fr.op), (int)enc[EN_K1]);
        ch_ |= lesson_param_nudge(&cur_patch, LP_PID(K_LEVEL, fr.op), (int)enc[EN_K2]);
        ch_ |= lesson_param_nudge(&cur_patch, LP_PID(K_DETUNE, fr.op), (int)enc[EN_K3]);
        ch_ |= lesson_param_nudge(&cur_patch, LP_PID(K_FB, 0), (int)enc[EN_K4]);
    } else {                              /* 엔벨로프: K1~K4 = R1~R4 또는 L1~L4 */
        for (i = 0; i < 4; i++)
            ch_ |= lesson_param_nudge(&cur_patch, LP_PID((fr.page == 1 ? K_R1 : K_L1) + i, fr.op), (int)enc[KR[i]]);
    }
    if (ch_) {
        audio_set_patch(&cur_patch);
        ui.redraw = 1;
    }
}

static void param_row(int32_t y, int f, const char *tag, const fm_patch_t *pt, int pid, uint16_t col)
{
    char lb[40], vb[12];
    label_text(pid, lb);
    value_text(pt, pid, vb);
    ui_text(ui_text(8, y, f, tag, COL_ACC) + 8, y, f, lb, COL_TXT);
    ui_text_right(232, y, f, vb, col);
}

/* 값 줄: 이름표(KNOB1 …) + 이름 + 오른쪽에 값 */
static void row_text(int32_t y, int f, const char *tag, const char *label, const char *val, uint16_t col)
{
    ui_text(ui_text(8, y, f, tag, COL_ACC) + 8, y, f, label, COL_TXT);
    ui_text_right(232, y, f, val, col);
}

static const char *num_text(int v, char *b, int sign)
{
    int k = 0;
    if (sign && v > 0)
        b[k++] = '+';
    int_text(v, b + k);
    return b;
}

static void draw_play_page(int f)
{
    char v[24];
    int b = fr.page == PG_PLAY_B;
    static const uint16_t VC[4] = {S_N_VC_NORMAL, S_N_VC_SOFT, S_N_VC_HARD, S_N_VC_FIXED};
    static const uint16_t SCN[6] = {S_N_SC_OFF, S_N_SC_MAJOR, S_N_SC_MINOR, S_N_SC_PMAJ, S_N_SC_PMIN, S_N_SC_BLUES};
    static const uint16_t CHN[4] = {S_N_CH_NONE, S_N_CH_MAJOR, S_N_CH_MINOR, S_N_CH_7TH};
    static const uint16_t AMN[4] = {S_N_AM_UP, S_N_AM_DOWN, S_N_AM_UPDOWN, S_N_AM_RANDOM};
    ui_header(f, str(b ? S_T_PLAY_B : S_T_PLAY_A));
    live_draw(f);
    if (!b) {
        row_text(122, f, "KNOB1", str(S_N_PF_TRANS), num_text(pf.transpose, v, 1), COL_TXT);
        row_text(144, f, "KNOB2", str(S_N_PF_VEL), str(VC[pf.vcurve]), COL_TXT);
        row_text(166, f, "KNOB3", str(S_N_PF_SCALE), str(SCN[pf.scale]), COL_TXT);
        {
            char nn[6];
            note_name(60 + pf.root, nn);
            nn[nn[1] == '#' ? 2 : 1] = 0;           /* 옥타브 숫자는 떼고 음 이름만 */
            row_text(188, f, "KNOB4", str(S_N_PF_KEY), nn, pf.scale ? COL_TXT : COL_DIM);
        }
    } else {
        row_text(122, f, "KNOB1", str(S_N_PF_CHORD), str(CHN[pf.chord]), COL_TXT);
        row_text(144, f, "KNOB2", str(S_N_PF_AMODE), str(AMN[pf.amode]), COL_TXT);
        {
            char sp[12];
            int k;
            int_text(ARP_RATE[pf.arate], sp);
            for (k = 0; sp[k]; k++)
                ;
            sp[k++] = '/'; sp[k++] = 's'; sp[k] = 0;
            row_text(166, f, "KNOB3", str(S_N_PF_ARATE), sp, COL_TXT);
        }
        {
            char oc[12];
            int k;
            int_text(pf.aoct, oc);
            for (k = 0; oc[k]; k++)
                ;
            oc[k++] = 'x'; oc[k] = 0;
            row_text(188, f, "KNOB4", str(S_N_PF_AOCT), oc, COL_TXT);
        }
    }
    ui_footer(f, str(S_H_PLAY));
}

static void draw_browse(int f)
{
    char nb[24], ix[16];
    int c = preset_cat_of(fr.preset), first, n, k = 0;
    const char *d, *nm;
    preset_cat_range(c, &first, &n);
    ui_header(f, str(S_T_BROWSE));
    live_draw(f);
    ui_text(8, 112, f, cat_name(c), COL_ACC);
    int_text(fr.preset - first + 1, ix);
    for (; ix[k]; k++)
        ;
    ix[k++] = '/';
    int_text(n, ix + k);
    ui_text_right(232, 112, f, ix, COL_DIM);
    nm = preset_name(fr.preset, nb);
    ui_text(8, 136, f, nm, COL_TXT);
    d = preset_desc(fr.preset);
    if (d)
        ui_para_p(8, 160, f, d, 224, 2, COL_DIM, LPITCH);
    else if (c == CAT_USER && !usr.s[fr.preset - first].used)
        ui_text(8, 160, f, str(S_N_EMPTY), COL_DIM);
    ui_footer(f, str(S_H_BROWSE));
}

static void draw_save(int f)
{
    char sl[16], nm[USER_NAME + 1];
    int i, k = 0, x;
    ui_header(f, str(S_T_SAVE));
    ui_text(8, 36, f, str(S_N_SLOT), COL_DIM);
    int_text(sv.slot + 1, sl);
    ui_text(ui_text(8, 58, f, "PRESETS", COL_ACC) + 8, 58, f, sl, COL_TXT);
    if (usr.s[sv.slot].used)
        ui_text_right(232, 58, f, str(S_N_OVERWRITE), COL_BAD);
    else
        ui_text_right(232, 58, f, str(S_N_EMPTY), COL_DIM);
    ui_text(8, 92, f, str(S_N_NAME), COL_DIM);
    for (i = 0; i < USER_NAME; i++)
        nm[i] = NAME_CH[sv.ch[i]] == ' ' ? '_' : NAME_CH[sv.ch[i]];
    nm[USER_NAME] = 0;
    x = 20;
    for (i = 0; i < USER_NAME; i++) {
        char one[2] = {nm[i], 0};
        ui_text(x + 4, 116, f, one, i == sv.pos ? COL_ACC : COL_TXT);
        if (i == sv.pos)
            cv_rect(x, 140, 22, 2, COL_ACC);
        x += 25;
    }
    (void)k;
    ui_text(ui_text(8, 164, f, "KNOB1", COL_ACC) + 8, 164, f, str(S_N_POS), COL_TXT);
    ui_text(ui_text(8, 186, f, "KNOB2", COL_ACC) + 8, 186, f, str(S_N_CHAR), COL_TXT);
    ui_footer(f, str(S_H_SAVE));
}

static void draw_free(void)
{
    int f = cur_font();
    char t[16], o[8], a[16], nb[24];
    if (fr.page == PG_PLAY_A || fr.page == PG_PLAY_B) {
        draw_play_page(f);
        return;
    }
    if (fr.page == PG_BROWSE) {
        draw_browse(f);
        return;
    }
    if (fr.page == PG_SAVE) {
        draw_save(f);
        return;
    }
    ui_header(f, str(S_T_FREE));
    o[0] = 'O'; o[1] = 'C'; o[2] = 'T'; o[3] = ' ';
    int_text(play.oct, o + 4);
    if (!sv.saved_until)                      /* 저장 알림이 떠 있는 동안은 옥타브 자리를 빌려 쓴다 */
        ui_text_right(HDR_RX, 4, f, o, COL_DIM);
    {
        int32_t lim = 8 + tt_width(f, str(S_T_FREE), tx_len(str(S_T_FREE))) + 8;       /* 제목 끝 */
        int32_t x = HDR_RX - tt_width(f, o, tx_len(o)) - 8;        /* 켜져 있는 연주 보조 표시(왼쪽으로 쌓는다, 자리가 있을 때만) */
        if (pf.hold && x - 52 >= lim) {
            x -= 52;
            ui_text(x, 4, f, "HOLD", COL_OK);
        }
        if (pf.arp_on && x - 40 >= lim) {
            x -= 40;
            ui_text(x, 4, f, "ARP", COL_OK);
        }
        if (sv.saved_until) {
            ui_text_right(HDR_RX, 4, f, str(S_N_SAVED), COL_OK);
        } else if (play.last >= 0 && x >= lim + 40) {
            note_name(play.last, t);
            ui_text_right(x, 4, f, t, COL_TXT);
        }
    }
    ui_text(8, 112, f, preset_name(fr.preset, nb), COL_ACC);
    if (fr.page == 0 || fr.page == 3) {
        live_draw(f);
        a[0] = 'A'; a[1] = 'L'; a[2] = 'G'; a[3] = 'O'; a[4] = 'R'; a[5] = 'I'; a[6] = 'T'; a[7] = 'H'; a[8] = 'M'; a[9] = ' ';
        int_text(cur_patch.algo + 1, a + 10);
        ui_text_right(232, 112, f, a, COL_DIM);
        param_row(136, f, "KNOB1", &cur_patch, LP_PID(K_RATIO, fr.op), COL_TXT);
        param_row(154, f, "KNOB2", &cur_patch, LP_PID(K_LEVEL, fr.op), COL_TXT);
        param_row(172, f, "KNOB3", &cur_patch, LP_PID(K_DETUNE, fr.op), COL_TXT);
        param_row(190, f, "KNOB4", &cur_patch, LP_PID(K_FB, 0), COL_TXT);
        ui_footer(f, str(fr.page == 3 ? S_H_FREE_ENV : S_H_FREE));
        return;
    }
    live_draw(f);                        /* 고른 오퍼레이터의 엔벨로프 모양 + 지금 소리의 자리 */
    a[0] = 'O'; a[1] = 'P'; a[2] = (char)('1' + fr.op); a[3] = 0;
    ui_text_right(232, 112, f, a, COL_ACC);
    {
        static const char *const TAG[4] = {"KNOB1", "KNOB2", "KNOB3", "KNOB4"};
        int i;
        for (i = 0; i < 4; i++)
            param_row(136 + i * 18, f, TAG[i], &cur_patch, LP_PID((fr.page == 1 ? K_R1 : K_L1) + i, fr.op), COL_TXT);
    }
    ui_footer(f, str(S_H_FREE_ENV));
}

/* ---- 소리 맞히기 ---- */
static const uint8_t CH_PID[3] = {LP_PID(K_RATIO, 1), LP_PID(K_LEVEL, 1), LP_PID(K_RATIO, 0)};

static void chal_new(void)
{
    ch.rng = ch.rng * 2654435761u + plat_ms() + 12345u;
    chal_make_target(&ch.target, &ch.rng);
    chal_make_start(&ch.mine);
    ch.phase = 0;
    ch.round++;
    seq_alt = &ch.target;
    seq_cur = &ch.mine;
    audio_set_patch(&ch.mine);
    ui.redraw = 1;
}

static void chal_enter(void)
{
    ch.round = 0;
    play.oct = 0;
    audio_all_off();
    chal_new();
}

static void chal_leave(void)
{
    seq_stop();
    audio_all_off();
    seq_cur = &cur_patch;
    audio_set_patch(&cur_patch);
    goto_screen(SC_MENU, 4);
}

static void chal_input(uint32_t pressed, const int32_t *enc)
{
    static const uint8_t ROLE[3] = {EN_K1, EN_K2, EN_K3};
    int i, changed = 0;
    if (pressed & (1u << B_HOME)) {
        chal_leave();
        return;
    }
    if (ch.phase == 0)
        for (i = 0; i < 3; i++)
            changed |= lesson_param_nudge(&ch.mine, CH_PID[i], (int)enc[ROLE[i]]);
    if (changed) {
        audio_set_patch(&ch.mine);
        ui.redraw = 1;
    }
    if (pressed & (1u << B_PLAY)) {
        seq_stop();
        seq_add(0, SQ_ON, 3, CH_NOTE);
        seq_add(1200, SQ_OFF, 3, 0);
        seq_add(1500, SQ_RESTORE, 0, 0);
        seq_begin();
    }
    if (pressed & (1u << B_SEL)) {
        if (ch.phase == 0) {
            ch.score = (uint8_t)chal_score(&ch.target, &ch.mine);
            if (ch.score > set.best) {
                set.best = ch.score;
                settings_save();
            }
            ch.phase = 1;
            ui.redraw = 1;
        } else {
            chal_new();
        }
    }
}

static void draw_chal(void)
{
    int f = cur_font(), i;
    char b[24], *e;
    const char *w;
    ui_header(f, str(S_T_CHAL));
    int_text(ch.round, b);
    {
        char r[24];
        const char *n = str(S_N_ROUND);
        int k = 0;
        while (*n && k < 14)
            r[k++] = *n++;
        r[k++] = ' ';
        for (e = b; *e; e++)
            r[k++] = *e;
        r[k] = 0;
        if (8 + tt_width(f, str(S_T_CHAL), tx_len(str(S_T_CHAL))) + 3 > HDR_RX - tt_width(f, r, (uint32_t)k))
            ui_text_right(HDR_RX, 4, f, b, COL_DIM);          /* 제목이 길면(English) 라운드 글자 없이 숫자만 */
        else
            ui_text_right(HDR_RX, 4, f, r, COL_DIM);
    }
    if (ch.phase == 0) {
        ui_para_p(8, 34, f, str(S_P_CHAL), 224, 3, COL_TXT, LPITCH);
        for (i = 0; i < 3; i++) {
            char tag[3] = {'K', (char)('1' + i), 0};
            param_row(112 + i * 20, f, tag, &ch.mine, CH_PID[i], COL_TXT);
        }
        ui_footer(f, str(S_H_CHAL));
        return;
    }
    w = str(S_N_SCORE);
    {
        char s[40];
        int k = 0;
        while (*w && k < 20)
            s[k++] = *w++;
        s[k++] = ' ';
        int_text(ch.score, s + k);
        ui_text_center(120, 36, f, s, ch.score >= 80 ? COL_OK : ch.score >= 50 ? COL_ACC : COL_BAD);
    }
    {
        char s[40];
        int k = 0;
        w = str(S_N_BEST);
        while (*w && k < 20)
            s[k++] = *w++;
        s[k++] = ' ';
        int_text(set.best, s + k);
        ui_text_center(120, 58, f, s, COL_DIM);
    }
    ui_text(8, 84, f, str(S_N_MINE), COL_DIM);
    for (i = 0; i < 3; i++) {
        char lb[40], vm[12], vt[12], out[28];
        int k = 0;
        label_text(CH_PID[i], lb);
        value_text(&ch.mine, CH_PID[i], vm);
        value_text(&ch.target, CH_PID[i], vt);
        for (w = vm; *w;)
            out[k++] = *w++;
        out[k++] = ' ';
        out[k++] = '/';
        out[k++] = ' ';
        for (w = vt; *w;)
            out[k++] = *w++;
        out[k] = 0;
        ui_text(8, 108 + i * 22, f, lb, COL_TXT);
        ui_text_right(232, 108 + i * 22, f, out, lesson_param_get(&ch.mine, CH_PID[i]) == lesson_param_get(&ch.target, CH_PID[i]) ? COL_OK : COL_ACC);
    }
    ui_footer(f, str(S_H_CHAL_RES));
}

/* ---- 실시간 그림 띠: 소리가 나는 동안 그림 칸만 다시 그려 보낸다(글·머리·아래 줄은 그대로) ---- */
#define BAND_Y 28                        /* 머리 줄(26) 아래 ~ 본문 글(112) 위 */
#define BAND_H 84
#define LIVE_MS 30                       /* 앱 프레임이 16 ms 간격이라 30 ms 면 두 프레임마다(약 30 장/초). 33 ms 였을 때는 32 ms 가 모자라 세 프레임마다 그려져 실기기에서 21.6 장/초였다(D34) */
static struct {
    uint32_t last;
    uint8_t quiet;                       /* 마지막으로 그린 그림이 조용한 상태였다 */
    uint32_t n, us_sum, us_max;          /* 띠를 그려 보낸 횟수, 걸린 시간(마이크로초) 합·최대 */
    uint32_t blit_sum, blit_max;         /* 그중 lcd_blit 호출 하나(이미 보낸 것을 기다림 포함하지 않음) */
} live;

/* 지금 화면에 실시간 그림이 있으면 그리고 1. f < 0 이면 그리지 않고 있는지만 */
static int live_draw(int f)
{
    int dry = f < 0;
    if (ui.screen == SC_STEP) {
        const step_t *s = lesson_cur(&L.l);
        if (s->type == ST_QUIZ)
            return 0;
        switch (s->visual) {
        case VIS_KEYS: if (!dry) vis_draw_keys(); return 1;
        case VIS_WAVE: if (!dry) vis_draw_wave(); return 1;
        case VIS_SPECTRUM: if (!dry) vis_draw_spectrum(f); return 1;
        case VIS_HARMONICS: if (!dry) vis_draw_harm(f); return 1;
        case VIS_ENVELOPE: if (!dry) vis_draw_env(f); return 1;
        case VIS_ALGO: if (!dry) vis_draw_algo(f, &L.l.patch, s->hl); return 1;
        default: return 0;
        }
    }
    if (ui.screen == SC_FREE) {
        if (fr.page == PG_SAVE)
            return 0;
        if (!dry) {
            if (fr.page >= PG_PLAY_A)
                vis_draw_scope2(f);
            else if (fr.page == 0)
                vis_draw_algo(f, &cur_patch, 1u << fr.op);
            else if (fr.page == 3)
                vis_draw_scope2(f);
            else
                vis_draw_env_op(f, &cur_patch.op[fr.op], fr.page == 2, fr.op);
        }
        return 1;
    }
    return 0;
}

/* 전체를 새로 그린 직후: 그 그림이 조용한 상태였는지 적어 둔다 */
/* 조용함 = 출력이 끊겼고 울리는 소리도 없다(엔벨로프 점은 소리가 아직 작을 때도 가야 한다) */
static int live_is_quiet(void) { return scope_quiet(&scope) && fm_active_voices(&eng) == 0 && !spec_hold_on(); }
static void live_drawn(void) { live.quiet = (uint8_t)live_is_quiet(); }

/* 메인 루프에서 한 번씩: 소리가 나거나 막 끝났으면 그림 띠만 다시 그린다. 오디오는 인터럽트라 방해받지 않는다 */
static void live_tick(void)
{
    uint32_t now = plat_ms(), t0, dt;
    int quiet;
    if (ui.redraw || live_draw(-1) == 0 || (int32_t)(now - live.last) < LIVE_MS)
        return;
    quiet = live_is_quiet();
    if (quiet && live.quiet)
        return;
    live.last = now;
    live.quiet = (uint8_t)quiet;
    t0 = plat_ticks24();
    lcd_sync();                          /* 앞서 보낸 것이 아직 cv_px 를 읽고 있을 수 있다 */
    cv_rect(0, BAND_Y, SCR_W, BAND_H, COL_BG);
    scr_mute(1);
    live_draw(cur_font());
    scr_mute(0);
    {
        uint32_t tb = plat_ticks24(), bd;
        lcd_blit(0, BAND_Y, SCR_W, BAND_H, cv_px + BAND_Y * SCR_W);
        bd = (plat_ticks24() - tb) / PLAT_TICKS_PER_US;
        live.blit_sum += bd;
        if (bd > live.blit_max)
            live.blit_max = bd;
    }
    dt = (plat_ticks24() - t0) / PLAT_TICKS_PER_US;
    live.n++;
    live.us_sum += dt;
    if (dt > live.us_max)
        live.us_max = dt;
}
