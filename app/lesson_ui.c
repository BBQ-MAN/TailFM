/* SPDX-License-Identifier: MPL-2.0 */
/* 수업 화면: 단원 목록, 설명·해 보기·퀴즈 쪽, 그림(파형·스펙트럼·엔벨로프·건반·알고리즘 도표), 소리 들려주기.
 * app.c 가 ui_draw.c·audio.c·lesson.c 뒤에서 포함한다(통합 빌드). 상태기계 자체는 lesson.c. */

typedef char lesson_fits_progress_bits[(L_NSTEP <= 8 * (int)sizeof(((settings_t *)0)->done)) ? 1 : -1];

#define LPITCH 20                        /* 수업 글줄 간격(글자 14px) */
#define VIS_Y 32                         /* 그림 칸 32..108 */

static struct {
    lesson_t l;
    uint8_t played;                      /* 퀴즈: PLAY 를 한 번 눌렀다 */
    uint8_t wrong_flash;                 /* 틀린 답을 골랐다(다음 입력까지 빨간 표시) */
    uint8_t dirty;                       /* 저장할 진행이 있다 */
    uint32_t lock_until;                 /* 아래 안내(잠김·넘기기·넘겼음)를 보일 때까지(ms), 0 없음 */
    uint8_t skip_arm;                    /* 해 보기에서 SEL 을 한 번 눌렀다: 안내가 떠 있는 동안 한 번 더 누르면 넘어간다 */
    uint8_t skip_note;                   /* 방금 넘겼다(다음 단계 아래에 "넘겼어요" 안내) */
} L;

/* ---- 소리 들려주기: 짧은 일정표(켜기·끄기·되돌리기) ---- */
enum { SQ_ON, SQ_OFF, SQ_RESTORE };
static const fm_patch_t *seq_cur = &L.l.patch;     /* 끝나면 되돌릴 음색(수업·자유 연주·도전이 각자 가리킨다) */
static const fm_patch_t *seq_alt;                  /* 도전의 정답 음색 */
static struct {
    uint32_t t0;
    uint8_t n, i, note;
    struct { uint16_t at; uint8_t what, side, note; } e[6];
} seq;

static void seq_stop(void)
{
    if (seq.i < seq.n) {
        audio_all_off();
        audio_set_patch(seq_cur);
    }
    seq.n = seq.i = 0;
}

static void seq_add(uint16_t at, uint8_t what, uint8_t side, uint8_t note)
{
    seq.e[seq.n].at = at;
    seq.e[seq.n].what = what;
    seq.e[seq.n].side = side;
    seq.e[seq.n].note = note;
    seq.n++;
}

static void seq_begin(void)
{
    seq.t0 = plat_ms();
    seq.i = 0;
}

static void seq_run(void)
{
    while (seq.i < seq.n && (uint32_t)(plat_ms() - seq.t0) >= seq.e[seq.i].at) {
        uint8_t w = seq.e[seq.i].what, side = seq.e[seq.i].side, note = seq.e[seq.i].note;
        if (w == SQ_ON) {
            fm_patch_t p;
            int nn = note;
            if (side < 2)
                lesson_quiz_sound(&L.l, side, &p, &nn);
            else if (side == 3)
                p = *seq_alt;
            else
                p = *seq_cur;
            audio_all_off();
            audio_set_patch(&p);
            audio_note_on((uint8_t)nn, 100);
            seq.note = (uint8_t)nn;
        } else if (w == SQ_OFF) {
            audio_note_off(seq.note);
        } else {
            audio_set_patch(seq_cur);
        }
        seq.i++;
    }
}

static void seq_demo(void)
{
    const step_t *s = lesson_cur(&L.l);
    if (!s->demo_note)
        return;
    seq_stop();
    seq_add(0, SQ_ON, 2, s->demo_note);
    seq_add((uint16_t)(s->demo_ds * 100u), SQ_OFF, 2, 0);
    seq_begin();
}

static void seq_quiz(void)
{
    seq_stop();
    seq_add(0, SQ_ON, 0, 0);
    seq_add(900, SQ_OFF, 0, 0);
    seq_add(1250, SQ_ON, 1, 0);
    seq_add(2150, SQ_OFF, 1, 0);
    seq_add(2600, SQ_RESTORE, 0, 0);
    seq_begin();
    L.played = 1;
}

/* ---- 그림용 계산: 따로 둔 엔진으로 소리가 안정된 뒤의 파형·스펙트럼을 뽑는다 ---- */
#define VN 1024
static fm_engine_t veng;
static float vx[VN], vcos[VN];
static int32_t vbuf[2 * 128];
static struct {
    uint8_t dirty;
    int8_t wave[224];
    uint8_t spec[56];
} vis;

static void vis_update(void)
{
    const step_t *s = lesson_cur(&L.l);
    fm_patch_t p = L.l.patch;
    int i, k, note = s->demo_note ? s->demo_note : 57, start = 0;
    float f, span, re, im;
    static uint8_t ready;
    if (!ready) {
        for (i = 0; i < VN; i++)
            vcos[i] = fm_cosf(6.2831853f * (float)i * (1.0f / (float)VN));
        ready = 1;
    }
    vis.dirty = 0;
    if (s->visual != VIS_WAVE && s->visual != VIS_SPECTRUM)
        return;
    for (i = 0; i < 6; i++) {             /* 엔벨로프를 건너뛰고 눌러 둔 상태(L3)의 소리를 본다. L3=0 인 음색은 L1·L2 이상으로 올려 그림이 비지 않게 한다 */
        p.op[i].eg.r[0] = p.op[i].eg.r[1] = p.op[i].eg.r[2] = 99;
        if (p.op[i].eg.l[2] < p.op[i].eg.l[0]) p.op[i].eg.l[2] = p.op[i].eg.l[0];
        if (p.op[i].eg.l[2] < p.op[i].eg.l[1]) p.op[i].eg.l[2] = p.op[i].eg.l[1];
    }
    fm_engine_init(&veng);
    fm_set_patch(&veng, &p);
    fm_note_on(&veng, (uint8_t)note, 127);
    for (i = 0; i < 32; i++)
        fm_render(&veng, vbuf, 128);
    for (i = 0; i < 8; i++) {
        fm_render(&veng, vbuf, 128);
        for (k = 0; k < 128; k++)
            vx[i * 128 + k] = (float)vbuf[2 * k] * (1.0f / 8388608.0f);
    }
    f = 440.0f * fm_exp2f(((float)note - 69.0f + (float)p.transpose) * (1.0f / 12.0f));
    span = 2.0f * (float)FM_RATE / f;
    if (span > 640.0f)
        span = 640.0f;
    if (s->visual == VIS_WAVE) {
        for (i = 1; i < 300; i++)           /* 올라가는 0 교차에서 시작해 그림이 흔들리지 않게 */
            if (vx[i - 1] < 0.0f && vx[i] >= 0.0f) {
                start = i;
                break;
            }
        for (i = 0; i < 224; i++) {
            float v = vx[start + (int)((float)i * span * (1.0f / 224.0f))] * (36.0f / 0.40f);
            vis.wave[i] = (int8_t)(v > 37.0f ? 37 : v < -37.0f ? -37 : (int)v);
        }
        return;
    }
    for (i = 0; i < VN; i++)               /* 한(Hann) 창 */
        vx[i] *= 0.5f - 0.5f * vcos[i];
    for (i = 0; i < 56; i++)
        vis.spec[i] = 0;
    for (k = 1; k < 128; k++) {            /* 0~5.5 kHz 를 직접 푸리에 변환 */
        float db, pw;
        int bar, h;
        re = im = 0.0f;
        for (i = 0; i < VN; i++) {
            int ix = (k * i) & (VN - 1);
            re += vx[i] * vcos[ix];
            im += vx[i] * vcos[(ix - VN / 4) & (VN - 1)];
        }
        pw = (re * re + im * im) * (1.0f / (256.0f * 0.35f * 256.0f * 0.35f));
        db = 3.0103f * fm_log2f(pw + 1e-12f);
        h = (int)((db + 60.0f) * (62.0f / 60.0f));
        h = h < 0 ? 0 : h > 62 ? 62 : h;
        bar = k * 56 / 128;
        if (h > vis.spec[bar])
            vis.spec[bar] = (uint8_t)h;
    }
}

static void vis_draw_wave(void)
{
    int i, y0 = VIS_Y + 38;
    cv_rect(8, y0, 224, 1, COL_LINE);
    for (i = 1; i < 224; i++)
        cv_line(8 + i - 1, y0 - vis.wave[i - 1], 8 + i, y0 - vis.wave[i], COL_BLUE);
}

static void vis_draw_spectrum(int f)
{
    int i;
    static const char *const LB[5] = {"1k", "2k", "3k", "4k", "5k"};
    for (i = 0; i < 56; i++)
        if (vis.spec[i])
            cv_rect(8 + i * 4, VIS_Y + 62 - vis.spec[i], 3, vis.spec[i], COL_BLUE);
    cv_rect(8, VIS_Y + 63, 224, 1, COL_LINE);
    for (i = 0; i < 5; i++)
        ui_text(8 + (i + 1) * 1000 * 224 / 5512 - 6, VIS_Y + 64, f, LB[i], COL_DIM);
}

/* 한 오퍼레이터의 엔벨로프 모양. mode 0: 구간 이름표 R1~R4(수업), 1: 점 이름표 L1~L4(자유 연주의 레벨 편집) */
static void vis_draw_env_op(int f, const fm_op_t *o, int mode)
{
    float lv[5], w[5], tot = 0.0f, sc, x;
    int i, y[5], px[5], bot = VIS_Y + 56;
    lv[0] = o->eg.l[3];
    lv[1] = o->eg.l[0];
    lv[2] = o->eg.l[1];
    lv[3] = o->eg.l[2];
    lv[4] = o->eg.l[3];
    for (i = 0; i < 4; i++) {            /* 구간 폭: 걸리는 시간에 비례하되 너무 좁거나 넓지 않게 */
        float dl = lv[i + 1] - lv[i], t;
        int r = i < 3 ? o->eg.r[i] : o->eg.r[3];
        dl = dl < 0.0f ? -dl : dl;
        t = dl / fm_rate_speed(r);
        w[i] = fm_clampf(t * 60.0f, 9.0f, 64.0f);
    }
    w[4] = 0.0f;
    tot = w[0] + w[1] + w[2] + 36.0f + w[3];
    sc = tot > 216.0f ? 216.0f / tot : 1.0f;
    x = 12.0f;
    px[0] = (int)x;
    x += w[0] * sc;
    px[1] = (int)x;
    x += w[1] * sc;
    px[2] = (int)x;
    x += w[2] * sc;
    px[3] = (int)x;
    x += 36.0f * sc;
    px[4] = (int)x;
    /* 5개 점: L4 에서 시작 → L1 → L2 → L3 → (머문 뒤) 놓으면 L4 */
    for (i = 0; i < 5; i++)
        y[i] = bot - (int)(lv[i == 4 ? 4 : i] * 0.5f);
    cv_rect(8, bot + 1, 224, 1, COL_LINE);
    for (i = 0; i < 3; i++)
        cv_line(px[i], y[i], px[i + 1], y[i + 1], COL_ACC);
    cv_line(px[3], y[3], px[4], y[3], COL_ACC);          /* 누르고 있는 동안 L3 에 머문다 */
    {
        int xr = px[4] + (int)(w[3] * sc);
        cv_line(px[4], y[3], xr < 228 ? xr : 228, y[4], COL_ACC);
    }
    if (mode == 1) {                     /* 점 이름표 L1..L4: 점 위에, 위가 모자라면 아래에 */
        for (i = 0; i < 4; i++) {
            char t[4] = {'L', (char)('1' + i), 0, 0};
            int j = i < 3 ? i + 1 : 4, ty = (i & 1) ? y[j] + 3 : y[j] - 19;   /* 번갈아 위·아래에 놓아 가까운 점의 이름표가 안 겹치게 */
            if (ty < VIS_Y)
                ty = y[j] + 3;
            ui_text_center(px[j], ty, f, t, COL_DIM);
        }
        return;
    }
    for (i = 0; i < 4; i++) {            /* 구간 이름표 R1..R3, R4 */
        char t[4] = {'R', (char)('1' + i), 0, 0};
        int wseg = i < 3 ? px[i + 1] - px[i] : (int)(w[3] * sc);
        int xx = i < 3 ? (px[i] + px[i + 1]) / 2 - 6 : px[4] + 2;
        if (wseg >= 14)                 /* 좁은 구간은 이름표끼리 겹치므로 생략 */
            ui_text(xx, bot + 4, f, t, COL_DIM);
    }
}

#include "algo_layout.c"

static void vis_draw_env(int f) { vis_draw_env_op(f, &L.l.patch.op[lesson_cur(&L.l)->vis_op], 0); }

static void vis_draw_algo(int f, const fm_patch_t *pt, int hl)
{
    algo_box_t b;
    int algo = pt->algo, i, t, ox = 8, oy = VIS_Y + 2;      /* 그림 칸의 왼쪽 위 */
    uint8_t car = fm_alg_carriers(algo);
    int fb = fm_alg_feedback_op(algo);
    algo_layout(algo, &b);
    for (i = 0; i < 6; i++)
        for (t = 0; t < 6; t++)
            if (fm_alg_sources(algo, t) >> i & 1)
                cv_line(ox + b.x[i], oy + b.y[i] + b.h, ox + b.x[t], oy + b.y[t], COL_DIM);
    for (i = 0; i < 6; i++) {
        uint16_t c = pt->op[i].level ? (car >> i & 1 ? COL_ACC : COL_BLUE) : COL_LINE;
        char n[2] = {(char)('1' + i), 0};
        int bx = ox + b.x[i], by = oy + b.y[i];
        if (car >> i & 1)                  /* 소리로 나가는 선은 상자 밑에서 맨 아래 가로선까지(글자보다 먼저 그려 겹치지 않게) */
            cv_line(bx, by + b.h, bx, VIS_Y + 72, COL_DIM);
        if (i == hl)
            cv_rect(bx - ALGO_BW / 2 - 2, by - 2, ALGO_BW + 4, b.h + 4, COL_TXT);
        cv_rect(bx - ALGO_BW / 2, by, ALGO_BW, b.h, c);
        ui_text_center(bx, algo_digit_y(f, by, b.h), f, n, COL_BG);
        if (i == fb) {                   /* 피드백 표시: 상자 옆의 작은 고리 */
            cv_rect(bx + 12, by + 2, 8, 1, COL_OK);
            cv_rect(bx + 19, by + 2, 1, 7, COL_OK);
            cv_rect(bx + 12, by + 8, 8, 1, COL_OK);
        }
    }
    cv_rect(8, VIS_Y + 72, 224, 1, COL_DIM);
}

/* ---- 값 글자 ---- */
static const uint8_t KIND_NAME[K_N] = {S_N_ALGO, S_N_FB, S_N_TRANS, S_N_RATIO, S_N_LEVEL, S_N_DETUNE, S_N_VSENS,
                                       S_N_R1, S_N_R2, S_N_R3, S_N_R4, S_N_L1, S_N_L2, S_N_L3, S_N_L4};

static void value_text(const fm_patch_t *pt, int pid, char *b)
{
    int v = lesson_param_get(pt, pid);
    if (LP_KIND(pid) == K_RATIO) {
        int_text(v / 100, b);
        while (*b)
            b++;
        *b++ = '.';
        *b++ = (char)('0' + (v % 100) / 10);
        *b = 0;
    } else {
        int_text(v, b);
    }
}

static void label_text(int pid, char *b)    /* "OP2 " 와 이름표 */
{
    const char *n = str(KIND_NAME[LP_KIND(pid)]);
    if (LP_KIND(pid) > K_TRANS) {
        *b++ = 'O';
        *b++ = 'P';
        *b++ = (char)('1' + LP_OP(pid));
        *b++ = ' ';
    }
    while (*n)
        *b++ = *n++;
    *b = 0;
}

/* ================================================================ 입력 === */
static const uint8_t KN_ROLE[KN_N] = {EN_K1, EN_K2, EN_K3, EN_K4, EN_ALGO, EN_PRESET};

static void learn_save(void)
{
    if (L.dirty) {
        settings_save();
        L.dirty = 0;
    }
}

static void learn_speak(void)
{
    speak_id(lesson_cur(&L.l)->s_text);
}

static void learn_apply(int ev)
{
    if (ev & LE_STEP) {
        seq_stop();
        audio_all_off();
        L.played = L.wrong_flash = 0;
        L.lock_until = 0;
        L.skip_arm = L.skip_note = 0;
        vis.dirty = 1;
        ui.redraw = 1;
        learn_speak();
    }
    if (ev & LE_PATCH) {
        audio_set_patch(&L.l.patch);
        vis.dirty = 1;
        ui.redraw = 1;
    }
    if (ev & LE_DEMO)
        seq_demo();
    if (ev & (LE_SOLVED | LE_WRONG)) {
        L.wrong_flash = (ev & LE_WRONG) ? 1 : 0;
        if (ev & LE_SOLVED)
            L.lock_until = L.skip_arm = 0;   /* 목표를 이루면 "먼저 해 보세요"·넘기기 안내를 지운다 */
        ui.redraw = 1;
    }
}

static void mark_done(int k)
{
    if (!((set.done[k >> 3] >> (k & 7)) & 1)) {
        set.done[k >> 3] |= (uint8_t)(1u << (k & 7));
        L.dirty = 1;
    }
    if ((set.skip[k >> 3] >> (k & 7)) & 1) {          /* 넘겼던 단계를 풀었다: 넘김 표시를 지운다 */
        set.skip[k >> 3] &= (uint8_t)~(1u << (k & 7));
        L.dirty = 1;
    }
}

static void mark_skip(int k)                          /* 푼 단계는 그대로 둔다(푼 것이 우선) */
{
    if (!((set.done[k >> 3] >> (k & 7)) & 1) && !((set.skip[k >> 3] >> (k & 7)) & 1)) {
        set.skip[k >> 3] |= (uint8_t)(1u << (k & 7));
        L.dirty = 1;
    }
}

static int step_bit(const uint8_t *b, int k) { return (b[k >> 3] >> (k & 7)) & 1; }

static void learn_start(int unit)
{
    const unit_t *u = lesson_unit(unit);
    int s = 0, k;
    for (; s < u->n; s++) {              /* 이어서: 풀지도 넘기지도 않은 첫 단계 */
        k = u->first + s;
        if (!step_bit(set.done, k) && !step_bit(set.skip, k))
            break;
    }
    if (s >= u->n)                       /* 다 다뤘으면 넘긴 첫 단계(다시 해 보기), 그것도 없으면 처음 */
        for (s = 0; s < u->n; s++) {
            k = u->first + s;
            if (!step_bit(set.done, k) && step_bit(set.skip, k))
                break;
        }
    if (s >= u->n)
        s = 0;
    play.oct = 0;
    seq_cur = &L.l.patch;
    goto_screen(SC_STEP, 0);
    learn_apply(lesson_enter(&L.l, unit, s));
}

static void learn_leave(int to_menu)
{
    seq_stop();
    audio_all_off();
    learn_save();
    audio_set_patch(&cur_patch);         /* 수업 음색이 밖으로 새지 않게 항상 되돌린다 */
    seq_cur = &cur_patch;
    if (to_menu)
        goto_screen(SC_MENU, 0);
    else
        goto_screen(SC_LEARN, L.l.unit);
}

static int learn_first_open(void)
{
    int u;
    for (u = 0; u < lesson_nunit(); u++)
        if (!lesson_unit_handled(set.done, set.skip, u))
            return u;
    return 0;
}

static void learn_key(int note)
{
    learn_apply(lesson_key(&L.l, note));
}

static void learn_input(uint32_t pressed, int32_t sel_turn, const int32_t *enc)
{
    const step_t *s;
    int kn, ev;
    if (ui.screen == SC_LEARN) {
        if (pressed & (1u << B_SEL))
            learn_start(ui.cur);
        if (pressed & (1u << B_HOME))
            goto_screen(SC_MENU, 0);
        return;
    }
    if (ui.screen == SC_UDONE) {
        if (pressed & ((1u << B_SEL) | (1u << B_HOME)))
            learn_leave(0);
        return;
    }
    s = lesson_cur(&L.l);
    if (pressed & (1u << B_HOME)) {
        learn_leave(0);
        return;
    }
    for (kn = 0; kn < KN_N; kn++)
        if (enc[KN_ROLE[kn]])
            learn_apply(lesson_knob(&L.l, kn, enc[KN_ROLE[kn]]));
    if (pressed & (1u << B_PLAY)) {
        if (s->type == ST_QUIZ)
            seq_quiz();
        else
            seq_demo();
        ui.redraw = 1;
    }
    if (sel_turn && s->type == ST_QUIZ && !L.l.solved) {
        int want = sel_turn > 0 ? 1 : 0;
        if (!want && L.l.pick == 0) {
            learn_apply(lesson_move(&L.l, -1) & ~LE_REFUSED);
        } else if (lesson_quiz_pick(&L.l, want)) {
            L.wrong_flash = 0;
            ui.redraw = 1;
        }
    } else if (sel_turn) {
        int k = lesson_step_index(L.l.unit, L.l.step);
        ev = lesson_move(&L.l, sel_turn > 0 ? 1 : -1);
        if (sel_turn > 0 && (ev & (LE_STEP | LE_DONE_UNIT)))
            mark_done(k);
        if (ev & LE_DONE_UNIT) {
            learn_save();
            goto_screen(SC_UDONE, 0);
        } else if (ev & LE_REFUSED) {
            if (sel_turn > 0) {              /* 돌려서는 넘어가지 않는다: 안내만(넘기기는 SEL 두 번) */
                L.lock_until = plat_ms() + 2500u;
                L.skip_arm = 0;
                ui.redraw = 1;
            }
        } else {
            learn_apply(ev);
        }
    }
    if (pressed & (1u << B_SEL)) {
        int k = lesson_step_index(L.l.unit, L.l.step);
        s = lesson_cur(&L.l);
        ev = lesson_next(&L.l);
        if ((ev & LE_REFUSED) && s->type == ST_TRY) {      /* 못 푼 해 보기: 한 번 누르면 안내, 안내가 떠 있는 동안 한 번 더 누르면 넘긴다(D15) */
            if (L.skip_arm && L.lock_until) {
                ev = lesson_skip(&L.l);
                mark_skip(k);
                if (ev & LE_DONE_UNIT) {
                    learn_save();
                    goto_screen(SC_UDONE, 0);
                } else {
                    learn_apply(ev);
                    L.skip_note = 1;
                    L.lock_until = plat_ms() + 3000u;
                }
            } else {
                L.skip_arm = 1;
                L.lock_until = plat_ms() + 2500u;
                ui.redraw = 1;
            }
        } else if (ev & LE_REFUSED) {
            ui.redraw = 1;
        } else if (ev & (LE_SOLVED | LE_WRONG)) {
            learn_apply(ev);
        } else if (ev & LE_DONE_UNIT) {
            mark_done(k);
            learn_save();
            goto_screen(SC_UDONE, 0);
        } else if (ev & LE_STEP) {
            mark_done(k);
            learn_apply(ev);
        }
    }
}

static void learn_frame(void)
{
    seq_run();
    if (ui.screen == SC_STEP) {
        if (vis.dirty) {
            vis_update();
            ui.redraw = 1;
        }
        if (L.lock_until && (int32_t)(plat_ms() - L.lock_until) >= 0) {
            L.lock_until = 0;
            L.skip_arm = L.skip_note = 0;
            ui.redraw = 1;
        }
    }
}

/* ================================================================ 화면 === */
static int strlen_(const char *s)
{
    int n = 0;
    while (s[n])
        n++;
    return n;
}

static void draw_learn_list(void)
{
    int f = cur_font(), n = lesson_nunit(), top, i;
    ui_header(f, str(S_T_LEARN));
    top = ui.cur > 2 ? ui.cur - 2 : 0;
    if (top > n - 6)
        top = n > 6 ? n - 6 : 0;
    for (i = 0; i < 6 && top + i < n; i++) {
        int u = top + i, y = 34 + i * 29, d = 0, k, sk = lesson_unit_skips(set.done, set.skip, u);
        char b[12];
        for (k = 0; k < lesson_unit(u)->n; k++) {
            int g = lesson_unit(u)->first + k;
            d += (set.done[g >> 3] >> (g & 7)) & 1;
        }
        ui_list_row(y, f, str(lesson_unit(u)->title), u == ui.cur);
        int_text(d, b);
        {
            char *e = b;
            while (*e)
                e++;
            *e++ = '/';
            int_text(lesson_unit(u)->n, e);
        }
        ui_text_right(228, y + 3, f, b, d == lesson_unit(u)->n ? COL_OK : (u == ui.cur ? COL_BG : COL_DIM));
        if (sk) {                        /* 넘긴 단계가 있는 단원: 개수 옆에 작은 주황 마름모(고른 줄은 바탕이 주황이라 어둡게) */
            int mx = 228 - tt_width(f, b, (uint32_t)strlen_(b)) - 12, my = y + 9;
            uint16_t mc = u == ui.cur ? COL_BG : COL_ACC;
            cv_rect(mx + 2, my, 2, 6, mc);
            cv_rect(mx, my + 2, 6, 2, mc);
            cv_rect(mx + 1, my + 1, 4, 4, mc);
        }
    }
    if (ui.cur < n && lesson_unit_skips(set.done, set.skip, ui.cur))
        ui_footer_c(f, str(S_M_LIST_SKIP), COL_ACC);
    else
        ui_footer(f, str(S_H_LEARN));
}

static void draw_quiz_cards(int f, const step_t *s)
{
    int side;
    for (side = 0; side < 2; side++) {
        int x = 8 + side * 120;
        int on = L.l.pick == side;
        uint16_t edge = COL_LINE;
        char tag[2] = {(char)('A' + side), 0};
        if (L.l.solved && side == s->answer)
            edge = COL_OK;
        else if (on && L.wrong_flash)
            edge = COL_BAD;
        else if (on)
            edge = COL_ACC;
        cv_rect(x, VIS_Y + 2, 112, 56, edge);
        cv_rect(x + 2, VIS_Y + 4, 108, 52, COL_PANEL);
        ui_text(x + 8, VIS_Y + 8, f, tag, edge == COL_LINE ? COL_DIM : edge);
        ui_text_center(x + 56, VIS_Y + 30, f, str(side ? s->s_b : s->s_a), COL_TXT);
    }
}

static void draw_step(void)
{
    const step_t *s = lesson_cur(&L.l);
    const unit_t *u = lesson_unit(L.l.unit);
    int f = cur_font(), i, shown = 0, y;
    char b[16], *e;
    ui_header(f, str(u->title));
    int_text(L.l.step + 1, b);
    for (e = b; *e; e++)
        ;
    *e++ = '/';
    int_text(u->n, e);
    ui_text_right(232, 4, f, b, COL_DIM);
    switch (s->type == ST_QUIZ ? 99 : s->visual) {
    case VIS_WAVE: vis_draw_wave(); break;
    case VIS_SPECTRUM: vis_draw_spectrum(f); break;
    case VIS_ENVELOPE: vis_draw_env(f); break;
    case VIS_KEYS: ui_keyboard(8, VIS_Y + 12, play.keys, lesson_leds(&L.l)); break;
    case VIS_ALGO: vis_draw_algo(f, &L.l.patch, -1); break;
    case 99: draw_quiz_cards(f, s); break;
    default: break;
    }
    if (s->type == ST_QUIZ)
        ui_para_p(8, 112, f, str(L.l.solved ? s->s_why : s->s_text), 224, 3, L.l.solved ? COL_OK : COL_TXT, LPITCH);
    else
        ui_para_p(8, 112, f, str(s->s_text), 224, s->type == ST_TRY ? 2 : 3, COL_TXT, LPITCH);
    if (s->type == ST_TRY) {             /* 노브 값: 이름표 · 값(목표를 이루면 초록) */
        y = 156;
        for (i = 0; i < KN_N && shown < 3; i++) {
            int pid = s->knob[i], g, ok = 0;
            char lb[40], vb[12];
            static const char *const TAG[KN_N] = {"K1", "K2", "K3", "K4", "ALGO", "PRESET"};
            if (!pid)
                continue;
            for (g = 0; g < (int)s->goal_n; g++)
                if (L_GOALS[s->goal_first + g].pid == pid && ((L.l.goal_done >> g) & 1))
                    ok = 1;
            label_text(pid, lb);
            value_text(&L.l.patch, pid, vb);
            ui_text(8, y, f, TAG[i], COL_ACC);
            ui_text(i < 4 ? 44 : 64, y, f, lb, COL_TXT);
            ui_text_right(232, y, f, vb, ok ? COL_OK : COL_TXT);
            y += 18;
            shown++;
        }
    }
    {                                    /* 아래 안내 */
        const char *msg;
        uint16_t col = COL_DIM;
        if (L.lock_until && L.skip_note) {          /* 방금 넘겼다 */
            msg = str(S_M_SKIPPED);
            col = COL_ACC;
        } else if (L.lock_until && s->type != ST_PAGE) {   /* 못 푼 해 보기: 처음 누르면 "한 번 더", 돌려서 넘기려 했으면 방법 안내(붉은 경고가 아니다) */
            msg = str(L.skip_arm ? S_M_SKIP : S_M_LOCKED);
            col = COL_ACC;
        } else if (s->type == ST_QUIZ && L.l.solved) {
            msg = str(S_M_GOOD);
            col = COL_OK;
        } else if (s->type == ST_QUIZ && L.wrong_flash) {
            msg = str(S_M_RETRY);
            col = COL_BAD;
        } else if (s->type == ST_TRY && L.l.solved) {
            msg = str(S_M_GOOD);
            col = COL_OK;
        } else if (s->type == ST_PAGE) {
            msg = str(S_H_PAGE);
        } else if (s->type == ST_TRY) {
            msg = str(S_H_TRY);
        } else {
            msg = str(L.played ? S_H_QUIZ : S_M_LISTEN);
        }
        ui_footer_c(f, msg, col);
    }
}

static void draw_unit_done(void)
{
    int f = cur_font();
    ui_header(f, str(lesson_unit(L.l.unit)->title));
    ui_text_center(120, 70, f, str(S_M_UNIT_DONE), COL_OK);
    if (lesson_unit_skips(set.done, set.skip, L.l.unit))
        ui_para_p(8, 110, f, str(S_P_UNIT_SKIPS), 224, 3, COL_ACC, LPITCH);
    ui_footer(f, str(S_H_UNIT_DONE));
}
