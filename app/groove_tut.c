/* SPDX-License-Identifier: MPL-2.0 */
/* 그루브박스 따라 하기(D56): 실제 그루브박스 화면 위에 안내를 얹고, 단계마다 시퀀서의 실제 상태(칸이 켜졌는지, 재생 중인지)로 판정한다.
 * 임시로 지금 패턴 자리를 비워 쓰고, 끝나면 원래 패턴을 되돌린다. 저장은 빈 칸에만 한다(저장해 둔 패턴을 덮어쓰지 않는다).
 * groove_ui.c 가 groove_toast 뒤에서 포함한다. */
enum { GTK_INFO, GTK_KEYS, GTK_LANE, GTK_TRACK, GTK_PLAY, GTK_SAVE };
typedef struct { uint8_t kind, arg; uint16_t need; uint16_t text; } gtstep_t;   /* KEYS: arg = 트랙<<4 | 레인, need = 켜야 할 칸(16비트). LANE: arg = 레인. TRACK: arg = 트랙 */
static const gtstep_t GT_STEPS[] = {
    {GTK_INFO, 0, 0, S_P_GT_INTRO},
    {GTK_KEYS, 0x00, 0x0101, S_P_GT_KICK},         /* 칸 1·9 */
    {GTK_PLAY, 0, 0, S_P_GT_PLAY1},
    {GTK_LANE, 1, 0, S_P_GT_LANE_SN},
    {GTK_KEYS, 0x01, 0x1010, S_P_GT_SNARE},        /* 칸 5·13 */
    {GTK_LANE, 2, 0, S_P_GT_LANE_HAT},
    {GTK_KEYS, 0x02, 0x4444, S_P_GT_HAT},          /* 칸 3·7·11·15 */
    {GTK_PLAY, 0, 0, S_P_GT_PLAY2},
    {GTK_TRACK, 1, 0, S_P_GT_BASS_SEL},
    {GTK_KEYS, 0x10, 0x0101, S_P_GT_BASS},         /* 칸 1·9 */
    {GTK_PLAY, 0, 0, S_P_GT_PLAY3},
    {GTK_SAVE, 0, 0, S_P_GT_SAVE},
    {GTK_INFO, 0, 0, S_P_GT_DONE},
};
#define GT_N ((int)(sizeof GT_STEPS / sizeof GT_STEPS[0]))
#define GT_FIRST_PLAY 2                    /* 이 단계부터 PLAY/STOP 을 언제든 쓸 수 있다 */

static struct {
    uint8_t on, step, arm, saved, restored, work, dest, nempty, last_solved, last_run;
    uint8_t empty[GV_NPAT];                /* 저장할 수 있는 빈 칸 번호 */
    uint8_t b_lane, b_track, b_mute, b_solo, b_chain;
    gpat_t bak;                            /* 시작할 때 이 자리에 있던 패턴 */
} gt;

static int gt_pat_empty(const gpat_t *p)
{
    int s, t;
    for (s = 0; s < GV_MAXSTEP; s++) {
        if (p->drum[s] & GV_LANE_MASK)
            return 0;
        for (t = 0; t < GV_NOTE_TRACKS; t++)
            if (p->n[t][s].len)
                return 0;
    }
    return 1;
}

static int gt_cells(int track, int lane)   /* 처음 16칸 중 켜진 칸(비트) */
{
    const gpat_t *p = gp();
    int s, m = 0;
    for (s = 0; s < 16; s++)
        if (track == 0 ? (p->drum[s] >> lane) & 1 : p->n[track - 1][s].len != 0)
            m |= 1 << s;
    return m;
}

static int gt_solved(void)
{
    const gtstep_t *g = &GT_STEPS[gt.step];
    switch (g->kind) {
    case GTK_KEYS: return gt_cells(g->arg >> 4, g->arg & 15) == g->need;
    case GTK_LANE: return ge.track == 0 && ge.lane == g->arg;
    case GTK_TRACK: return ge.track == g->arg;
    case GTK_PLAY: return grv.running != 0;
    case GTK_SAVE: return gt.saved || !gt.nempty;
    default: return 1;
    }
}

static int gt_diff(void)                   /* 눌러야 할 건반(켜야 하는데 꺼진 칸 + 꺼야 하는데 켜진 칸) */
{
    const gtstep_t *g = &GT_STEPS[gt.step];
    return g->kind == GTK_KEYS ? gt_cells(g->arg >> 4, g->arg & 15) ^ g->need : 0;
}

static void gt_restore_flags(void)
{
    grv.mute = gt.b_mute;
    grv.solo = gt.b_solo;
    grv.chain_on = gt.b_chain;
}

static void gt_pick_dest(int d)            /* 저장할 빈 칸을 d 칸 옮긴다 */
{
    int i = 0;
    while (i < gt.nempty && gt.empty[i] != gt.dest)
        i++;
    gt.dest = gt.empty[clamp(i + d, 0, gt.nempty - 1)];
    ui.redraw = 1;
}

static void gt_enter_step(void)
{
    gt.arm = 0;
    ge.msg = 0;
    if (GT_STEPS[gt.step].kind == GTK_SAVE) {
        int i;
        gt.nempty = 0;
        for (i = 0; i < GV_NPAT; i++)
            if (gt_pat_empty(i == gt.work ? &gt.bak : &grv.pat[i]))
                gt.empty[gt.nempty++] = (uint8_t)i;
        gt.dest = gt.nempty ? gt.empty[0] : gt.work;
    }
    ui.redraw = 1;
}

static void gt_start(void)
{
    gpat_t *p;
    if (grv.running)
        audio_groove_stop();
    gt.work = grv.cur;
    gt.bak = grv.pat[gt.work];
    gt.b_lane = ge.lane; gt.b_track = ge.track;
    gt.b_mute = grv.mute; gt.b_solo = grv.solo; gt.b_chain = grv.chain_on;
    grv.mute = grv.solo = 0;
    grv.chain_on = 0;
    grv.pending = -1;
    ge.rec = 0;
    p = &grv.pat[gt.work];
    groove_pat_clear(p);                   /* 빈 판: 박자는 110, 음색은 첫 예제의 것 */
    p->tempo = 110;
    p->kit = GROOVE_EX[0].kit;
    p->patch[0] = GROOVE_EX[0].patch[0]; p->patch[1] = GROOVE_EX[0].patch[1]; p->patch[2] = GROOVE_EX[0].patch[2];
    ge.page = GP_MAIN;
    ge.lane = 0;
    ge.cur = 0;
    groove_set_track(0);
    gt.step = 0; gt.saved = gt.restored = 0; gt.nempty = 0;
    gt.last_solved = 2; gt.last_run = 2;
    gt.on = 1;
    gt_enter_step();
}

static void gt_end(void)                   /* 그만두기·끝: 원래 패턴과 설정을 되돌린다(저장은 이미 한 것만 남는다) */
{
    if (!gt.on)
        return;
    audio_groove_stop();
    if (!gt.restored)
        grv.pat[gt.work] = gt.bak;
    gt_restore_flags();
    ge.lane = gt.b_lane;
    groove_set_track(gt.b_track);
    ge.cur = 0;
    ge.msg = 0;
    gt.on = 0;
    ui.redraw = 1;
}
static void gt_abort(void) { gt_end(); }

static void gt_commit(void)                /* 만든 패턴을 빈 칸에 저장하고 그 칸을 고른다 */
{
    if (!gt.nempty || gt.saved)
        return;
    audio_groove_stop();
    if (gt.dest != gt.work) {
        grv.pat[gt.dest] = grv.pat[gt.work];
        grv.pat[gt.work] = gt.bak;
        gt.restored = 1;
    }
    gt_restore_flags();                    /* 저장되는 설정은 사용자의 것 */
    grv.cur = gt.dest;
    grv.pending = -1;
    grv.step = 0;
    groove_save();
    gt.saved = 1;
    groove_toast(1);
}

static void gt_apply(void)                 /* 넘기기: 이 단계가 시키는 일을 대신 해 준다 */
{
    const gtstep_t *g = &GT_STEPS[gt.step];
    gpat_t *p = gp();
    int s;
    switch (g->kind) {
    case GTK_KEYS: {
        int tr = g->arg >> 4, ln = g->arg & 15;
        for (s = 0; s < 16; s++) {
            int on = g->need >> s & 1;
            if (tr == 0) {
                if (on)
                    p->drum[s] |= (uint8_t)(1u << ln);
                else
                    p->drum[s] &= (uint8_t)~(1u << ln);
                if (!(p->drum[s] & GV_LANE_MASK))
                    p->drum[s] = 0;
            } else {
                gstep_t *n = &p->n[tr - 1][s];
                if (on) {
                    n->note = ge.tnote[tr - 1];
                    n->vel = 96;
                    n->len = 1;
                } else {
                    n->len = 0;
                }
            }
        }
        break;
    }
    case GTK_LANE: ge.lane = g->arg; break;
    case GTK_TRACK: groove_set_track(g->arg); break;
    case GTK_PLAY:
        if (!grv.running)
            audio_groove_start();
        break;
    case GTK_SAVE: gt_commit(); break;
    default: break;
    }
    ui.redraw = 1;
}

static void gt_input(uint32_t pressed, int32_t sel_turn, const int32_t *enc)
{
    const gtstep_t *g = &GT_STEPS[gt.step];
    if (pressed & (1u << B_SEL)) {
        if (gt_solved()) {
            if (gt.step >= GT_N - 1) {
                gt_end();
                return;
            }
            gt.step++;
            gt_enter_step();
            return;
        }
        if (gt.arm) {                      /* 한 번 더: 대신 해 준다(다음 단계로는 SEL 을 또 눌러야 간다) */
            gt.arm = 0;
            ge.msg = 0;
            gt_apply();
        } else {
            gt.arm = 1;
            groove_toast(4);
        }
        ui.redraw = 1;
        return;
    }
    if ((pressed & (1u << B_PLAY)) && gt.step >= GT_FIRST_PLAY) {
        if (grv.running)
            audio_groove_stop();
        else
            audio_groove_start();
        ui.redraw = 1;
    }
    if ((pressed & (1u << B_SAVE)) && g->kind == GTK_SAVE)
        gt_commit();
    if (g->kind == GTK_LANE && enc[EN_K1]) {
        ge.lane = (uint8_t)clamp(ge.lane + (int)enc[EN_K1], 0, 5);
        ui.redraw = 1;
    }
    if (g->kind == GTK_TRACK && sel_turn)
        groove_set_track(clamp((int)ge.track + sel_turn, 0, 3));
    if (g->kind == GTK_SAVE && !gt.saved && gt.nempty && enc[EN_ALGO])
        gt_pick_dest((int)enc[EN_ALGO]);
}

static uint32_t gt_buttons(void)           /* 이 단계에서 쓰는 버튼(SEL 은 active_buttons 가 이미 넣는다) */
{
    uint32_t m = 1u << B_HOME;
    if (gt.step >= GT_FIRST_PLAY)
        m |= 1u << B_PLAY;
    if (GT_STEPS[gt.step].kind == GTK_SAVE && gt.nempty && !gt.saved)
        m |= 1u << B_SAVE;
    return m;
}

static void gt_frame(void)                 /* 매 프레임: 판정이 바뀌었거나 재생이 켜지고 꺼지면 다시 그린다 */
{
    int s = gt_solved();
    if (s != gt.last_solved || grv.running != gt.last_run) {
        gt.last_solved = (uint8_t)s;
        gt.last_run = grv.running;
        ui.redraw = 1;
    }
}
