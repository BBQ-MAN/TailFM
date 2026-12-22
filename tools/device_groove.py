#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""실기기 그루브박스·상단 줄 측정(시험 빌드 tools/build_test_fw.sh 필요, mido+python-rtmidi 가 있는 파이썬으로).

  device_groove.py OUT [--skip-popup] [--part examples|heavy|timing|gtut ...]

  - 저장 상태(언어·진도·연주 설정)와 배터리 원시값을 읽기만 한다. 진도·설정을 지우지 않고, 패턴을 저장하지도 않는다(예제는 작업 칸에만 불러온다).
  - 볼륨 팝업: MASTER 를 원격으로 움직여 팝업이 뜨고 사라지는지 본다.
  - 예제 14곡을 틀고 건반 8개를 함께 눌러 CPU·끊김(xrun)·박자 밀림(칸 진행)을 재고, USB 오디오로 녹음한다.
  - heavy: 화음·리드 줄을 골라 건반 8개를 누른 채(가장 무거운 경우) 같은 것을 잰다.
  - timing: 16칸 하이햇(120 BPM)을 녹음해 칸 간격을 잰다. gtut: 비트 따라 만들기를 저장 직전까지 따라 하고 HOME 으로 그만둔다
    (build/sim_gen/gtut_ko.txt 의 B 부분: ./verify.sh 를 한 번 돌리면 생긴다).
  작업 칸(RAM)의 패턴은 시험 것으로 바뀐다: 기기를 껐다 켜면 저장된 것으로 돌아온다.
  끝나면(중간에 멈춰도) 원격 고정을 모두 풀어 손잡이와 건반을 돌려준다."""
import argparse
import json
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import device_run as D  # noqa: E402

KEYS = (16, 18, 20, 21, 22, 23, 25, 26)          # 0~15 는 박자 칸 버튼이라 손으로 치는 16~26 에서 고른다
TO_GROOVE_ROW = 2                                 # 메뉴의 세 번째 줄


def tap(d, b, wait=0.15):
    d._safe("run", ["tap", b])
    time.sleep(wait)


def turn(d, k, n, wait=0.15):
    d._safe("run", ["turn", k, str(n)])
    time.sleep(wait)


def cpu_window(d, secs):
    x0, cs, t0 = d.q("xrun"), [], time.time()
    while time.time() - t0 < secs:
        c = d.q("cpu")
        if c is not None:
            cs.append(c)
        time.sleep(0.12)
    return {"cpu_avg": round(sum(cs) / max(len(cs), 1), 1), "cpu_max": max(cs, default=None), "xrun": (d.q("xrun") or 0) - (x0 or 0), "n": len(cs)}


def load_example(d, i):
    tap(d, "EDIT")
    turn(d, "SELECT", -20)
    if i:
        turn(d, "SELECT", i)
    tap(d, "SEL", 0.3)


def pick_track(d, t):
    turn(d, "SELECT", t - (d.q("g_track") or 0))
    return d.q("g_track")


def heavy(d):
    """무거운 예제 + 화음·리드 줄에서 건반 8개. 끊김은 1 이라도 있으면 드러난다"""
    res = {}
    for i in (1, 3, 5, 7, 11):                        # 앞 측정에서 CPU 가 높던 예제(0 부터)
        load_example(d, i)
        for t in (2, 3):
            got = pick_track(d, t)
            tap(d, "PLAY", 0.4)
            for k in KEYS:
                d._safe("run", ["key", str(k), "down"])
            time.sleep(0.2)
            r = cpu_window(d, 4.0)
            for _ in range(12):                        # 빠르게 다시 치기(음을 빼앗는 경우)
                for k in KEYS[:4]:
                    d._safe("run", ["tapkey", str(k)])
            r2 = cpu_window(d, 1.0)
            for k in KEYS:
                d._safe("run", ["key", str(k), "up"])
            tap(d, "PLAY", 0.4)
            res[f"예제{i + 1}/{'화음' if t == 2 else '리드'}"] = {"track": got, **r, "retrig_xrun": r2["xrun"], "retrig_cpu": r2["cpu_max"]}
            d.log(f"무거운 경우 예제 {i + 1} 줄 {got}: " + json.dumps(res[f"예제{i + 1}/{'화음' if t == 2 else '리드'}"]))
    return res


def timing(d):
    turn(d, "ALGO", 15)
    pick_track(d, 0)
    turn(d, "K1", 2 - (d.q("g_lane") or 0))
    for k in range(16):
        if not d.q(f"gl2.{k}"):
            d._safe("run", ["key", str(k), "down"])
            time.sleep(0.05)
            d._safe("run", ["key", str(k), "up"])
            time.sleep(0.05)
    on = [d.q(f"gl2.{k}") for k in range(16)]
    d.log(f"박자 시험: 칸 {on}, 패턴 {d.q('g_pat')}, BPM {d.q('g_bpm')}, 스윙 {d.q('g_swing')}")
    d.wav("g_timing.wav")
    tap(d, "PLAY", 12.0)
    tap(d, "PLAY", 0.3)
    d.wavstop()


def gtut(d):
    lines = (D.ROOT / "build" / "sim_gen" / "gtut_ko.txt").read_text(encoding="utf-8").split("# --- B:")[1].split("tap SAVE")[0].splitlines()[1:]
    ctx, n = D.Ctx(), 0
    d.to_screen(D.TO_MENU)
    time.sleep(0.4)
    h0 = d.q("g_hash")
    turn(d, "SELECT", 3 - (d.q("cursor") or 0))
    first = True
    for ln in lines:
        w = ln.split()
        if not w or w[0] in ("mark_hash",) or w[0].startswith("#") or (w[0] == "expect" and w[1].startswith("g_same")):
            continue
        if first and w[0] == "turn":                   # 메뉴 줄은 위에서 이미 골랐다
            first = False
            continue
        if w[0] == "expect":
            n += 1
            time.sleep(0.05)
        d.run(w, ctx)
    tap(d, "HOME", 0.4)
    r = {"checks": n, "fails": ctx.fails, "notes": ctx.notes, "hash_same": d.q("g_hash") == h0, "gt_on_after": d.q("gt_on")}
    d.log("비트 따라 만들기: " + json.dumps(r, ensure_ascii=False))
    return r


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("out")
    ap.add_argument("--skip-popup", action="store_true")
    ap.add_argument("--part", nargs="+", default=["examples", "heavy", "timing", "gtut"], choices=["examples", "heavy", "timing", "gtut"])
    a = ap.parse_args()
    out = Path(a.out)
    out.mkdir(parents=True, exist_ok=True)
    res = {}
    with open(out / "groove.log", "w", encoding="utf-8") as logf:
        d = D.Device(out, "TailFM FM-1", True, logf, 2000)
        try:
            names = ("lang", "screen", "done", "skipped", "pf_trans", "pf_scale", "pf_vc", "pf_chord", "pf_hold", "pf_arp", "user_n", "preset_n",
                     "batt_raw", "batt_pct", "batt_chg", "batt_usb", "batt_warn", "knob", "vol_pct", "bt_on", "cpu", "xrun")
            res["state"] = {n: d.q(n) for n in names}
            d.log("상태: " + json.dumps(res["state"], ensure_ascii=False))
            time.sleep(1.5)
            d.shot("r4_first.png")
            if res["state"]["lang"] in (None, -1):
                tap(d, "SEL", 0.5)                  # 언어를 아직 안 골랐으면 첫 줄(한국어)
            d.to_screen(D.TO_MENU)
            time.sleep(0.6)
            d.shot("r4_menu.png")
            if not a.skip_popup:
                pop = []
                for v in (1000, 3000, 0, 4096, 2000):
                    d._safe("run", ["master", str(v)])
                    time.sleep(0.35)
                    on = {"set": v, "on": d.q("vol_on"), "pct": d.q("vol_pct")}
                    d.shot(f"r4_vol_{v}.png")
                    time.sleep(1.8)
                    on["after"] = d.q("vol_on")
                    pop.append(on)
                n = 0
                t0 = time.time()
                while time.time() - t0 < 10:        # 가만히 있을 때 저절로 뜨는가(원격 고정 상태)
                    n += 1 if d.q("vol_on") else 0
                    time.sleep(0.2)
                res["popup"] = {"steps": pop, "idle_seen": n}
                d.log("팝업: " + json.dumps(res["popup"]))
            d.to_screen(D.TO_MENU)
            time.sleep(0.4)
            cur = d.q("cursor") or 0
            turn(d, "SELECT", TO_GROOVE_ROW - cur)
            tap(d, "SEL", 0.6)
            d.log(f"그루브박스 화면 {d.q('screen')}")
            if d.q("screen") != 13:
                raise SystemExit("그루브박스로 들어가지 못했다")
            d.shot("r4_groove.png")
            res["examples"] = {}
            for i in range(14 if "examples" in a.part else 0):
                load_example(d, i)
                bpm, ln = d.q("g_bpm"), d.q("g_len")
                if i in (0, 3, 12):
                    d.wav(f"r4_ex{i + 1:02d}.wav")
                tap(d, "PLAY", 0.6)
                if i == 0:
                    d.shot("r4_groove_play.png")
                r = {"bpm": bpm, "len": ln, "play": cpu_window(d, 3.0)}
                for k in KEYS:
                    d._safe("run", ["key", str(k), "down"])
                time.sleep(0.4)
                r["voices"] = d.q("voices")
                r["play_keys8"] = cpu_window(d, 3.0)
                for k in KEYS:
                    d._safe("run", ["key", str(k), "up"])
                r["running"] = d.q("g_run")
                tap(d, "PLAY", 0.3)
                d.wavstop()
                res["examples"][i + 1] = r
                d.log(f"예제 {i + 1:2d}: " + json.dumps(r))
            if "heavy" in a.part:
                res["heavy"] = heavy(d)
            if "timing" in a.part:
                timing(d)
            tap(d, "HOME", 0.3)
            if "gtut" in a.part:
                res["gtut"] = gtut(d)
            res["after"] = {n: d.q(n) for n in ("screen", "xrun", "batt_raw", "batt_pct", "batt_chg")}
            d.log("끝: " + json.dumps(res["after"]))
        finally:
            for k in range(27):
                d._safe("run", ["key", str(k), "up"])
            (out / "groove.json").write_text(json.dumps(res, ensure_ascii=False, indent=1), encoding="utf-8")
            (out / "groove_stats.txt").write_text(d.stats(), encoding="utf-8")
            d.close()


if __name__ == "__main__":
    main()
    sys.stdout.flush()
    import os
    os._exit(0)                                   # (CoreMIDI 의 포트 닫기가 가끔 안 돌아온다: device_run.py 와 같다)
