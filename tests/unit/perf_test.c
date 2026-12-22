/* SPDX-License-Identifier: MPL-2.0 */
/* 연주 보조 순수 함수 시험: 세기 곡선, 음계 고정(가장 가까운 음), 한 손가락 화음 */
#include "t.h"
#include "../../app/play/perf.c"

int main(void)
{
    int out[4], n, note;
    /* 세기 곡선: 보통은 그대로, 부드러움은 위로, 세게는 아래로, 고정은 100 */
    CHECK_EQ(perf_vel(VC_NORMAL, 64), 64);
    CHECK(perf_vel(VC_SOFT, 32) > 32 && perf_vel(VC_SOFT, 32) <= 127);
    CHECK(perf_vel(VC_HARD, 96) < 96);
    CHECK_EQ(perf_vel(VC_FIXED, 3), 100);
    CHECK_EQ(perf_vel(VC_FIXED, 127), 100);
    CHECK_EQ(perf_vel(VC_NORMAL, 0), 1);
    CHECK_EQ(perf_vel(VC_SOFT, 127), 127);
    CHECK_EQ(perf_vel(VC_HARD, 127), 127);
    { int v, ok = 1; for (v = 1; v < 127; v++) if (perf_vel(VC_SOFT, v + 1) < perf_vel(VC_SOFT, v) || perf_vel(VC_HARD, v + 1) < perf_vel(VC_HARD, v)) ok = 0; CHECK(ok); }
    /* 음계 고정: C 장음계에서 C#(61)은 아래 C(60)로(같은 거리면 낮은 쪽), D#(63)은 D(62)로, 흰건반은 그대로 */
    CHECK_EQ(perf_snap(SCL_MAJOR, 0, 61), 60);
    CHECK_EQ(perf_snap(SCL_MAJOR, 0, 63), 62);
    CHECK_EQ(perf_snap(SCL_MAJOR, 0, 66), 65);
    CHECK_EQ(perf_snap(SCL_MAJOR, 0, 64), 64);
    CHECK_EQ(perf_snap(SCL_OFF, 0, 61), 61);
    /* 5음 장조(C D E G A): F(65)는 E(64)로(E 가 한 칸), B(71)는 위 C(72)로(한 칸) */
    CHECK_EQ(perf_snap(SCL_PENT_MAJ, 0, 65), 64);
    CHECK_EQ(perf_snap(SCL_PENT_MAJ, 0, 71), 72);
    /* 근음을 바꾸면 음계도 따라간다: D 장음계에서 F(65)는 F#(66) 아니면 E(64)? 같은 거리 → 낮은 E(64) */
    CHECK_EQ(perf_snap(SCL_MAJOR, 2, 65), 64);
    { int nt, ok = 1;                       /* 어떤 음이든 결과는 음계 안의 음이고 원래 음과 한 칸 이내(장음계) */
      for (nt = 24; nt < 100; nt++) { int r = perf_snap(SCL_MAJOR, 7, nt); if (!perf_in_scale(SCL_MAJOR, 7, r) || r - nt > 1 || nt - r > 1) ok = 0; }
      CHECK(ok); }
    CHECK_EQ(perf_in_scale(SCL_BLUES, 0, 66), 1);
    CHECK_EQ(perf_in_scale(SCL_BLUES, 0, 62), 0);
    /* 한 손가락 화음 */
    n = perf_chord(PCH_MAJOR, 60, out); CHECK_EQ(n, 3); CHECK_EQ(out[0], 60); CHECK_EQ(out[1], 64); CHECK_EQ(out[2], 67);
    n = perf_chord(PCH_MINOR, 60, out); CHECK_EQ(n, 3); CHECK_EQ(out[1], 63);
    n = perf_chord(PCH_SEVENTH, 60, out); CHECK_EQ(n, 4); CHECK_EQ(out[3], 70);
    n = perf_chord(PCH_NONE, 60, out); CHECK_EQ(n, 1);
    n = perf_chord(PCH_SEVENTH, 120, out); CHECK_EQ(n, 3);   /* 127 을 넘는 음은 뺀다(120+10 = 130) */
    /* 저장하는 연주 설정(D55): 처음 값은 올바르고, 범위를 벗어난 값·다른 이름표는 거른다 */
    {
        perf_cfg_t c, d;
        uint8_t *raw = (uint8_t *)&c;
        unsigned i;
        perf_cfg_default(&c);
        CHECK(perf_cfg_valid(&c, 4));
        CHECK_EQ(c.arate, 3); CHECK_EQ(c.aoct, 1); CHECK_EQ(c.transpose, 0);
        d = c;
        CHECK(perf_cfg_eq(&c, &d));
        d.transpose = 7;
        CHECK(!perf_cfg_eq(&c, &d));
        d = c; d.chord = 1; CHECK(!perf_cfg_eq(&c, &d));
        d = c; d.aoct = 4; CHECK(perf_cfg_valid(&d, 4)); CHECK(!perf_cfg_eq(&c, &d));
        d = c; d.magic ^= 1u; CHECK(!perf_cfg_valid(&d, 4));
        d = c; d.transpose = 13; CHECK(!perf_cfg_valid(&d, 4));
        d = c; d.transpose = -13; CHECK(!perf_cfg_valid(&d, 4));
        d = c; d.transpose = -12; CHECK(perf_cfg_valid(&d, 4));
        d = c; d.vcurve = VC_N; CHECK(!perf_cfg_valid(&d, 4));
        d = c; d.scale = SCL_N; CHECK(!perf_cfg_valid(&d, 4));
        d = c; d.root = 12; CHECK(!perf_cfg_valid(&d, 4));
        d = c; d.chord = PCH_N; CHECK(!perf_cfg_valid(&d, 4));
        d = c; d.amode = 4; CHECK(!perf_cfg_valid(&d, 4));
        d = c; d.arate = 8; CHECK(!perf_cfg_valid(&d, 4));
        d = c; d.aoct = 0; CHECK(!perf_cfg_valid(&d, 4));
        d = c; d.aoct = 5; CHECK(!perf_cfg_valid(&d, 4));
        for (i = 0; i < sizeof c; i++) raw[i] = 0xFF;          /* 지워진 플래시 */
        CHECK(!perf_cfg_valid(&c, 4));
        for (i = 0; i < sizeof c; i++) raw[i] = 0;
        CHECK(!perf_cfg_valid(&c, 4));
    }
    note = 0; (void)note;
    return t_done("perf_test");
}
