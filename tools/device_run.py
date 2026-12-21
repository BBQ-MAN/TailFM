#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""실기기에서 체감 시험 스크립트를 돌린다(시뮬레이터와 같은 스크립트: tools/experience.py gen 이 만든 것).

  device_run.py SCRIPT OUT [--dry-run] [--audio-device NAME] [--no-mirror] [--perf] [--perf-only]

  기기: FM1B_MIRROR=1 로 만든 시험 빌드(화면 미러 + USB 오디오 + 시험용 SysEx, `FM1B_MIRROR=1 ./build.sh fw`)가 깔려 있어야 한다.
  - 버튼·건반·노브: base/tools/fm1_remote.py (USB-MIDI). 화면 사진: base/tools/fm1_mirror.py 의 미러 스트림(스크립트 내내 켜 두고 shot 때
    현재 화면을 PNG 로 쓴다). 소리: ffmpeg avfoundation 으로 기기의 USB 오디오("TailFM FM-1")를 wav ~ wavstop 사이에 녹음한다.
  - `expect 이름 값` 은 기기의 앱 상태를 시험용 SysEx(F0 7D 54 46 05 이름 F7, app/app.c app_sysex)로 읽어 시뮬레이터와 똑같이 확인한다.
    screen_has/screen_not, midi, ble, reboot 은 기기에서 읽을 수 없어 건너뛴다(세어서 마지막에 알린다).
  - **사람이 기기를 만져도 한 단계만 잃는다**: 스크립트의 `#@step` 표시마다 단계 하나를 따로 돌린다. 시작 전에 기기 상태(화면·단원·단계)를 읽어
    기대와 다르면 SysEx 로 그 단계로 옮겨(복구) 시작하고, 단계가 실패하면 처음 상태로 되돌려 한 번 더 한다. 그래도 안 되면 그 단계를
    "실패"(시작 상태는 맞았는데 목표가 안 이뤄짐) 또는 "어긋남"(복구해도 시작 상태가 안 맞음)으로 기록하고 다음 단계로 간다.
    시작할 때는 진도·설정을 지우고 언어 선택 화면에서 출발한다. 결과: OUT/steps.json, OUT/device_run.log.
  - MIDI 클라이언트를 못 만들면(설치 직후 MIDIServer 가 다시 뜨는 중: RtMidiError -304 등) 몇 초 간격으로 다시 시도한다.
  - 끝나면 기기의 개발용 읽기(`fm1_remote log`)에서 오디오 부하·끊김·그리는 시간 줄을 OUT/device_stats.txt 에 적는다.
  - --perf: 스크립트 뒤에 CPU·끊김·그리는 시간·화면 움직임을 잰다(OUT/perf.json). --perf-only: 그것만.
  - 파이썬은 mido+python-rtmidi 가 있는 것(기기용 가상환경)으로 돌린다. 측정 결과는 `tools/experience.py check OUT` 으로 같은 기준표에 대 본다.
  --dry-run: 기기·ffmpeg 없이 스크립트의 명령만 해석해 세어 본다(알 수 없는 명령이 있으면 실패). 이것만 호스트에서 시험된다."""
import argparse
import contextlib
import io
import json
import os
import re
import signal
import subprocess
import sys
import threading
import time
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SUPPORTED = {"listen", "wait", "tap", "press", "release", "turn", "key", "master", "wav", "wavstop", "shot", "zoom", "expect"}
SKIPPED = {"screen_has", "screen_not", "midi", "ble", "reboot"}
SX = [0x7D, 0x54, 0x46]            # 시험용 SysEx(app/app.c app_sysex)
SC_LEARN, SC_FREE, SC_STEP, SC_UDONE, SC_CHAL = 2, 3, 7, 8, 9          # 앱의 화면 번호(app.c enum)
TO_MENU, TO_LIST, TO_FREE, TO_CHAL = 0, 1, 2, 3                          # 시험용 SysEx 3 번의 목적지(화면 번호와 다르다)
MASTER_DEFAULT = 2000      # 시험 동안 MASTER(0..4096)를 원격으로 고정하는 값(스피커로 듣기에 불쾌하지 않은 크기). 끝나면 반드시 손잡이로 돌려준다(close)


def parse(path):
    """(줄 번호, 낱말들) 목록. `#@...` 표시는 낱말 목록의 첫 낱말이 '#@step' 같은 것으로 남는다"""
    cmds = []
    for n, raw in enumerate(Path(path).read_text(encoding="utf-8").splitlines(), 1):
        line = raw.strip()
        if line.startswith("#@"):
            cmds.append((n, line.split()))
            continue
        if not line or line.startswith("#"):
            continue
        w = line.split()
        if w[0] not in SUPPORTED | SKIPPED:
            raise SystemExit(f"{path}:{n}: 알 수 없는 명령 '{w[0]}'")
        cmds.append((n, w))
    return cmds


def blocks(cmds):
    """표시(#@unit/#@step/#@unitend/#@free)마다 끊은 덩어리 [(종류, 표시 낱말, 명령들)]. 표시 앞은 'pre'"""
    out, cur = [], ["pre", [], []]
    for n, w in cmds:
        if w[0].startswith("#@"):
            out.append(tuple(cur))
            cur = [w[0][2:], w[1:], []]
        else:
            cur[2].append((n, w))
    out.append(tuple(cur))
    return out


def retry(fn, what, tries=15, wait=3.0, log=print):
    """MIDI 를 여는 일: 설치 직후에는 MIDIServer 가 아직 뜨는 중이라 실패할 수 있다. 몇 초 간격으로 다시"""
    err = None
    for k in range(tries):
        try:
            return fn()
        except (Exception, SystemExit) as e:        # RtMidiError, 포트 없음(SystemExit)
            err = e
            log(f"device_run: {what} 실패({k + 1}/{tries}): {e}")
            time.sleep(wait)
    raise SystemExit(f"device_run: {what} 를 열지 못했다: {err}")


class Ctx:
    """한 덩어리를 도는 동안 모인 것: 실패한 확인, 메모"""

    def __init__(self):
        self.fails, self.notes = [], []


class Device:
    def __init__(self, out, audio_device, mirror=True, logf=None, master=MASTER_DEFAULT):
        sys.path.insert(0, str(ROOT / "base" / "tools"))
        import fm1_remote as R
        self.R = R
        self.out = Path(out)
        self.logf = logf
        self.remote = retry(R.FM1, "MIDI 연결", log=self.log)
        self.ff = None
        self.audio_device = audio_device
        self.scr = None
        self.mirror_ok = False
        self.skipped = Counter()
        self.perf = []                       # shot 때마다 잰 (태그, 파일, cpu %, xrun)
        self.cur_tag = ""
        self.grp0, self.deadline = None, None
        self.master_level = master
        self.set_master()
        if mirror:
            self._mirror_start()

    def log(self, msg):
        print(msg, flush=True)
        if self.logf:
            self.logf.write(msg + "\n")
            self.logf.flush()

    def _safe(self, name, *a):
        """FM1 의 메서드 호출: 포트가 잠깐 사라지면 다시 연결해 한 번 더"""
        try:
            return getattr(self.remote, name)(*a)
        except Exception as e:                # noqa: BLE001 (rtmidi 의 오류 종류가 여러 가지)
            self.log(f"device_run: MIDI 오류({e}), 다시 연결")
            self.remote = retry(self.R.FM1, "MIDI 다시 연결", log=self.log)
            return getattr(self.remote, name)(*a)

    # ---- 화면 미러: 스트림을 계속 받아 현재 화면을 들고 있다 ----
    def _mirror_start(self):
        import fm1_install as I
        import fm1_backup as B
        import fm1_mirror as M
        self.M, self.B = M, B
        dev = retry(lambda: B.find(I.MidoBackend(), None, B.ANY), "미러 연결", log=self.log)
        self.link = dev.link
        self.scr = M.Screen()
        self.lock = threading.Lock()
        self.stop = False
        self.keep = True                                  # 거울을 켜 둔다(6 초마다 확인 신호가 없으면 기기가 거울을 끈다: base/device/mirror.c MR_TIMEOUT_MS)
        self.link.drain()
        self.link.send(B.frame(M.MR_REQ, b"\x02"))
        self.th = threading.Thread(target=self._pump, daemon=True)
        self.th.start()
        self.mirror_ok = True

    def _pump(self):
        t_keep = time.time()
        while not self.stop:
            if self.keep and time.time() - t_keep > 2.0:
                self.link.send(self.B.frame(self.M.MR_REQ, b"\x01"))      # 확인 신호(keep-alive)
                t_keep = time.time()
            pkt = self.link.read(0.05)
            if pkt is not None:
                with self.lock:
                    self.scr.frame(pkt)

    def mirror_set(self, on):
        """거울 켜기·끄기(CPU 비용을 재려고). 끄면 기기는 화면을 보내지 않는다"""
        self.keep = bool(on)
        self.link.send(self.B.frame(self.M.MR_REQ, b"\x02" if on else b"\x00"))
        time.sleep(0.5)

    def shot(self, name):
        if not self.mirror_ok:
            return
        with self.lock:
            self.scr.png(str(self.out / name), 1)
        self.perf.append((self.cur_tag, name, self.q("cpu"), self.q("xrun")))

    def snapshot(self):
        with self.lock:
            return list(self.scr.px), self.scr.frames

    # ---- 소리 녹음 ----
    def _find_audio(self):
        r = subprocess.run(["ffmpeg", "-f", "avfoundation", "-list_devices", "true", "-i", ""], capture_output=True, text=True)
        for line in (r.stderr or "").splitlines():
            m = re.search(r"\[(\d+)\] (.*)", line)
            if m and self.audio_device in m.group(2):
                return m.group(1)
        raise SystemExit(f"ffmpeg 가 오디오 장치 '{self.audio_device}' 를 못 찾았다(USB 오디오가 켜진 시험 빌드인가?)")

    def quiet(self, secs=6.0):
        """소리가 다 멎을 때까지(울리는 음 0). 단계에 들어오면 앱이 시범을 저절로 들려 주는데, 그 끝이 녹음 앞에 묻으면 A·B 소리를 잘못 가른다"""
        t0 = time.time()
        while time.time() - t0 < secs:
            v = self.q("voices", tries=1)
            if v == 0:
                break
            time.sleep(0.1)
        time.sleep(0.15)

    def wav(self, name):
        self.wavstop()
        self.quiet()
        idx = self._find_audio()
        self.ff = subprocess.Popen(["ffmpeg", "-loglevel", "error", "-y", "-f", "avfoundation", "-i", f":{idx}", "-ac", "2", "-ar", "44100",
                                    str(self.out / name)], stdin=subprocess.PIPE)
        path = self.out / name
        t0 = time.time()
        while time.time() - t0 < 5.0 and (not path.exists() or path.stat().st_size < 40000):   # 녹음이 실제로 시작할 때까지(avfoundation 시작이 0.5~2 초 걸려 앞 소리가 잘렸다)
            time.sleep(0.05)
        time.sleep(0.1)

    def wavstop(self):
        if self.ff:
            try:
                self.ff.communicate(b"q", timeout=5)
            except subprocess.TimeoutExpired:
                self.ff.send_signal(signal.SIGINT)
                self.ff.wait(timeout=5)
            self.ff = None

    def set_master(self):
        self._safe("run", ["master", str(self.master_level)])

    # ---- 앱 상태 읽기·옮기기(시험용 SysEx) ----
    def sx(self, *b):
        self._safe("sysex", SX + list(b))

    def q(self, name, tries=3):
        """앱 상태 하나(app_expect 의 이름). 읽을 수 없으면 None"""
        for _ in range(tries):
            self.sx(5, *[ord(c) for c in name])
            fr = self.remote.frames(SX, 0.6, until=lambda f: bool(f) and f[0] == 0x10 and f[1:].decode("latin1").startswith(name + "="))
            for f in reversed(fr):
                t = f[1:].decode("latin1") if f and f[0] == 0x10 else ""
                if t.startswith(name + "="):
                    v = t.split("=", 1)[1]
                    return None if v == "?" else int(v)
        return None

    def state(self):
        return {k: self.q(k) for k in ("screen", "unit", "step", "solved")}

    def reset(self, lang):
        """진도·설정을 지우고 언어를 고른 채 메뉴로. lang None: 언어 선택 화면에서(처음 켠 상태)"""
        self.sx(1, 0x7F if lang is None else lang)
        time.sleep(0.4)

    def goto(self, u, s):
        self.sx(2, u, s)
        time.sleep(0.4)

    def to_screen(self, sc, cur=0):
        self.sx(3, sc, cur)
        time.sleep(0.3)

    def free_reset(self):
        """자유 연주의 고른 음색·오퍼레이터를 처음(0 번)으로: 앞 시험이 남긴 것을 지운다(새 빌드는 reset 이 지우지만 옛 빌드에서도 같은 출발이 되게)"""
        self.to_screen(TO_FREE, 0)
        p, op = self.q("preset"), self.q("fr_op")
        if p:
            self._safe("run", ["turn", "PRESET", str(-p)])
        if op:
            self._safe("run", ["turn", "SELECT", str(-op)])
        time.sleep(0.2)

    def stats_reset(self):
        self.sx(6)

    # ---- 명령 하나 ----
    def wait(self, ms):
        """기다림. 시뮬레이터에서는 명령이 0 시간이라 `tap PLAY` `wait 450` `shot` 이 시작 후 450 ms 인데, 기기에서는 명령(tap 0.3 초, 화면 읽기)이 시간을
        먹는다. 그만큼을 기다림에서 빼서 같은 시간표(앞 명령 묶음이 시작한 때부터 잰 값)를 지킨다"""
        now = time.time()
        base = self.deadline if self.deadline is not None else (self.grp0 if self.grp0 is not None else now)
        self.deadline = base + ms / 1000.0
        lag = now - self.deadline
        if lag < 0:
            time.sleep(-lag)
        elif lag > 0.5:
            self.deadline = now                         # 너무 늦었다: 따라잡으려 하지 않는다
        self.grp0 = None

    def run(self, w, ctx):
        c = w[0]
        if c != "wait" and self.grp0 is None:
            self.grp0, self.deadline = time.time(), None
        if c == "wait":
            self.wait(int(w[1]))
        elif c == "listen":
            pass                                           # (화면 읽기 프로그램: 기기에서는 시험용 SysEx 로 상태를 읽는다)
        elif c in ("tap", "press", "release"):
            self._safe("run", [c, w[1]])
        elif c == "turn":
            self._safe("run", ["turn", w[1], w[2]])
        elif c == "key":
            self._safe("run", ["key", w[1], w[2]])
        elif c == "master":                                 # (시뮬레이터의 기본 2048 은 '처음 값'이라는 뜻: 기기에서는 시험 음량으로)
            self._safe("run", ["master", str(self.master_level if w[1] == "2048" else w[1])])
        elif c == "wav":
            self.wav(w[1])
            self.grp0 = None                                # (ffmpeg 시작은 시간표에 넣지 않는다)
        elif c == "wavstop":
            self.wavstop()
            self.grp0 = None
        elif c == "shot":
            self.shot(w[1])
        elif c == "expect":
            got = self.q(w[1])
            if got is None:
                self.skipped["expect(읽을 수 없음)"] += 1
                ctx.notes.append(f"expect {w[1]}: 읽을 수 없음")
            elif got != int(w[2]):
                ctx.fails.append(f"expect {w[1]} {w[2]}: 기기 {got}")
        elif c in SKIPPED:
            self.skipped[c] += 1

    def run_cmds(self, cmds, ctx):
        self.grp0, self.deadline = None, None
        try:
            for _, w in cmds:
                self.run(w, ctx)
        finally:
            self.wavstop()
            self._safe("run", ["release-all"])               # (MASTER 도 손잡이 위치로 돌아가므로 시험 음량을 다시 건다)
            self.set_master()

    def stats(self):
        buf = io.StringIO()
        with contextlib.redirect_stdout(buf):
            self._safe("run", ["log"])
        return "".join(ln for ln in buf.getvalue().splitlines(True) if not re.match(r"log: \d+ ", ln))   # (초마다 찍히는 줄은 뺀다)

    def close(self):
        self.wavstop()
        self._safe("run", ["release-all"])                           # 원격 MASTER 고정을 풀어 손잡이가 다시 먹게 한다(예외로 빠져도 close 는 finally 에서 불린다)
        if self.mirror_ok:
            self.stop = True
            self.th.join(1)
            self.link.send(self.B.frame(self.M.MR_REQ, b"\x00"))      # (포트는 닫지 않는다: 끝에서 바로 나간다. CoreMIDI 의 MIDIPortDispose 가 가끔 안 돌아온다)


# ============================================================================ 한 덩어리씩 돌리기 ===
def run_step(d, blk, results):
    """단계 하나: 시작 상태를 확인(어긋나면 옮김) → 돌림 → 끝 상태 확인 → 안 되면 처음 상태로 되돌려 한 번 더"""
    ui, si, n, tag = int(blk[1][0]), int(blk[1][1]), int(blk[1][2]), blk[1][3]
    d.cur_tag = tag
    rec = {"tag": tag, "status": "", "attempts": 0, "notes": [], "recovered": False}
    results[tag] = rec
    cmds = [(k, w) for k, w in blk[2] if not (w[0] == "expect" and w[1] == "step")]   # 단계 확인은 시작 상태 확인이 한다
    start_bad = False
    for attempt in (1, 2):
        rec["attempts"] = attempt
        st = d.state()
        ok = st["screen"] == SC_STEP and st["unit"] == ui and st["step"] == si
        if attempt == 2 or not ok:                 # 둘째 시도는 늘 처음 상태에서(앞 시도가 남긴 것을 지운다)
            if not ok:
                rec["recovered"] = True
                rec["notes"].append(f"시작 상태 어긋남(화면 {st['screen']} 단원 {st['unit']} 단계 {st['step']}) → 옮겨서 복구")
            d.goto(ui, si)
            st = d.state()
            ok = st["screen"] == SC_STEP and st["unit"] == ui and st["step"] == si
        start_bad = not ok
        if start_bad:
            rec["notes"].append(f"복구해도 시작 상태가 다름(화면 {st['screen']} 단원 {st['unit']} 단계 {st['step']})")
            continue
        ctx = Ctx()
        d.run_cmds(cmds, ctx)
        end = d.state()
        if si + 1 < n:
            good = end["screen"] == SC_STEP and end["unit"] == ui and end["step"] == si + 1
        else:
            good = end["screen"] == SC_UDONE
        if not good:
            ctx.fails.append(f"끝 상태가 다음 단계가 아님(화면 {end['screen']} 단원 {end['unit']} 단계 {end['step']})")
        rec["notes"] += [f"{attempt}차: {m}" for m in ctx.fails + ctx.notes]
        if not ctx.fails:
            rec["status"] = "통과" if attempt == 1 else "통과(재시도)"
            return rec
    rec["status"] = "어긋남" if start_bad else "실패"
    d.log(f"device_run: {tag} {rec['status']}: " + "; ".join(rec["notes"][-3:]))
    return rec


def run_block(d, name, blk, results, recover, again=False):
    """단원 열기·단원 끝·자유 연주 같은 덩어리: 확인이 틀리면 recover() 로 알려진 상태로 옮기고(again 이면 한 번 더 돌린다)"""
    d.cur_tag = name
    rec = {"tag": name, "status": "", "attempts": 0, "notes": []}
    results[name] = rec
    for attempt in (1, 2):
        rec["attempts"] = attempt
        ctx = Ctx()
        d.run_cmds(blk[2], ctx)
        rec["notes"] += [f"{attempt}차: {m}" for m in ctx.fails + ctx.notes]
        if not ctx.fails:
            rec["status"] = "통과" if attempt == 1 else "통과(재시도)"
            return rec
        d.log(f"device_run: {name} {attempt}차 어긋남: {ctx.fails[:2]} → 복구")
        recover()
        if not again:
            break
    rec["status"] = "어긋남"
    return rec


def run_script(d, cmds, lang_idx):
    results = {}
    bl = blocks(cmds)
    d.reset(None)                                  # 알려진 상태: 진도·설정 지움, 언어 선택 화면
    last_unit = max((int(b[1][0]) for b in bl if b[0] == "unit"), default=0)
    for kind, args, body in bl:
        if kind == "pre":
            run_block(d, "pre", (kind, args, body), results, lambda: (d.reset(lang_idx), d.to_screen(TO_LIST, 0)))
        elif kind == "unit":
            ui = int(args[0])
            run_block(d, f"unit{ui}", (kind, args, body), results, lambda ui=ui: d.goto(ui, 0))
        elif kind == "step":
            run_step(d, (kind, args, body), results)
        elif kind == "unitend":
            ui = int(args[0])
            run_block(d, f"unitend{ui}", (kind, args, body), results, lambda ui=ui: d.to_screen(TO_LIST, ui))
        elif kind == "free":
            d.free_reset()
            d.to_screen(TO_LIST, last_unit)
            run_block(d, "free", (kind, args, body), results, lambda: d.to_screen(TO_LIST, last_unit), again=True)
    return results


# ============================================================================ 실기기 수치 ===
def diff_frac(a, b, rows):
    """두 화면(240x240 RGB565 목록)에서 해당 가로줄 범위에서 달라진 점의 비율"""
    lo, hi = rows
    return sum(1 for i in range(lo * 240, hi * 240) if a[i] != b[i]) / ((hi - lo) * 240)


def perf_probe(d, out):
    """CPU·끊김·그리는 시간·화면 움직임: 자유 연주의 소리 그림 쪽(파형+스펙트럼)에서 조용할 때·건반 1개·8개를 잰다"""
    res = {}
    d.free_reset()
    for _ in range(3):                             # 값 → 속도 → 레벨 → 소리 그림
        d._safe("run", ["tap", "SEL"])
        time.sleep(0.15)
    d._safe("run", ["turn", "PRESET", "7"])
    time.sleep(0.3)
    d.log(f"device_run: perf: 화면 {d.q('screen')} (자유 연주), 거울 {'켜짐' if d.mirror_ok else '꺼짐'}")

    def window(label, keys, secs=5.0):
        for k in keys:
            d._safe("run", ["key", str(k), "down"])
        time.sleep(0.8)
        d.stats_reset()
        cpus, snaps, t0 = [], [], time.time()
        f0 = d.snapshot()[1] if d.mirror_ok else 0
        snap_on = d.mirror_ok and d.keep
        nxt = t0
        while time.time() - t0 < secs:
            if snap_on:
                snaps.append(d.snapshot()[0])
            c = d.q("cpu")
            if c is not None:
                cpus.append(c)
            nxt += 0.1
            time.sleep(max(0.0, nxt - time.time()))
        el = time.time() - t0
        f1 = d.snapshot()[1] if d.mirror_ok else 0
        r = {k: d.q(k) for k in ("cpu", "xrun", "band_n", "band_avg", "band_max", "blit_avg", "blit_max", "full_n", "full_avg", "full_max")}
        r["cpu_samples"] = cpus
        r["secs"] = round(el, 2)
        r["band_per_s"] = round((r["band_n"] or 0) / el, 1)
        if d.mirror_ok and d.keep:
            r["mirror_frames_per_s"] = round((f1 - f0) / el, 1)
            pairs = [diff_frac(a, b, (28, 112)) for a, b in zip(snaps, snaps[1:])]
            r["band_changed_pairs"] = sum(1 for p in pairs if p > 0.002)
            r["band_pairs"] = len(pairs)
            r["band_change_mean"] = round(sum(pairs) / max(len(pairs), 1), 4)
        for k in keys:
            d._safe("run", ["key", str(k), "up"])
        time.sleep(0.8)
        res[label] = r
        d.log(f"device_run: perf {label}: " + json.dumps({k: v for k, v in r.items() if k != "cpu_samples"}, ensure_ascii=False))

    # 음색마다 건반 8개를 누르고 CPU 를 재서 가장 무거운 음색을 찾는다(최악의 경우)
    sweep = {}
    d.free_reset()
    for k in range(12):
        d._safe("run", ["turn", "PRESET", "1" if k else "0"])
        for key in (8, 10, 12, 14, 16, 18, 20, 22):
            d._safe("run", ["key", str(key), "down"])
        time.sleep(0.7)
        cs = [d.q("cpu") for _ in range(4)]
        sweep[k] = max(c for c in cs if c is not None)
        for key in (8, 10, 12, 14, 16, 18, 20, 22):
            d._safe("run", ["key", str(key), "up"])
        time.sleep(0.5)
    res["음색별 CPU(건반 8개) 최대"] = {"cpu": max(sweep.values()), "by_preset": sweep, "cpu_samples": list(sweep.values()), "xrun": d.q("xrun"), "band_avg": 0, "band_max": 0,
                                    "blit_avg": 0, "blit_max": 0, "band_per_s": 0}
    d.log(f"device_run: perf 음색별 CPU(건반 8개): {sweep}")
    d.free_reset()
    for _ in range(3):
        d._safe("run", ["tap", "SEL"])
        time.sleep(0.15)
    d._safe("run", ["turn", "PRESET", "7"])
    time.sleep(0.3)
    window("조용할 때", [])
    window("건반 1개", [14])
    window("건반 8개", [8, 10, 12, 14, 16, 18, 20, 22])
    if d.mirror_ok:                                   # 거울을 끄고 같은 것을 재서 거울의 비용을 본다
        d.mirror_set(False)
        window("건반 8개(거울 끔)", [8, 10, 12, 14, 16, 18, 20, 22])
        window("건반 1개(거울 끔)", [14])
        d.mirror_set(True)
    (Path(out) / "perf.json").write_text(json.dumps(res, ensure_ascii=False, indent=1), encoding="utf-8")
    return res


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("script")
    ap.add_argument("out")
    ap.add_argument("--dry-run", action="store_true")
    ap.add_argument("--audio-device", default="TailFM FM-1")
    ap.add_argument("--no-mirror", action="store_true")
    ap.add_argument("--perf", action="store_true")
    ap.add_argument("--perf-only", action="store_true")
    ap.add_argument("--master", type=int, default=MASTER_DEFAULT, help="시험 동안의 MASTER 값 0..4096")
    a = ap.parse_args(argv)
    signal.signal(signal.SIGTERM, lambda *_: sys.exit(143))      # 끝내라는 신호에도 finally(MASTER 풀기)가 돌게 한다
    cmds = parse(a.script)
    real = [(n, w) for n, w in cmds if not w[0].startswith("#@")]
    count = Counter(w[0] for _, w in real)
    skipped = sum(n for c, n in count.items() if c in SKIPPED)
    nb = Counter(b[0] for b in blocks(cmds))
    print(f"device_run: 명령 {len(real)}개(실행 {len(real) - skipped}, 기기에서 읽을 수 없어 건너뜀 {skipped}), 덩어리 " +
          ", ".join(f"{k} {v}" for k, v in sorted(nb.items())) + ": " + ", ".join(f"{c} {n}" for c, n in sorted(count.items())))
    if a.dry_run:
        return 0
    lang_idx = next((int(w[2]) for _, w in real if w[0] == "turn" and w[1] == "SELECT"), 0)
    out = Path(a.out)
    out.mkdir(parents=True, exist_ok=True)
    if not a.perf_only:
        for f in list(out.glob("*.png")) + list(out.glob("*.wav")) + [out / "steps.json", out / "device_stats.txt", out / "perf.json"]:
            f.unlink(missing_ok=True)               # 앞 실행의 것이 섞이지 않게
    t0 = time.time()
    results = {}
    with open(out / "device_run.log", "a" if a.perf_only else "w", encoding="utf-8") as logf:
        d = Device(out, a.audio_device, not a.no_mirror, logf, a.master)
        try:
            if not a.perf_only:
                results = run_script(d, cmds, lang_idx)
            if a.perf or a.perf_only:
                perf_probe(d, out)
        finally:
            (out / "device_stats.txt").write_text(d.stats(), encoding="utf-8")
            if results:
                (out / "steps.json").write_text(json.dumps(results, ensure_ascii=False, indent=1), encoding="utf-8")
            if d.perf:
                (out / "perf_shots.json").write_text(json.dumps(d.perf, ensure_ascii=False), encoding="utf-8")
            d.close()
        cnt = Counter(r["status"] for r in results.values())
        print(f"device_run: {time.time() - t0:.0f} 초, 덩어리 결과 {dict(cnt)}, 건너뜀 {dict(d.skipped)} -> {out}/steps.json, device_stats.txt")
    return 0


if __name__ == "__main__":
    rc = main()
    sys.stdout.flush()
    os._exit(rc)           # 파이썬이 MIDI 포트를 닫다가 멈추는 일(MIDIPortDispose)을 피한다
