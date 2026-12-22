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
    uint16_t master0;                    /* 이 단계에 들어올 때의 MASTER 값(돌렸는지 알아채는 기준) */
    uint8_t skip_note;                   /* 방금 넘겼다(다음 단계 아래에 "넘겼어요" 안내) */
} L;

/* ---- 소리 들려주기: 짧은 일정표(켜기·끄기·되돌리기) ---- */
enum { SQ_ON, SQ_OFF, SQ_RESTORE };
static const fm_patch_t *seq_cur = &L.l.patch;     /* 끝나면 되돌릴 음색(수업·자유 연주·도전이 각자 가리킨다) */
static const fm_patch_t *seq_alt;                  /* 도전의 정답 음색 */
static struct {
    uint32_t t0;
    uint8_t n, i, note;
    struct { uint16_t at; uint8_t what, side, note; } e[10];
    uint8_t on;                          /* 시범 음이 지금 울린다(건반 그림에 불을 켠다) */
    uint8_t side;                        /* 지금 울리는 A/B 소리의 쪽(1 A, 2 B), 없으면 0: 퀴즈 카드를 밝히는 데 쓴다 */
} seq;

static void seq_stop(void)
{
    seq.side = seq.on = 0;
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
            seq.side = side < 2 ? (uint8_t)(side + 1) : 0;
            seq.on = 1;
            ui.redraw = 1;               /* 퀴즈 카드: 지금 울리는 쪽을 밝힌다 */
        } else if (w == SQ_OFF) {
            audio_note_off(seq.note);
            seq.side = seq.on = 0;
            ui.redraw = 1;
        } else {
            audio_set_patch(seq_cur);
        }
        seq.i++;
    }
}

static void seq_demo(void)
{
    const step_t *s = lesson_cur(&L.l);
    if (s->a_note) {                     /* 설명 쪽의 연속 시범: A → B 를 두 번(소리를 바꿔 가며 그림이 따라간다) */
        int r;
        seq_stop();
        for (r = 0; r < 2; r++) {
            seq_add((uint16_t)(r * 2500), SQ_ON, 0, 0);
            seq_add((uint16_t)(r * 2500 + 900), SQ_OFF, 0, 0);
            seq_add((uint16_t)(r * 2500 + 1250), SQ_ON, 1, 0);
            seq_add((uint16_t)(r * 2500 + 2150), SQ_OFF, 1, 0);
        }
        seq_add(5100, SQ_RESTORE, 0, 0);
        seq_begin();
        return;
    }
    if (!s->demo_note && s->type != ST_TRY)
        return;
    seq_stop();
    seq_add(0, SQ_ON, 2, s->demo_note ? s->demo_note : 69);      /* 해 보기: PLAY 는 지금 소리(노브로 바꾼 것)를 A4 로 들려준다 */
    seq_add((uint16_t)((s->demo_ds ? s->demo_ds : 12) * 100u), SQ_OFF, 2, 0);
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

/* ---- 실시간 그림: 파형·스펙트럼은 실제 출력(scope)에서 뜨고, 엔벨로프 점·오퍼레이터 크기는 지금 울리는 소리의 엔진에서 읽는다 ---- */
static void vis_draw_keys(void);
static int live_draw(int f);             /* 지금 화면의 실시간 그림(free_ui.c 끝). f < 0: 그리지 않고 있는지만 */

/* 건반 그림: 누른 건반과 시범 음에 불을 켠다 */
static void vis_draw_keys(void)
{
    uint32_t m = play.keys;
    if (seq.on && seq.note >= LESSON_KEY_LO && seq.note < LESSON_KEY_LO + 27)
        m |= 1u << (seq.note - LESSON_KEY_LO);
    ui_keyboard(8, VIS_Y + 12, m, lesson_leds(&L.l));
}

static void vis_draw_wave(void)
{
    int8_t w[SCOPE_WAVE_W];
    int i, y0 = VIS_Y + 38;
    scope_wave(&scope, w);               /* 소리가 없으면 평평한 선 */
    cv_rect(8, y0, 224, 1, COL_LINE);
    for (i = 1; i < SCOPE_WAVE_W; i++)
        cv_line(8 + i - 1, y0 - w[i - 1], 8 + i, y0 - w[i], COL_BLUE);
}

/* 봉우리 유지: 막대 위 주황 선과 어두운 잔상 기둥이 1.5 초에 걸쳐 내려온다. 땅·퉁 같은 아주 짧은 소리도 눈에 남아 값을 바꾼 차이가 보인다 */
static int32_t sp_pk[SCOPE_BARS];        /* 1/16 점 */
static uint32_t sp_t;

static void spec_hold_clear(void)
{
    int i;
    for (i = 0; i < SCOPE_BARS; i++)
        sp_pk[i] = 0;
}

static int spec_hold_on(void)            /* 아직 내려오는 선이 있으면 그림을 계속 새로 그려야 한다 */
{
    int i;
    if (plat_ms() - sp_t > 2000u)
        return 0;
    for (i = 0; i < SCOPE_BARS; i++)
        if (sp_pk[i])
            return 1;
    return 0;
}

/* 스펙트럼 막대. base: 막대 아래 줄의 y, num/den: 높이 배율(작은 칸에는 줄여서 그린다), labels: 1k~5k 글자 */
static void vis_spec(int f, int base, int num, int den, int labels)
{
    uint8_t sp[SCOPE_BARS];
    int i;
    uint32_t now = plat_ms(), dt = now - sp_t;
    int32_t drop;
    static const char *const LB[5] = {"1k", "2k", "3k", "4k", "5k"};
    if (dt > 2000u)
        spec_hold_clear();
    drop = (int32_t)(dt > 200u ? 200u : dt) * (SCOPE_BAR_MAX * 16) / 1500;
    sp_t = now;
    scope_spectrum(&scope, sp);
    for (i = 0; i < SCOPE_BARS; i++) {
        int h = sp[i] * num / den, hp;
        sp_pk[i] = sp_pk[i] > drop ? sp_pk[i] - drop : 0;
        if (sp[i] * 16 > sp_pk[i])
            sp_pk[i] = sp[i] * 16;
        hp = sp_pk[i] / 16 * num / den;
        if (hp >= 1)                     /* 잔상: 막대가 내려가도 봉우리까지 어두운 기둥이 남는다 */
            cv_rect(8 + i * 4, base - hp, 3, hp, COL_GHOST);
        if (h)
            cv_rect(8 + i * 4, base - h, 3, h, COL_BLUE);
        if (hp >= 1)
            cv_rect(8 + i * 4, base - hp, 3, 1, COL_ACC);
    }
    cv_rect(8, base + 1, 224, 1, COL_LINE);
    for (i = 0; labels && i < 5; i++)
        ui_text(8 + (i + 1) * 1000 * 224 / 5512 - 6, base + 2, f, LB[i], COL_DIM);
}

static void vis_draw_spectrum(int f) { vis_spec(f, VIS_Y + 62, 1, 1, 1); }

/* 배음 막대(3단원): 가로축이 주파수가 아니라 "누른 음의 몇 배"다. 1배·2배·…·8배가 같은 폭으로 갈라져 서서, 3배 배음이 따로 솟는 것이 보인다.
 * 기준 음은 가장 최근에 울린 소리(놓은 뒤에도 기억한다). 잔상 기둥·주황 선은 스펙트럼 그림과 같다 */
static float harm_f0;
static void vis_draw_harm(int f)
{
    uint8_t sp[SCOPE_HARM];
    int i, base = VIS_Y + 62;
    uint32_t now = plat_ms(), dt = now - sp_t;
    int32_t drop;
    float nf = fm_last_freq(&eng);
    static const char *const LB[SCOPE_HARM] = {"1x", "2x", "3x", "4x", "5x", "6x", "7x", "8x"};
    if (nf > 0.0f)
        harm_f0 = nf;
    if (dt > 2000u)
        spec_hold_clear();
    drop = (int32_t)(dt > 200u ? 200u : dt) * (SCOPE_BAR_MAX * 16) / 1500;
    sp_t = now;
    scope_harmonics(&scope, harm_f0, sp);
    for (i = 0; i < SCOPE_HARM; i++) {
        int h = sp[i], hp, x = 8 + i * 28 + 5;
        sp_pk[i] = sp_pk[i] > drop ? sp_pk[i] - drop : 0;
        if (sp[i] * 16 > sp_pk[i])
            sp_pk[i] = sp[i] * 16;
        hp = sp_pk[i] / 16;
        if (hp >= 1)
            cv_rect(x, base - hp, 18, hp, COL_GHOST);
        if (h)
            cv_rect(x, base - h, 18, h, COL_BLUE);
        if (hp >= 1)
            cv_rect(x, base - hp, 18, 1, COL_ACC);
        ui_text(8 + i * 28 + 8, base + 2, f, LB[i], COL_DIM);
    }
    cv_rect(8, base + 1, 224, 1, COL_LINE);
}

/* 자유 연주의 소리 그림 쪽: 위에 물결(반 높이), 아래에 스펙트럼(0.6 높이) */
static void vis_draw_scope2(int f)
{
    int8_t w[SCOPE_WAVE_W];
    int i, y0 = VIS_Y + 17;
    scope_wave(&scope, w);
    cv_rect(8, y0, 224, 1, COL_LINE);
    for (i = 1; i < SCOPE_WAVE_W; i++)
        cv_line(8 + i - 1, y0 - w[i - 1] / 2, 8 + i, y0 - w[i] / 2, COL_BLUE);
    vis_spec(f, VIS_Y + 76, 3, 5, 0);
}

/* 한 오퍼레이터의 엔벨로프 모양. opi: 지금 울리는 소리에서 그 오퍼레이터의 자리를 점으로 보인다(-1 이면 안 보임). mode 0: 구간 이름표 R1~R4(수업), 1: 점 이름표 L1~L4(자유 연주의 레벨 편집) */
static void vis_draw_env_op(int f, const fm_op_t *o, int mode, int opi)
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
        w[i] = 9.0f + 16.0f * fm_log2f(1.0f + t * 8.0f);     /* 로그 눈금: 아주 느린 속도(R 20 대)끼리도 폭이 달라 보인다 */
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
    {                                    /* 지금 소리의 엔벨로프 위치: 구간 안에서 레벨이 간 비율만큼 */
        float g, cur;
        int st;
        if (opi >= 0 && fm_probe(&eng, opi, &g, &cur, &st) && st < 5) {
            float x0, x1, fr = 0.5f, a = st < 3 ? lv[st] : lv[3], d = (st < 3 ? lv[st + 1] : lv[4]) - a;
            if (st == 4) {
                x0 = (float)px[3];
                x1 = (float)px[4];
            } else if (st == 3) {
                x0 = (float)px[4];
                x1 = (float)px[4] + w[3] * sc;
            } else {
                x0 = (float)px[st];
                x1 = (float)px[st + 1];
            }
            if (st != 4 && (d > 0.5f || d < -0.5f))
                fr = fm_clampf((cur - a) / d, 0.0f, 1.0f);
            cv_rect((int)(x0 + (x1 - x0) * fr) - 2, bot - (int)(cur * 0.5f) - 2, 5, 5, COL_OK);
        }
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

static void vis_draw_env(int f) { vis_draw_env_op(f, &L.l.patch.op[lesson_cur(&L.l)->vis_op], 0, lesson_cur(&L.l)->vis_op); }

static void vis_draw_algo(int f, const fm_patch_t *pt, unsigned hl)       /* hl: 강조할 오퍼레이터 비트 */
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
        if (hl >> i & 1u)
            cv_rect(bx - ALGO_BW / 2 - 2, by - 2, ALGO_BW + 4, b.h + 4, COL_TXT);
        cv_rect(bx - ALGO_BW / 2, by, ALGO_BW, b.h, c);
        {                                /* 소리가 나는 동안 오퍼레이터의 지금 출력 크기를 상자 왼쪽의 막대로(로그 눈금, 1/256 이하는 안 보임) */
            float g, lv_, t;
            int st, h;
            if (fm_probe(&eng, i, &g, &lv_, &st) && g > 0.0f) {
                t = (fm_log2f(g) + 8.0f) * (1.0f / 8.0f);
                h = (int)(fm_clampf(t, 0.0f, 1.0f) * (float)b.h);
                if (h > 0)
                    cv_rect(bx - ALGO_BW / 2 - 5, by + b.h - h, 3, h, COL_OK);
            }
        }
        ui_text_center(bx, algo_digit_y(f, by, b.h), f, n, COL_BG);
        if (i == fb) {                   /* 피드백 표시: 상자 옆의 작은 고리 */
            cv_rect(bx + 12, by + 2, 8, 1, COL_OK);
            cv_rect(bx + 19, by + 2, 1, 7, COL_OK);
            cv_rect(bx + 12, by + 8, 8, 1, COL_OK);
        }
    }
    cv_rect(8, VIS_Y + 72, 224, 1, COL_DIM);
}

/* ---- 기기 그림(둘러보기): 실제 기기의 배치를 작게 줄인 그림. 고른 부품을 주황으로 칠한다 ----
 * 이름·배치는 fm1-base 의 기기 그림(base/web/fm1panel.js)을 따른다. 실물과 같은지는 사용자 확인 항목 */
static const char *const PC_NAME[PC_N] = {"MASTER", "SELECT", "PRESETS", "ALGORITHM", "KNOB1", "KNOB2", "KNOB3", "KNOB4",
                                          "FX", "SEL", "ENV", "LFO", "EDIT", "GLO", "HOME", "SAVE", "ARP", "SEQ", "PLAY/STOP", "REC",
                                          "OCT-", "OCT+", "KEYS"};

static void panel_knob(int x, int y, int lit)
{
    uint16_t c = lit ? COL_ACC : COL_LINE;
    cv_rect(x - 3, y - 5, 7, 11, c);
    cv_rect(x - 5, y - 3, 11, 7, c);
    cv_rect(x - 1, y - 4, 3, 3, lit ? COL_BG : COL_PANEL);         /* 눈금 */
}

static void panel_btn(int x, int y, int w, int h, int lit)
{
    cv_rect(x, y, w, h, lit ? COL_TXT : COL_LINE);
    cv_rect(x + 1, y + 1, w - 2, h - 2, lit ? COL_ACC : COL_PANEL);
}

static void vis_draw_panel(int f, uint32_t hl)
{
    static const uint8_t LKX[4] = {32, 56, 32, 56}, LKY[4] = {43, 43, 65, 65};
    int i, n = 0, last = 0;
    for (i = 0; i < 4; i++)
        panel_knob(LKX[i], LKY[i], hl >> i & 1u);
    for (i = 0; i < 4; i++)
        panel_knob(145 + i * 23, 43, hl >> (PC_K1 + i) & 1u);
    for (i = 0; i < 12; i++)
        panel_btn(138 + (i % 6) * 14 + ((i % 6) > 2 ? 0 : 0), i < 6 ? 59 : 72, 12, 10, hl >> (PC_BTN0 + i) & 1u);
    panel_btn(24, 79, 18, 8, hl >> (PC_BTN0 + B_OCTDN) & 1u);
    panel_btn(46, 79, 18, 8, hl >> (PC_BTN0 + B_OCTUP) & 1u);
    cv_rect(75, 31, 53, 1, COL_LINE);                              /* 화면 */
    cv_rect(75, 31, 1, 50, COL_LINE);
    cv_rect(127, 31, 1, 50, COL_LINE);
    cv_rect(75, 80, 53, 1, COL_LINE);
    cv_rect(16, 101, 208, 10, hl >> PC_KEYS & 1u ? COL_ACC : COL_LINE);   /* 건반 */
    cv_rect(17, 102, 206, 8, hl >> PC_KEYS & 1u ? COL_TXT : COL_PANEL);
    for (i = 1; i < 16; i++)
        cv_rect(16 + i * 13, 102, 1, 8, hl >> PC_KEYS & 1u ? COL_ACC : COL_LINE);
    for (i = 0; i < PC_N; i++)
        if (hl >> i & 1u) {
            n++;
            last = i;
        }
    if (n == 1)                          /* 하나만 골랐으면 이름표를 붙인다 */
        ui_text_center(120, 83, f, PC_NAME[last], COL_ACC);
    else if (n >= 2 && n <= 4) {         /* 둘~넷: 이름을 이어서(K2 K3 K4, OCT- OCT+) */
        char b[40];
        int k = 0, j;
        for (i = 0; i < PC_N; i++)
            if (hl >> i & 1u) {
                if (k)
                    b[k++] = ' ';
                for (j = 0; PC_NAME[i][j]; j++)
                    b[k++] = PC_NAME[i][j];
            }
        b[k] = 0;
        ui_text_center(120, 83, f, b, COL_ACC);
    }
}

/* ---- 값 글자 ---- */
static const uint16_t KIND_NAME[K_N] = {S_N_ALGO, S_N_FB, S_N_TRANS, S_N_RATIO, S_N_LEVEL, S_N_DETUNE, S_N_VSENS,
                                       S_N_R1, S_N_R2, S_N_R3, S_N_R4, S_N_L1, S_N_L2, S_N_L3, S_N_L4};

static void value_fmt(int pid, int v, char *b)
{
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

static void value_text(const fm_patch_t *pt, int pid, char *b) { value_fmt(pid, lesson_param_get(pt, pid), b); }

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
        spec_hold_clear();
        L.lock_until = 0;
        L.skip_arm = L.skip_note = 0;
        L.master0 = (uint16_t)audio_master_q12;
        ui.toast = 0;
        ui.redraw = 1;
        learn_speak();
    }
    if (ev & LE_PATCH) {
        audio_set_patch(&L.l.patch);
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

static void groove_tut_open(void);                    /* groove_ui.c */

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

static void learn_open_at(int unit, int s)
{
    play.oct = 0;
    seq_cur = &L.l.patch;
    goto_screen(SC_STEP, 0);
    learn_apply(lesson_enter(&L.l, unit, s));
}

static void learn_start(int unit)
{
    const unit_t *u = lesson_unit(unit);
    int s = 0, k;
    for (; s < u->n; s++) {              /* 이어서: 풀지도 넘기지도 않은 첫 단계 */
        k = lesson_step_slot(unit, s);
        if (!step_bit(set.done, k) && !step_bit(set.skip, k))
            break;
    }
    if (s >= u->n)                       /* 다 다뤘으면 넘긴 첫 단계(다시 해 보기), 그것도 없으면 처음 */
        for (s = 0; s < u->n; s++) {
            k = lesson_step_slot(unit, s);
            if (!step_bit(set.done, k) && step_bit(set.skip, k))
                break;
        }
    if (s >= u->n)
        s = 0;
    learn_open_at(unit, s);
}

/* 수업 화면에서 쓰는 버튼: HOME, 소리를 들려줄 수 있으면 PLAY, 지금 단계의 목표가 누르기이면 그 버튼 */
static uint32_t learn_buttons(void)
{
    const step_t *s = lesson_cur(&L.l);
    uint32_t m = 1u << B_HOME;
    unsigned i;
    if (s->type != ST_PAGE || s->demo_note || s->a_note)
        m |= 1u << B_PLAY;
    for (i = 0; i < s->goal_n && s->type == ST_TRY && !L.l.solved; i++)
        if (L_GOALS[s->goal_first + i].kind == GK_BTN)
            m |= 1u << L_GOALS[s->goal_first + i].v;
    return m;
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
        if ((pressed & (1u << B_SEL)) && lesson_unit(L.l.unit)->next == U_NEXT_GTUT) {   /* 그루브박스 단원을 마치면 SEL 이 따라 하기를 연다(D56) */
            learn_leave(0);
            groove_tut_open();
        } else if (pressed & ((1u << B_SEL) | (1u << B_HOME))) {
            learn_leave(0);
        }
        return;
    }
    s = lesson_cur(&L.l);
    {                                    /* 둘러보기: 이 단계의 목표가 버튼·노브이면 눌림·돌림을 먼저 센다(SEL·HOME 은 이번 눌림이 목표에 쓰였으면 다른 일을 하지 않는다) */
        int b;
        for (b = 0; b < NB; b++)
            if ((pressed >> b & 1u) && (ev = lesson_button(&L.l, b)) != 0) {
                learn_apply(ev & ~LE_GOAL);
                ui.redraw = 1;
                if (b == B_SEL || b == B_HOME)
                    pressed &= ~(1u << b);
            }
        for (b = 0; b < NE; b++)
            if (b != EN_SELECT && enc[b] && (ev = lesson_turned(&L.l, b)) != 0) {
                learn_apply(ev & ~LE_GOAL);
                ui.redraw = 1;
            }
        if (sel_turn && (ev = lesson_turned(&L.l, EN_SELECT)) != 0) {
            learn_apply(ev & ~LE_GOAL);
            ui.redraw = 1;
            sel_turn = 0;
        }
    }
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
        int k = lesson_step_slot(L.l.unit, L.l.step);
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
        int k = lesson_step_slot(L.l.unit, L.l.step);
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
        int d = (int)audio_master_q12 - (int)L.master0;       /* MASTER 를 돌렸나(둘러보기의 목표) */
        if ((d >= 64 || d <= -64) && lesson_cur(&L.l)->type == ST_TRY && !L.l.solved) {
            learn_apply(lesson_master(&L.l) & ~LE_GOAL);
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
            int g = lesson_step_slot(u, k);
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
        else if (seq.side == side + 1)
            edge = COL_BLUE;                 /* 지금 들리는 쪽 */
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

    ui_header(f, str(u->title));
    /* 몇 번째 단계인지는 글자 대신 머리 줄 밑의 가는 막대로(오른쪽 위는 배터리 자리, D51) */
    cv_rect(8, 26, (SCR_W - 16) * (L.l.step + 1) / u->n, 2, COL_ACC);
    switch (s->type == ST_QUIZ ? 99 : s->visual) {
    case VIS_PANEL: vis_draw_panel(f, s->hl); break;
    case 99: draw_quiz_cards(f, s); break;
    default: live_draw(f); break;
    }
    if (s->type == ST_QUIZ)
        ui_para_p(8, 112, f, str(L.l.solved ? s->s_why : s->s_text), 224, 3, L.l.solved ? COL_OK : COL_TXT, LPITCH);
    else
        ui_para_p(8, 112, f, str(s->s_text), 224, s->type == ST_TRY ? 2 : 3, COL_TXT, LPITCH);
    if (s->type == ST_TRY) {             /* 노브 값: 이름표 · 지금 값 -> 목표(목표를 이루면 초록) */
        y = 156;
        for (i = 0; i < KN_N && shown < 3; i++) {
            int pid = s->knob[i], g, ok = 0, tg = -1;
            char lb[40], vb[40], *e;
            static const char *const TAG[KN_N] = {"KNOB1", "KNOB2", "KNOB3", "KNOB4", "ALGORITHM", "PRESETS"};
            if (!pid)
                continue;
            for (g = 0; g < (int)s->goal_n; g++)
                if (L_GOALS[s->goal_first + g].pid == pid) {
                    tg = g;
                    if ((L.l.goal_done >> g) & 1)
                        ok = 1;
                }
            label_text(pid, lb);
            value_text(&L.l.patch, pid, vb);
            if (tg >= 0 && !ok) {        /* 아직이면 "지금 -> 목표 이상" 으로 얼마나 남았는지 보인다 */
                const goal_t *gl = &L_GOALS[s->goal_first + tg];
                for (e = vb; *e; e++)
                    ;
                *e++ = ' ';
                *e++ = '-';
                *e++ = '>';
                *e++ = ' ';
                value_fmt(pid, gl->v, e);
                if (gl->kind != GK_EQ) {
                    const char *w = str(gl->kind == GK_GE ? S_N_GE : S_N_LE);
                    while (*e)
                        e++;
                    *e++ = ' ';
                    while (*w)
                        *e++ = *w++;
                    *e = 0;
                }
            }
            ui_text(ui_text(8, y, f, TAG[i], COL_ACC) + 8, y, f, lb, COL_TXT);
            ui_text_right(232, y, f, vb, ok ? COL_OK : COL_ACC);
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
            msg = str(s->demo_note || s->a_note ? S_H_PAGE : S_H_PAGE_NP);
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
    ui_footer(f, str(lesson_unit(L.l.unit)->next == U_NEXT_GTUT ? S_H_UNIT_DONE_GROOVE : S_H_UNIT_DONE));
}
