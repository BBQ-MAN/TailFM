#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""실기기에서 체감 시험 스크립트를 그대로 돌린다(시뮬레이터와 같은 스크립트: tools/experience.py gen 이 만든 것).

  device_run.py SCRIPT OUT [--dry-run] [--audio-device NAME] [--no-mirror]

  기기: FM1B_MIRROR=1 로 만든 시험 빌드(화면 미러 + USB 오디오, `FM1B_MIRROR=1 ./build.sh fw`)가 깔려 있어야 한다.
  - 버튼·건반·노브: base/tools/fm1_remote.py (USB-MIDI), 화면 사진: base/tools/fm1_mirror.py 의 미러 스트림(스크립트 내내 켜 두고 shot 때 현재 화면을 PNG 로 쓴다),
    소리: ffmpeg avfoundation 으로 기기의 USB 오디오("TailFM FM-1")를 wav ~ wavstop 사이에 녹음한다.
  - 시뮬레이터 안쪽 상태를 읽는 명령(expect ...)과 화면 글 확인(screen_has/not), midi·ble·reboot 은 기기에서 읽을 수 없어 건너뛴다(세어서 마지막에 알린다).
  - 끝나면 기기의 개발용 읽기(`fm1_remote log`)에서 오디오 부하·끊김·그리는 시간 줄을 OUT/device_stats.txt 에 적는다.
  - 파이썬은 mido+python-rtmidi 가 있는 것(기기용 가상환경)으로 돌린다. 측정 결과는
    `.venv/bin/python tools/experience.py check OUT` 으로 같은 기준표에 대 본다.
  --dry-run: 기기·ffmpeg 없이 스크립트의 명령만 해석해 세어 본다(알 수 없는 명령이 있으면 실패). 이것만 호스트에서 시험된다."""
import argparse
import contextlib
import io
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
SUPPORTED = {"listen", "wait", "tap", "press", "release", "turn", "key", "master", "wav", "wavstop", "shot", "zoom"}
SKIPPED = {"expect", "screen_has", "screen_not", "midi", "ble", "reboot"}


def parse(path):
    cmds = []
    for n, raw in enumerate(Path(path).read_text(encoding="utf-8").splitlines(), 1):
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        w = line.split()
        if w[0] not in SUPPORTED | SKIPPED:
            raise SystemExit(f"{path}:{n}: 알 수 없는 명령 '{w[0]}'")
        cmds.append((n, w))
    return cmds


class Device:
    def __init__(self, out, audio_device, mirror=True):
        sys.path.insert(0, str(ROOT / "base" / "tools"))
        import fm1_remote as R
        self.R = R
        self.remote = R.FM1()
        self.out = Path(out)
        self.ff = None
        self.audio_device = audio_device
        self.scr = None
        self.mirror_ok = False
        if mirror:
            self._mirror_start()

    # ---- 화면 미러: 스트림을 계속 받아 현재 화면을 들고 있다 ----
    def _mirror_start(self):
        import fm1_install as I
        import fm1_backup as B
        import fm1_mirror as M
        self.M, self.B = M, B
        dev = B.find(I.MidoBackend(), None, B.ANY)
        self.link = dev.link
        self.scr = M.Screen()
        self.lock = threading.Lock()
        self.stop = False
        self.link.drain()
        self.link.send(B.frame(M.MR_REQ, b"\x02"))
        self.th = threading.Thread(target=self._pump, daemon=True)
        self.th.start()
        self.mirror_ok = True

    def _pump(self):
        while not self.stop:
            pkt = self.link.read(0.05)
            if pkt is not None:
                with self.lock:
                    self.scr.frame(pkt)

    def shot(self, name):
        if not self.mirror_ok:
            return
        with self.lock:
            self.scr.png(str(self.out / name), 1)

    # ---- 소리 녹음 ----
    def _find_audio(self):
        r = subprocess.run(["ffmpeg", "-f", "avfoundation", "-list_devices", "true", "-i", ""], capture_output=True, text=True)
        for line in (r.stderr or "").splitlines():
            m = re.search(r"\[(\d+)\] (.*)", line)
            if m and self.audio_device in m.group(2):
                return m.group(1)
        raise SystemExit(f"ffmpeg 가 오디오 장치 '{self.audio_device}' 를 못 찾았다(USB 오디오가 켜진 시험 빌드인가?)")

    def wav(self, name):
        idx = self._find_audio()
        self.ff = subprocess.Popen(["ffmpeg", "-loglevel", "error", "-y", "-f", "avfoundation", "-i", f":{idx}", "-ac", "2", "-ar", "44100",
                                    str(self.out / name)], stdin=subprocess.PIPE)
        time.sleep(0.5)                                   # ffmpeg 가 녹음을 시작할 때까지

    def wavstop(self):
        if self.ff:
            try:
                self.ff.communicate(b"q", timeout=5)
            except subprocess.TimeoutExpired:
                self.ff.send_signal(signal.SIGINT)
                self.ff.wait(timeout=5)
            self.ff = None

    def run(self, w):
        c = w[0]
        if c == "wait":
            time.sleep(int(w[1]) / 1000.0)
        elif c == "listen":
            self.remote.run(["listen"])
        elif c in ("tap", "press", "release"):
            self.remote.run([c, w[1]])
        elif c == "turn":
            self.remote.run(["turn", w[1], w[2]])
        elif c == "key":
            self.remote.run(["key", w[1], w[2]])
        elif c == "master":
            self.remote.run(["master", w[1]])
        elif c == "wav":
            self.wav(w[1])
        elif c == "wavstop":
            self.wavstop()
        elif c == "shot":
            self.shot(w[1])

    def stats(self):
        buf = io.StringIO()
        with contextlib.redirect_stdout(buf):
            self.remote.run(["log"])
        return buf.getvalue()

    def close(self):
        self.wavstop()
        if self.mirror_ok:
            self.stop = True
            self.link.send(self.B.frame(self.M.MR_REQ, b"\x00"))
            self.th.join(1)
            self.link.close()


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("script")
    ap.add_argument("out")
    ap.add_argument("--dry-run", action="store_true")
    ap.add_argument("--audio-device", default="TailFM FM-1")
    ap.add_argument("--no-mirror", action="store_true")
    a = ap.parse_args(argv)
    cmds = parse(a.script)
    count = Counter(w[0] for _, w in cmds)
    skipped = sum(n for c, n in count.items() if c in SKIPPED)
    print(f"device_run: 명령 {len(cmds)}개(실행 {len(cmds) - skipped}, 기기에서 읽을 수 없어 건너뜀 {skipped}): " +
          ", ".join(f"{c} {n}" for c, n in sorted(count.items())))
    if a.dry_run:
        return 0
    out = Path(a.out)
    out.mkdir(parents=True, exist_ok=True)
    d = Device(out, a.audio_device, not a.no_mirror)
    t0 = time.time()
    try:
        for n, w in cmds:
            if w[0] in SKIPPED:
                continue
            d.run(w)
    finally:
        stats = d.stats()
        (out / "device_stats.txt").write_text(stats, encoding="utf-8")
        d.close()
    print(f"device_run: {time.time() - t0:.0f} 초, 기기 읽기 -> {out}/device_stats.txt")
    return 0


if __name__ == "__main__":
    sys.exit(main())
