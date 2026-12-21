#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""WAV(24/16비트 PCM)의 기본 주파수를 영점 통과로 잰다: wav_freq.py FILE 기대Hz 허용오차%"""
import struct, sys, wave

path, want, tol = sys.argv[1], float(sys.argv[2]), float(sys.argv[3])
with wave.open(path, "rb") as w:
    ch, sw, rate, n = w.getnchannels(), w.getsampwidth(), w.getframerate(), w.getnframes()
    raw = w.readframes(n)
x = []
for i in range(0, len(raw), sw * ch):
    b = raw[i:i + sw]
    x.append(int.from_bytes(b, "little", signed=True) if sw != 3 else int.from_bytes(b, "little", signed=False) - (1 << 24 if b[2] & 128 else 0))
x = x[len(x) // 4:]                           # 앞의 어택은 버린다
up = [i for i in range(1, len(x)) if x[i - 1] < 0 <= x[i]]
if len(up) < 10:
    print("영점 통과가 너무 적다(소리가 없나?)"); sys.exit(1)
# 선형 보간으로 통과 시각을 정밀하게
t = [i - 1 + (0 - x[i - 1]) / (x[i] - x[i - 1]) for i in up]
f = (len(t) - 1) * rate / (t[-1] - t[0])
err = abs(f - want) / want * 100
print(f"wav_freq: {f:.2f} Hz (기대 {want} Hz, 오차 {err:.3f} %)")
sys.exit(0 if err <= tol else 1)
