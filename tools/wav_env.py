#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""엔벨로프 편집 시험의 소리 확인: wav_env.py 느린어택.wav 낮은서스테인.wav
- 느린 어택(R1=50, 약 0.9 초): 0.1~0.2 초의 크기가 1.3~1.6 초의 1/20 이하
- 서스테인 L3=40(약 -44 dB): 1.2~1.6 초의 크기가 처음 0.06 초 최대치의 1/20 이하"""
import sys, wave


def load(path):
    with wave.open(path, "rb") as w:
        ch, sw, rate, n = w.getnchannels(), w.getsampwidth(), w.getframerate(), w.getnframes()
        raw = w.readframes(n)
    x = []
    for i in range(0, len(raw), sw * ch):
        b = raw[i:i + sw]
        x.append(int.from_bytes(b, "little", signed=True) if sw != 3 else int.from_bytes(b, "little", signed=False) - (1 << 24 if b[2] & 128 else 0))
    peak = max(abs(v) for v in x) or 1
    return [v / peak for v in x], rate


def rms(x, rate, a, b):
    s = x[int(a * rate):int(b * rate)]
    return (sum(v * v for v in s) / max(1, len(s))) ** 0.5


def first_sound(x, rate):                  # 녹음 시작과 건반 누름 사이의 간격을 피하려고 처음 소리가 나는 시각을 기준으로 한다
    for i, v in enumerate(x):
        if abs(v) > 0.001:
            return i / rate
    return 0.0


ok = True
x, r = load(sys.argv[1])
t0 = first_sound(x, r)
early, late = rms(x, r, t0 + 0.1, t0 + 0.2), rms(x, r, t0 + 1.3, t0 + 1.6)
print(f"느린 어택: 0.1~0.2 초 {early:.4f}, 1.3~1.6 초 {late:.4f} (비 {early / max(late, 1e-9):.3f}, 기준 0.05 이하)")
ok &= early < 0.05 * late
x, r = load(sys.argv[2])
t0 = first_sound(x, r)
peak = max(abs(v) for v in x[int(t0 * r):int((t0 + 0.06) * r)])
late = rms(x, r, t0 + 1.2, t0 + 1.6)
print(f"낮은 서스테인: 처음 0.06 초 최대 {peak:.3f}, 1.2~1.6 초 RMS {late:.4f} (비 {late / max(peak, 1e-9):.3f}, 기준 0.05 이하)")
ok &= late < 0.05 * peak
sys.exit(0 if ok else 1)
