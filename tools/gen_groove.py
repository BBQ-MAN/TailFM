# SPDX-License-Identifier: MPL-2.0
"""그루브박스 예제 패턴(content/groove/examples.toml) -> app/gen/groove_ex.h.
표기법은 examples.toml 맨 위 설명을 본다. 칸 수·음 이름·음색 id 가 틀리면 어디가 틀렸는지 알려 주고 멈춘다."""
import re
import tomllib
from pathlib import Path

import gen_lessons

ROOT = Path(__file__).resolve().parent.parent
LANES = ["kick", "snare", "hat", "ohat", "clap", "tom"]
CHORD = {"none": 0, "major": 1, "minor": 2, "seventh": 3}
PC = {"C": 0, "D": 2, "E": 4, "F": 5, "G": 7, "A": 9, "B": 11}
VEL, VEL_ACC = 96, 120


class Fail(Exception):
    pass


def midi(name, where):
    m = re.fullmatch(r"([A-G])([#b]?)(-?\d)", name)
    if not m:
        raise Fail(f"{where}: 음 이름 {name!r} 을 읽을 수 없다(예: C2, G#3, Bb4)")
    n = 12 * (int(m.group(3)) + 1) + PC[m.group(1)] + {"#": 1, "b": -1, "": 0}[m.group(2)]
    if not 0 <= n <= 127:
        raise Fail(f"{where}: 음 {name} 이 MIDI 범위를 벗어난다")
    return n


def parse_notes(text, steps, where):
    toks = [t for t in re.split(r"[\s|]+", text.strip()) if t]
    if len(toks) != steps:
        raise Fail(f"{where}: 낱말 {len(toks)}개, 단계 수 {steps} 와 다르다")
    out = []
    for i, t in enumerate(toks):
        if t == ".":
            out.append((0, 0, 0))
            continue
        m = re.fullmatch(r"([A-G][#b]?-?\d)(?:/(\d+))?(!?)", t)
        if not m:
            raise Fail(f"{where} 단계 {i + 1}: 낱말 {t!r} 을 읽을 수 없다")
        ln = int(m.group(2) or 1)
        if not 1 <= ln <= 32:
            raise Fail(f"{where} 단계 {i + 1}: 길이 {ln}")
        out.append((midi(m.group(1), f"{where} 단계 {i + 1}"), VEL_ACC if m.group(3) else VEL, ln))
    return out


def parse_drum(p, steps, where):
    lane = {}
    for k in LANES:
        s = re.sub(r"\s", "", p.get(k, "." * steps))
        if len(s) != steps or set(s) - set("xX."):
            raise Fail(f"{where}.{k}: {len(s)} 글자(단계 수 {steps}), x X . 만 쓴다")
        lane[k] = s
    out = []
    for i in range(steps):
        m = 0
        for b, k in enumerate(LANES):
            c = lane[k][i]
            if c != ".":
                m |= 1 << b
                if c == "X":
                    m |= 0x80
        out.append(m)
    return out


def load():
    raw = tomllib.loads((ROOT / "content" / "groove" / "examples.toml").read_text(encoding="utf-8"))
    presets = list(gen_lessons.load_presets())
    lib = [i for i, _, _ in gen_lessons.load_library()]

    def patch_idx(s, where):
        if s.startswith("basic:"):
            if s[6:] not in presets:
                raise Fail(f"{where}: 기본 음색 {s[6:]!r} 없음")
            return presets.index(s[6:])
        if s not in lib:
            raise Fail(f"{where}: 음색 id {s!r} 가 라이브러리에 없다")
        return len(presets) + lib.index(s)

    out, seen = [], set()
    for p in raw["pattern"]:
        id_ = p["id"]
        w = f"examples.toml [{id_}]"
        if id_ in seen:
            raise Fail(f"{w}: id 가 겹친다")
        seen.add(id_)
        steps = p["steps"]
        if steps not in (8, 16, 32):
            raise Fail(f"{w}: steps 는 8·16·32")
        if not 40 <= p["tempo"] <= 240 or not 50 <= p["swing"] <= 75:
            raise Fail(f"{w}: 템포 40..240, 스윙 50..75")
        ct = CHORD[p["chord_type"]]
        out.append({
            "id": id_, "steps": steps, "tempo": p["tempo"], "swing": p["swing"], "kit": p["kit"], "chord": ct,
            "patch": [patch_idx(p["patch_bass"], w), patch_idx(p["patch_chord"], w), patch_idx(p["patch_lead"], w)],
            "drum": parse_drum(p, steps, w),
            "notes": [parse_notes(p[t], steps, f"{w}.{t}") for t in ("bass", "chord", "lead")],
        })
    return out


def tables(ex, ids):
    L = ["/* 생성 파일: tools/gen_groove.py (content/groove/examples.toml). 직접 고치지 않는다. */", "#pragma once", '#include "groove.h"', ""]
    L.append(f"#define GROOVE_EX_N {len(ex)}")
    L.append("static const gpat_t GROOVE_EX[GROOVE_EX_N] = {")
    for i, p in enumerate(ex):
        d = ",".join(str(x) for x in p["drum"] + [0] * (32 - p["steps"]))
        ns = []
        for tr in p["notes"]:
            tr = tr + [(0, 0, 0)] * (32 - p["steps"])
            ns.append("{" + ",".join("{%d,%d,%d}" % t for t in tr) + "}")
        L.append(f"    {{{p['steps']},{p['tempo']},{p['swing']},{p['chord']},{{{','.join(map(str, p['patch']))}}},{p['kit']},{i},{{{d}}},{{{','.join(ns)}}}}}, /* {p['id']} */")
    L.append("};")
    L.append("static const uint16_t GROOVE_EX_NAME[GROOVE_EX_N] = {" + ", ".join(ids[f"m_gp_{p['id']}"] for p in ex) + "};")
    return "\n".join(L) + "\n"
