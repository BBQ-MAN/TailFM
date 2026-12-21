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

/* ---- 자유 연주 ---- */
static void free_enter(void)
{
    fr.page = 0;
    seq_cur = &cur_patch;
    audio_set_patch(&cur_patch);
}

static void free_input(uint32_t pressed, int32_t sel_turn, const int32_t *enc)
{
    static const uint8_t KR[4] = {EN_K1, EN_K2, EN_K3, EN_K4};
    int ch_ = 0, d, i;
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
        fr.preset = (uint8_t)((((int)fr.preset + d) % L_NPRESET + L_NPRESET) % L_NPRESET);
        cur_patch = L_PRESET[fr.preset];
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

static void draw_free(void)
{
    int f = cur_font();
    char t[16], o[8], a[16];
    ui_header(f, str(S_T_FREE));
    o[0] = 'O'; o[1] = 'C'; o[2] = 'T'; o[3] = ' ';
    int_text(play.oct, o + 4);
    ui_text_right(232, 4, f, o, COL_DIM);
    if (play.last >= 0) {
        note_name(play.last, t);
        ui_text_right(160, 4, f, t, COL_TXT);
    }
    ui_text(8, 112, f, str(lesson_preset_name(fr.preset)), COL_ACC);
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
    goto_screen(SC_MENU, 2);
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
        ui_text_right(232, 4, f, r, COL_DIM);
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
        if (!dry) {
            if (fr.page == 0)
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
