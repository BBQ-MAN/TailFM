#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""음색 라이브러리 측정실. content/library/<분류>.toml 의 음색을 FM 엔진(app/engine/fm_engine.c)으로 직접 울려 측정한다.
(앱·펌웨어 빌드와 무관하다: 엔진 C 파일을 따로 컴파일한다. 이름·설명 문장은 content/<언어>/library.toml, 여기서는 보지 않는다)

  tools/preset_lab.py check [--only 분류] [--wav 폴더] [--quiet]   측정 + 품질 단언(실패가 있으면 종료 코드 1)
  tools/preset_lab.py table [--only 분류]                          측정값만 표로(단언 없음): 음색을 만들며 고칠 때

품질 단언(M1): 소리가 난다(최대·RMS 범위) · 클리핑 없음 · 음량(라우드니스)이 중앙값에서 ±4 dB 안 · 분류별 특징 ·
서로 너무 비슷한 쌍 없음(스펙트럼 거리). 각 단언의 기준값은 맨 위 THRESH·CAT_RULES 에 있다(기준을 느슨하게 고치지 말고 음색을 고친다).
측정 음: 분류마다 기본 음 하나(베이스 C2, 드럼 C3, 그 밖 C4), 세기 100, 1.5 초 누르고 1.5 초 놓는다."""
import argparse
import math
import subprocess
import sys
import tempfile
import wave
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import gen_lessons as G  # noqa: E402

ROOT = Path(__file__).resolve().parent.parent
SR = 44100
NOTE = {"bass": 36, "drum": 48}                         # 나머지는 60
CAT_MIN = 6                                            # 분류마다 최소 개수(basic 은 수업용이라 제외)
THRESH = {
    "peak_min": 0.06, "peak_max": 0.97, "rms_min_db": -34.0, "rms_max_db": -12.0,
    "loud_tol_db": 4.0,                                 # 중앙값에서 ±4 dB
    "dup_dist_db": 3.0,                                 # 지문 거리(dB RMS)가 이보다 작으면 너무 비슷함
}
# 분류별 특징: 이름 -> 설명, 검사 함수(m = 측정값 dict). att90 = 최대 포락선의 90 % 에 닿는 시간(초), d12 = 1.2 초의 포락선 - 최대(dB),
# cent = 스펙트럼 무게중심(Hz), inh = 비정수 배음 비율(0..1)
CAT_RULES = {
    "piano": ("빠른 어택 20 ms 이하, 1.2 초에 -10 dB 이상 줄어듦, 무게중심 300~4000 Hz",
              lambda m: m["att90"] <= 0.02 and m["d12"] <= -10 and 300 <= m["cent"] <= 4000),
    "epiano": ("어택 30 ms 이하, 1.2 초에 -4 dB 이상 줄어듦, 무게중심 250~4500 Hz",
               lambda m: m["att90"] <= 0.03 and m["d12"] <= -4 and 250 <= m["cent"] <= 4500),
    "bell": ("비정수 배음 비율 0.25 이상, 1.2 초에 -8 dB 이상 줄어듦",
             lambda m: m["inh"] >= 0.25 and m["d12"] <= -8),
    "organ": ("어택 40 ms 이하, 누르는 동안 유지(1.2 초에 -3 dB 안)",
              lambda m: m["att90"] <= 0.04 and m["d12"] >= -3),
    "bass": ("무게중심 900 Hz 이하(C2)", lambda m: m["cent"] <= 900),
    "brass": ("어택 20~200 ms, 누르는 동안 유지(1.2 초에 -8 dB 안)",
              lambda m: 0.02 <= m["att90"] <= 0.2 and m["d12"] >= -8),
    "strings": ("느린 어택 100 ms 이상, 유지(1.2 초에 -6 dB 안)",
                lambda m: m["att90"] >= 0.1 and m["d12"] >= -6),
    "lead": ("유지(1.2 초에 -6 dB 안), 무게중심 600 Hz 이상",
             lambda m: m["d12"] >= -6 and m["cent"] >= 600),
    "pluck": ("어택 15 ms 이하, 1.2 초에 -12 dB 이상 줄어듦",
              lambda m: m["att90"] <= 0.015 and m["d12"] <= -12),
    "fx": ("평범한 사인·배음 소리가 아님: 비정수 배음 0.2 이상 또는 무게중심 2500 Hz 이상 또는 어택 200 ms 이상",
           lambda m: m["inh"] >= 0.2 or m["cent"] >= 2500 or m["att90"] >= 0.2),
    "drum": ("타악기: 어택 20 ms 이하(10 ms 칸 측정·엔진의 EG 최대 속도 한계, D43), 0.8 초에 -18 dB 이상 줄어듦",
             lambda m: m["att90"] <= 0.02 and m["d08"] <= -18),
}

HARNESS = r'''
#include <stdio.h>
#include <stdlib.h>
#include "fm_engine.h"
%s
static fm_engine_t E;
int main(int argc, char **argv)
{
    int i, n = (int)(sizeof P / sizeof P[0]);
    float buf[1];
    (void)buf;
    for (i = 0; i < n; i++) {
        int32_t blk[2 * 128];
        char name[256];
        FILE *f;
        int done, held = 1;
        snprintf(name, sizeof name, "%%s/%%d.f32", argv[1], i);
        f = fopen(name, "wb");
        fm_engine_init(&E);
        fm_set_patch(&E, &P[i]);
        fm_note_on(&E, (uint8_t)NOTE_OF[i], 100);
        for (done = 0; done < 3 * 44100; done += 128) {
            int k;
            if (held && done >= 66150) { fm_note_off(&E, (uint8_t)NOTE_OF[i]); held = 0; }
            fm_render(&E, blk, 128);
            for (k = 0; k < 128; k++) { float v = (float)blk[2 * k] / 8388608.0f; fwrite(&v, 4, 1, f); }
        }
        fclose(f);
    }
    return 0;
}
'''


def load_all(only=None):
    items = []                                           # (id, 분류, 패치)
    for lid, ci, p in G.load_library():
        if only and G.CATS[ci] != only:
            continue
        items.append((lid, G.CATS[ci], p))
    return items


def render(items, outdir):
    rows = ",\n".join("    " + G.patch_row(p) for _, _, p in items)
    notes = ", ".join(str(NOTE.get(c, 60)) for _, c, _ in items)
    src = HARNESS % (f"static const fm_patch_t P[] = {{\n{rows}\n}};\nstatic const int NOTE_OF[] = {{{notes}}};")
    with tempfile.TemporaryDirectory() as td:
        c = Path(td) / "h.c"
        c.write_text(src)
        exe = Path(td) / "h"
        subprocess.run(["cc", "-std=c99", "-O2", "-ffp-contract=off", f"-I{ROOT / 'app/engine'}", f"-I{ROOT / 'base/include'}", str(c), str(ROOT / "app/engine/fm_engine.c"), "-o", str(exe), "-lm"], check=True)
        subprocess.run([str(exe), str(outdir)], check=True)
    return [np.fromfile(outdir / f"{i}.f32", dtype=np.float32).astype(np.float64) for i in range(len(items))]


def env_curve(x, hop=441):
    n = len(x) // hop
    return np.sqrt((x[:n * hop].reshape(n, hop) ** 2).mean(axis=1) + 1e-12)


def spec_frame(x, t, n=4096):
    s = int(t * SR)
    seg = x[s:s + n]
    if len(seg) < n:
        seg = np.pad(seg, (0, n - len(seg)))
    return np.abs(np.fft.rfft(seg * np.hanning(n))) ** 2


def measure(x, note, trans):
    m = {}
    m["peak"] = float(np.abs(x).max())
    m["clip"] = int((np.abs(x) >= 0.985).sum())
    w = x[int(0.03 * SR):int(0.6 * SR)]
    m["rms_db"] = float(10 * np.log10((w ** 2).mean() + 1e-12))
    e = env_curve(x)
    mx = e[:150].max()
    m["att90"] = float((np.argmax(e >= 0.9 * mx) + 0.5) * 0.01)
    db = lambda v: float(20 * np.log10(v / mx + 1e-9))
    m["d12"] = db(e[120])
    m["d08"] = db(e[80])
    m["env_db"] = 20 * np.log10(e / mx + 1e-9)
    f0 = 440.0 * 2 ** ((note + trans - 69) / 12)
    P = spec_frame(x, 0.1) + spec_frame(x, 0.4)
    f = np.fft.rfftfreq(4096, 1 / SR)
    lim = f <= 10000
    m["cent"] = float((f[lim] * P[lim]).sum() / (P[lim].sum() + 1e-30))
    # 봉우리 8개: 지역 최대 중 가장 센 것
    pk = [i for i in range(2, len(P) - 2) if P[i] > P[i - 1] and P[i] >= P[i + 1] and f[i] < 10000 and P[i] > P.max() * 1e-3]
    pk = sorted(pk, key=lambda i: -P[i])[:8]
    num = den = 0.0
    for i in pk:
        r = f[i] / f0
        dev = min(abs(r - round(r)), 0.5) * 2 if r >= 0.75 else 1.0
        num += dev * P[i]
        den += P[i]
    m["inh"] = float(num / den) if den else 0.0
    # 지문: 대역 24개 x 4 시점(dB), 전체 평균을 뺀다
    edges = np.geomspace(100, 10000, 25)
    fp = []
    for t in (0.05, 0.2, 0.5, 1.0):
        Pt = spec_frame(x, t, 2048)
        ft = np.fft.rfftfreq(2048, 1 / SR)
        fp += [10 * np.log10(Pt[(ft >= a) & (ft < b)].sum() + 1e-9) for a, b in zip(edges[:-1], edges[1:])]
    fp = np.maximum(np.array(fp), -20.0 + max(fp) - 60.0 + 60.0 - 100.0)   # 바닥: 최댓값에서 -100 dB
    fp = np.maximum(fp, fp.max() - 70.0)
    m["fp"] = fp - fp.mean()
    return m


def run(only, wavdir):
    items = load_all(only)
    if not items:
        return items, [], []
    with tempfile.TemporaryDirectory() as td:
        xs = render(items, Path(td))
    ms = [measure(x, NOTE.get(c, 60), p["trans"]) for x, (_, c, p) in zip(xs, items)]
    if wavdir:
        Path(wavdir).mkdir(parents=True, exist_ok=True)
        for x, (lid, _, _) in zip(xs, items):
            with wave.open(str(Path(wavdir) / f"{lid}.wav"), "wb") as w:
                w.setnchannels(1)
                w.setsampwidth(2)
                w.setframerate(SR)
                w.writeframes((np.clip(x, -1, 1) * 32767).astype("<i2").tobytes())
    return items, ms, xs


def checks(items, ms, only):
    fails = []
    ok = lambda cond, lid, msg: None if cond else fails.append(f"{lid}: {msg}")
    med = float(np.median([m["rms_db"] for m in ms])) if ms else 0.0
    for (lid, cat, _), m in zip(items, ms):
        ok(m["peak"] >= THRESH["peak_min"], lid, f"소리가 작다(최대 {m['peak']:.3f})")
        ok(m["peak"] <= THRESH["peak_max"] and m["clip"] == 0, lid, f"클리핑(최대 {m['peak']:.3f}, 천장 표본 {m['clip']})")
        ok(THRESH["rms_min_db"] <= m["rms_db"] <= THRESH["rms_max_db"], lid, f"RMS {m['rms_db']:.1f} dB 가 범위 밖")
        ok(abs(m["rms_db"] - med) <= THRESH["loud_tol_db"], lid, f"음량 {m['rms_db']:.1f} dB 가 중앙값 {med:.1f} dB 에서 ±{THRESH['loud_tol_db']:g} 밖 (레벨을 {(med - m['rms_db']) / 0.75:+.0f} 칸 옮기면 맞음)")
        desc, fn = CAT_RULES[cat]
        ok(fn(m), lid, f"{cat} 특징 미달: {desc} (att90 {m['att90'] * 1000:.0f} ms, 1.2초 {m['d12']:.1f} dB, 0.8초 {m['d08']:.1f} dB, 무게중심 {m['cent']:.0f} Hz, 비정수 {m['inh']:.2f})")
    for i in range(len(items)):
        for j in range(i + 1, len(items)):
            d = float(np.sqrt(((ms[i]["fp"] - ms[j]["fp"]) ** 2).mean()))
            ok(d >= THRESH["dup_dist_db"], items[i][0], f"{items[j][0]} 와 너무 비슷함(거리 {d:.2f} dB < {THRESH['dup_dist_db']:g})")
    if not only:
        for c in G.CATS[1:]:
            n = sum(1 for _, cc, _ in items if cc == c)
            ok(n >= CAT_MIN, c, f"음색이 {n}개뿐(최소 {CAT_MIN}개)")
        ok(len(items) >= 64, "library", f"전체 {len(items)}개(최소 64개)")
    return fails


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("cmd", choices=["check", "table"])
    ap.add_argument("--only")
    ap.add_argument("--wav")
    ap.add_argument("--quiet", action="store_true")
    a = ap.parse_args()
    items, ms, _ = run(a.only, a.wav)
    if not items:
        print("음색이 없다")
        return 1
    if not a.quiet:
        print(f"{'id':26s} {'peak':>5s} {'rms':>6s} {'att90ms':>7s} {'d12':>6s} {'d08':>6s} {'cent':>6s} {'inh':>5s}")
        for (lid, cat, _), m in zip(items, ms):
            print(f"{lid:26s} {m['peak']:5.2f} {m['rms_db']:6.1f} {m['att90'] * 1000:7.0f} {m['d12']:6.1f} {m['d08']:6.1f} {m['cent']:6.0f} {m['inh']:5.2f}")
    if a.cmd == "table":
        return 0
    fails = checks(items, ms, a.only)
    for f in fails:
        print("실패", f)
    print(f"preset_lab: 음색 {len(items)}개, 실패 {len(fails)}개" + (f" (중앙값 {float(np.median([m['rms_db'] for m in ms])):.1f} dB)" if ms else ""))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
