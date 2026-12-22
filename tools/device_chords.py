#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""실기기 화음 시험(3회차): 자유 연주에서 음색을 골라 단음·화음을 눌러 USB 오디오로 녹음하고, 소리 하나씩의 스펙트럼(기대 성분)에
없는 성분의 힘을 잰다(tests/unit/chord_test.c 와 같은 방법). 두 음이 가까울 때의 맥놀이(기대 성분 안의 진폭 흔들림)와 왜곡(기대 밖 성분)을 가른다.
  mido·python-rtmidi·numpy 가 있는 파이썬으로: tools/device_chords.py OUT [--presets 0,10] [--master 2000]
(시험 빌드(tools/build_test_fw.sh) 이 깔려 있어야 한다. 끝나면 MASTER 고정을 풀어 손잡이로 돌려준다.)"""
import argparse
import json
import sys
import time
import wave
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import device_run as D  # noqa: E402

BASE = 53          # key 0 = F3 = MIDI 53
CHORDS = {"단음": [60], "장3도": [60, 64], "완전5도": [60, 67], "반음": [60, 61], "3화음": [60, 64, 67], "4화음": [60, 64, 67, 72]}


def load(path):
    with wave.open(str(path)) as w:
        n, ch, r = w.getnframes(), w.getnchannels(), w.getframerate()
        x = np.frombuffer(w.readframes(n), dtype="<i2").astype(float).reshape(-1, ch).mean(axis=1) / 32768.0
    return x, r


def window(x, r, secs=0.8, n=32768):
    """소리가 시작한 뒤 0.8 초부터 n 표본(건반을 누르고 있는 동안)"""
    env = np.abs(x)
    on = int(np.argmax(env > 0.01)) if np.any(env > 0.01) else 0
    s = on + int(secs * r)
    seg = x[s:s + n]
    return seg if len(seg) == n else None


def spec(seg):
    return np.abs(np.fft.rfft(seg * np.hanning(len(seg)))) ** 2


def unexpected_db(solos, chord):
    mask = np.zeros(len(chord), bool)
    for s in solos:
        mask |= np.convolve(s > s.max() * 1e-7, np.ones(13), "same") > 0
    return 10 * np.log10(chord[~mask].sum() / chord.sum() + 1e-30)


def record(d, name, keys, secs=2.2):
    for k in keys:
        d._safe("run", ["key", str(k - BASE), "down"])
    d.wav(name)
    time.sleep(secs)
    d.wavstop()
    for k in keys:
        d._safe("run", ["key", str(k - BASE), "up"])
    time.sleep(1.2)


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("out")
    ap.add_argument("--presets", default="0,10,5")
    ap.add_argument("--master", type=int, default=D.MASTER_DEFAULT)
    a = ap.parse_args()
    out = Path(a.out)
    out.mkdir(parents=True, exist_ok=True)
    d = D.Device(out, "TailFM FM-1", mirror=False, master=a.master)
    res = {}
    try:
        d.to_screen(D.TO_FREE, 0)
        d.free_reset()
        cur = 0
        for p in [int(v) for v in a.presets.split(",")]:
            if p != cur:
                d._safe("run", ["turn", "PRESET", str(p - cur)])
                cur = p
            time.sleep(0.3)
            solo = {}
            for note in sorted({n for c in CHORDS.values() for n in c}):
                record(d, f"p{p}_solo{note}.wav", [note])
            for cn, notes in CHORDS.items():
                record(d, f"p{p}_{cn}.wav", notes)
            for cn, notes in CHORDS.items():
                sp = []
                for n in notes:
                    x, r = load(out / f"p{p}_solo{n}.wav")
                    seg = window(x, r)
                    sp.append(spec(seg) if seg is not None else None)
                x, r = load(out / f"p{p}_{cn}.wav")
                seg = window(x, r)
                if seg is None or any(s is None for s in sp):
                    res[f"{p}/{cn}"] = {"error": "녹음이 짧다"}
                    continue
                res[f"{p}/{cn}"] = {"unexpected_db": round(float(unexpected_db(sp, spec(seg))), 1), "peak": round(float(np.abs(seg).max()), 3),
                                    "rms_db": round(float(20 * np.log10(seg.std() + 1e-9)), 1)}
                print(p, cn, res[f"{p}/{cn}"], flush=True)
    finally:
        d.close()                                  # release-all: MASTER 를 손잡이로
        (out / "chords.json").write_text(json.dumps(res, ensure_ascii=False, indent=1), encoding="utf-8")
    return 0


if __name__ == "__main__":
    rc = main()
    sys.stdout.flush()
    import os
    os._exit(rc)
