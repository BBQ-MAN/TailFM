# SPDX-License-Identifier: MPL-2.0
"""수업·음색 변환(gen_content.py 가 부른다): content/presets.toml, content/lessons/*.toml, content/<언어>/lessons/*.toml
 -> (추가 문자열, lessons.h 의 C 표, lessons.json). 형식은 docs/content-format.md."""
import json
import os
import re
import tomllib
from pathlib import Path

CONTENT = Path(os.environ.get("TAILFM_CONTENT", Path(__file__).resolve().parent.parent / "content"))
KINDS = ["algo", "fb", "trans", "ratio", "level", "detune", "vsens", "r1", "r2", "r3", "r4", "l1", "l2", "l3", "l4"]
# 종류: (최소, 최대, 노브 한 칸), ratio 는 x100 단위로 다룬다
RANGE = {"algo": (1, 32, 1), "fb": (0, 7, 1), "trans": (-24, 24, 1), "ratio": (50, 3150, 50), "level": (0, 99, 1),
         "detune": (-7, 7, 1), "vsens": (0, 7, 1), **{f"r{i}": (0, 99, 1) for i in range(1, 5)}, **{f"l{i}": (0, 99, 1) for i in range(1, 5)}}
GLOBAL_KINDS = {"algo", "fb", "trans"}
KNOBS = ["K1", "K2", "K3", "K4", "ALGO", "PRESET"]          # plat.h 의 EN_K1..EN_K4, EN_ALGO, EN_PRESET 순서가 아니라 이름으로 C 에 넘긴다
VISUALS = ["none", "wave", "spectrum", "envelope", "keys", "algo", "panel", "harmonics"]
# 기기 그림의 부품(hl 이름 -> 번호). 기기에 적힌 이름대로(fm1-base 의 기기 그림, base/web/fm1panel.js)
PANEL = ["MASTER", "SELECT", "PRESETS", "ALGORITHM", "K1", "K2", "K3", "K4",
         "FX", "SEL", "ENV", "LFO", "EDIT", "GLO", "HOME", "SAVE", "ARP", "SEQ", "PLAY", "REC", "OCT-", "OCT+", "KEYS"]
BTN_ID = {n: i for i, n in enumerate(PANEL[8:22])}          # plat.h 의 B_FX .. B_OCTUP
ENC_ID = {"SELECT": 0, "ALGORITHM": 1, "PRESETS": 2, "K1": 3, "K2": 4, "K3": 5, "K4": 6}   # plat.h 의 EN_*
TYPES = ["page", "try", "quiz"]
NAMES = {"C": 0, "D": 2, "E": 4, "F": 5, "G": 7, "A": 9, "B": 11}
FIELDS = {"page": ["p"], "try": ["i"], "quiz": ["q", "a", "b", "why"]}
KEY_LO, KEY_HI = 53, 79


class Fail(Exception):
    pass


SLOT_MAX = 256                      # 진도 비트 칸 수(settings_t.done 32바이트). 넘으면 저장 형식을 키워야 한다(D54)


def read_slots(path=None):
    """content/lessons/slots.txt: 줄마다 `단원id.단계id 번호`. 번호는 한 번 붙으면 영영 같은 단계의 것이다(D54)"""
    path = path or CONTENT / "lessons" / "slots.txt"
    m = {}
    if not path.exists():
        return m
    for n, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
        line = line.split("#")[0].strip()
        if not line:
            continue
        parts = line.split()
        if len(parts) != 2 or not parts[1].isdigit():
            raise Fail(f"slots.txt {n}째 줄: `단원id.단계id 번호` 형식이 아니다")
        if parts[0] in m or int(parts[1]) in m.values():
            raise Fail(f"slots.txt {n}째 줄: {parts[0]} 또는 번호 {parts[1]} 가 겹친다")
        m[parts[0]] = int(parts[1])
    return m


def assign_slots(manifest, keys):
    """-> 새 표(manifest 에 없던 keys 만 가장 큰 번호 다음부터 붙인다). 빠진 단계의 번호는 남겨 둔다(다시 쓰지 않는다)"""
    out = dict(manifest)
    nxt = max(out.values(), default=-1) + 1
    for k in keys:
        if k not in out:
            out[k] = nxt
            nxt += 1
    if out and max(out.values()) >= SLOT_MAX:
        raise Fail(f"진도 칸이 {SLOT_MAX}개를 넘는다: settings_t.done/skip 을 키우고 저장 형식 ver 을 올릴 것(D54)")
    return out


def write_slots(path, m):
    lines = ["# 단계마다 고정 번호(진도 비트의 자리). 한 번 붙은 번호는 바꾸거나 다시 쓰지 않는다 — 단계를 지워도 줄은 남긴다. docs/decisions.md D54",
             "# 새 단계는 gen_content.py 가 맨 뒤 번호를 붙여 이 파일에 적는다(커밋할 것)."]
    lines += [f"{k} {v}" for k, v in sorted(m.items(), key=lambda kv: kv[1])]
    path.write_text("\n".join(lines) + "\n", encoding="utf-8")


def apply_slots(units, write):
    """단계마다 st['slot'] 을 붙인다. write 이면 새 단계를 slots.txt 에 적는다. -> 새로 붙은 개수"""
    path = CONTENT / "lessons" / "slots.txt"
    old = read_slots(path)
    keys = [f"{u['id']}.{st['id']}" for u in units for st in u["steps"]]
    new = assign_slots(old, keys)
    for u in units:
        for st in u["steps"]:
            st["slot"] = new[f"{u['id']}.{st['id']}"]
    if new != old and write:
        write_slots(path, new)
    return len(new) - len(old)


def note_num(name, where):
    m = re.fullmatch(r"([A-G])(#?)(-?\d)", name)
    if not m:
        raise Fail(f"{where}: 음 이름 {name!r} (예: C4, F#3)")
    n = NAMES[m[1]] + (1 if m[2] else 0) + 12 * (int(m[3]) + 1)
    return n


def pid_of(spec, where):
    """'op2.ratio' / 'algo' -> (pid, kind, op) ; pid = (종류+1)*8 + (오퍼레이터-1 또는 0)"""
    m = re.fullmatch(r"(?:op([1-6])\.)?([a-z0-9]+)", spec)
    if not m or m[2] not in KINDS:
        raise Fail(f"{where}: 값 이름 {spec!r} (docs/content-format.md 5)")
    kind, op = m[2], m[1]
    if (kind in GLOBAL_KINDS) == bool(op):
        raise Fail(f"{where}: {spec!r}: {'전체 값은 opN. 없이' if kind in GLOBAL_KINDS else '오퍼레이터 값은 opN. 을 붙여'} 쓴다")
    return (KINDS.index(kind) + 1) * 8 + (int(op) - 1 if op else 0), kind, int(op) if op else 0


def to_units(kind, v, where):
    """내용의 값을 C 의 정수 단위로: ratio 는 x100"""
    if kind == "ratio":
        v = round(float(v) * 100)
    elif float(v) != int(v):
        raise Fail(f"{where}: 정수여야 한다")
    else:
        v = int(v)
    lo, hi, step = RANGE[kind]
    if not lo <= v <= hi:
        raise Fail(f"{where}: {kind} 는 {lo}..{hi} (받은 값 {v})")
    return v


def parse_set(items, where):
    out = []
    for it in items:
        m = re.fullmatch(r"\s*([a-z0-9.]+)\s*=\s*(-?[0-9.]+)\s*", it)
        if not m:
            raise Fail(f"{where}: set 항목 {it!r} (예: \"op2.ratio=2\")")
        pid, kind, _ = pid_of(m[1], where)
        out.append((pid, to_units(kind, m[2], f"{where} {it}")))
    return out


def load_presets(path=None):
    raw = tomllib.loads(Path(path or CONTENT / "presets.toml").read_text(encoding="utf-8"))
    out = {}
    for name, t in raw.items():
        if not re.fullmatch(r"[a-z][a-z0-9_]*", name):
            raise Fail(f"presets: 이름 {name!r} 은 영문 소문자·숫자·_")
        w = f"presets.{name}"
        p = {"algo": to_units("algo", t.get("algo", 32), w), "fb": to_units("fb", t.get("fb", 0), w),
             "trans": to_units("trans", t.get("transpose", 0), w), "op": []}
        for i in range(1, 7):
            o = t.get(f"op{i}", {})
            eg = o.get("eg", [99, 99, 99, 99, 99, 99, 99, 0])
            if len(eg) != 8:
                raise Fail(f"{w}.op{i}.eg 는 R1 R2 R3 R4 L1 L2 L3 L4 여덟 개")
            p["op"].append({"ratio": to_units("ratio", o.get("ratio", 1.0), w), "detune": to_units("detune", o.get("detune", 0), w),
                            "level": to_units("level", o.get("level", 0), w), "vsens": to_units("vsens", o.get("vsens", 0), w),
                            "r": [to_units("r1", x, w) for x in eg[:4]], "l": [to_units("l1", x, w) for x in eg[4:]]})
        out[name] = p
    return out


def apply_set(patch, sets):
    """파이썬 쪽 패치(딕셔너리)에 set 을 적용한 복사본"""
    p = json.loads(json.dumps(patch))
    for pid, v in sets:
        kind = KINDS[(pid >> 3) - 1]
        op = pid & 7
        if kind == "algo":
            p["algo"] = v
        elif kind == "fb":
            p["fb"] = v
        elif kind == "trans":
            p["trans"] = v
        elif kind in ("ratio", "level", "detune", "vsens"):
            p["op"][op][kind] = v
        elif kind[0] == "r":
            p["op"][op]["r"][int(kind[1]) - 1] = v
        else:
            p["op"][op]["l"][int(kind[1]) - 1] = v
    return p


def load_units(langs, presets):
    """-> (units(구조+문장 포함 목록), 추가 문자열 {키: {언어: 문장}})"""
    units, strings = [], {}
    files = sorted((CONTENT / "lessons").glob("*.toml"))
    seen_ids = set()
    for f in files:
        w = f"lessons/{f.name}"
        t = tomllib.loads(f.read_text(encoding="utf-8"))
        uid = t.get("id")
        if not uid or not re.fullmatch(r"[a-z][a-z0-9]*", uid) or uid in seen_ids:
            raise Fail(f"{w}: id 가 없거나 형식이 틀리거나 겹친다")
        seen_ids.add(uid)
        texts = {}
        for m in langs:
            tf = CONTENT / m["code"] / "lessons" / f.name
            if not tf.exists():
                raise Fail(f"{m['code']}/lessons/{f.name}: 파일이 없다")
            texts[m["code"]] = tomllib.loads(tf.read_text(encoding="utf-8"))
            for stray in (CONTENT / m["code"] / "lessons").glob("*.toml"):
                if not (CONTENT / "lessons" / stray.name).exists():
                    raise Fail(f"{m['code']}/lessons/{stray.name}: 짝이 되는 구조 파일이 없다")
        for m in langs:
            if "title" not in texts[m["code"]]:
                raise Fail(f"{m['code']}/lessons/{f.name}: title 이 없다")
            strings.setdefault(f"t_{uid}", {})[m["code"]] = texts[m["code"]]["title"]
        steps, ids = [], set()
        for st in t.get("step", []):
            sid, typ = st.get("id", ""), st.get("type", "")
            sw = f"{w} 단계 {sid!r}"
            if not re.fullmatch(r"[a-z][a-z0-9_]*", sid) or sid in ids:
                raise Fail(f"{sw}: id 형식이 틀리거나 겹친다")
            ids.add(sid)
            if typ not in TYPES:
                raise Fail(f"{sw}: type 은 {TYPES}")
            for key in st:
                if key not in {"id", "type", "visual", "vis_op", "preset", "set", "demo", "demo_ms", "goal", "knobs", "mark", "answer", "a", "b", "hl"}:
                    raise Fail(f"{sw}: 알 수 없는 항목 {key!r}")
            if st.get("preset", "sine") not in presets:
                raise Fail(f"{sw}: preset {st.get('preset')!r} 이 presets.toml 에 없다")
            if st.get("visual", "none") not in VISUALS:
                raise Fail(f"{sw}: visual 은 {VISUALS}")
            step = {"id": sid, "type": typ, "visual": st.get("visual", "none"), "vis_op": int(st.get("vis_op", 1)),
                    "preset": st.get("preset", "sine"), "set": parse_set(st.get("set", []), sw),
                    "demo": note_num(st["demo"], sw) if "demo" in st else 0, "demo_ms": int(st.get("demo_ms", 1200)),
                    "goal": [], "knobs": {}, "mark": 0, "answer": 0, "a": None, "b": None, "hl": 0}
            for n in st.get("hl", []):             # 그림에서 강조할 것: 알고리즘 그림은 오퍼레이터 번호 1..6, 기기 그림은 부품 이름
                if st.get("visual") == "panel":
                    if n not in PANEL:
                        raise Fail(f"{sw}: hl 은 {PANEL} 중 하나")
                    step["hl"] |= 1 << PANEL.index(n)
                    continue
                if not isinstance(n, int) or not 1 <= n <= 6:
                    raise Fail(f"{sw}: hl 은 오퍼레이터 번호 1..6 의 목록")
                step["hl"] |= 1 << (n - 1)
            if step["hl"] and st.get("visual") not in ("algo", "panel"):
                raise Fail(f"{sw}: hl 은 visual = \"algo\" 또는 \"panel\" 에서만 쓴다")
            if not 1 <= step["vis_op"] <= 6:
                raise Fail(f"{sw}: vis_op 1..6")
            for n in st.get("mark", []):
                nn = note_num(n, sw)
                if not KEY_LO <= nn <= KEY_HI:
                    raise Fail(f"{sw}: 건반 범위(F3~G5) 밖: {n}")
                step["mark"] |= 1 << (nn - KEY_LO)
            if typ == "try":
                for g in st.get("goal", []):
                    if "key" in g:
                        nn = note_num(g["key"], sw)
                        if not KEY_LO <= nn <= KEY_HI:
                            raise Fail(f"{sw}: 건반 범위(F3~G5) 밖: {g['key']}")
                        step["goal"].append({"kind": "key", "pid": 0, "v": nn, "tol": 0})
                        step["mark"] |= 1 << (nn - KEY_LO)
                    elif "button" in g:
                        if g["button"] not in BTN_ID:
                            raise Fail(f"{sw}: button 은 {list(BTN_ID)} 중 하나")
                        step["goal"].append({"kind": "btn", "pid": 0, "v": BTN_ID[g["button"]], "tol": 0})
                    elif "turn" in g:
                        if g["turn"] not in ENC_ID:
                            raise Fail(f"{sw}: turn 은 {list(ENC_ID)} 중 하나")
                        step["goal"].append({"kind": "enc", "pid": 0, "v": ENC_ID[g["turn"]], "tol": 0})
                    elif g.get("master"):
                        step["goal"].append({"kind": "master", "pid": 0, "v": 0, "tol": 0})
                    elif g.get("key_any"):
                        step["goal"].append({"kind": "any", "pid": 0, "v": 0, "tol": 0})
                    elif "keys" in g:
                        step["goal"].append({"kind": "keys", "pid": 0, "v": int(g["keys"]), "tol": 0})
                    elif "param" in g:
                        pid, kind, _ = pid_of(g["param"], sw)
                        op = next((o for o in ("eq", "ge", "le") if o in g), None)
                        if not op:
                            raise Fail(f"{sw}: param 조건에는 eq/ge/le 중 하나가 필요하다")
                        tol = to_units("ratio", g["tol"], sw) if "tol" in g and kind == "ratio" else (5 if kind == "ratio" else 0)
                        step["goal"].append({"kind": op, "pid": pid, "v": to_units(kind, g[op], sw), "tol": tol})
                    else:
                        raise Fail(f"{sw}: 알 수 없는 goal {g}")
                if not 1 <= len(step["goal"]) <= 8:
                    raise Fail(f"{sw}: try 의 goal 은 1~8개")
                for kn, spec in st.get("knobs", {}).items():
                    if kn not in KNOBS:
                        raise Fail(f"{sw}: 노브 {kn!r} (가능: {KNOBS})")
                    step["knobs"][kn] = pid_of(spec, sw)[0]
                if len(step["knobs"]) > 3:
                    raise Fail(f"{sw}: 화면에는 노브 값이 최대 3개")
                base = apply_set(presets[step["preset"]], step["set"])
                for g in step["goal"]:           # 시작부터 이미 이뤄져 있으면 안 된다
                    if g["kind"] in ("eq", "ge", "le"):
                        kind = KINDS[(g["pid"] >> 3) - 1]
                        cur = param_value(base, g["pid"])
                        done = (abs(cur - g["v"]) <= g["tol"]) if g["kind"] == "eq" else cur >= g["v"] if g["kind"] == "ge" else cur <= g["v"]
                        if done:
                            raise Fail(f"{sw}: 시작 값이 이미 목표를 이룬다({kind}={cur})")
                        if not any(v == g["pid"] for v in step["knobs"].values()):
                            raise Fail(f"{sw}: 목표 값을 바꿀 노브(knobs)가 없다")
            if typ == "page" and ("a" in st or "b" in st):       # 설명 쪽의 연속 시범: A 소리 → B 소리를 두 번
                if "demo" in st:
                    raise Fail(f"{sw}: demo 와 a/b 를 함께 쓸 수 없다")
                for side in ("a", "b"):
                    d = st.get(side)
                    if not d or "note" not in d:
                        raise Fail(f"{sw}: {side} = {{ set = [...], note = \"A3\" }} 가 필요하다")
                    step[side] = {"set": parse_set(d.get("set", []), sw), "note": note_num(d["note"], sw)}
                if st["a"] == st["b"]:
                    raise Fail(f"{sw}: a 와 b 가 같다")
            if typ == "quiz":
                step["answer"] = {"A": 0, "B": 1}.get(st.get("answer"), None)
                if step["answer"] is None:
                    raise Fail(f"{sw}: answer 는 \"A\" 또는 \"B\"")
                for side in ("a", "b"):
                    d = st.get(side)
                    if not d or "note" not in d:
                        raise Fail(f"{sw}: {side} = {{ set = [...], note = \"A3\" }} 가 필요하다")
                    step[side] = {"set": parse_set(d.get("set", []), sw), "note": note_num(d["note"], sw)}
                if st["a"] == st["b"]:
                    raise Fail(f"{sw}: a 와 b 가 같다")
            # 문장
            for m in langs:
                tx = texts[m["code"]].get(sid)
                if not isinstance(tx, dict) or sorted(tx) != sorted(FIELDS[typ]):
                    raise Fail(f"{m['code']}/lessons/{f.name} [{sid}]: 항목은 정확히 {FIELDS[typ]} ({typ})")
                for fld in FIELDS[typ]:
                    key = {"p": f"p_{uid}_{sid}", "i": f"i_{uid}_{sid}", "q": f"q_{uid}_{sid}", "a": f"o_{uid}_{sid}_a",
                           "b": f"o_{uid}_{sid}_b", "why": f"p_{uid}_{sid}_why"}[fld]
                    strings.setdefault(key, {})[m["code"]] = tx[fld]
            steps.append(step)
        for m in langs:
            extra = set(texts[m["code"]]) - ids - {"title"}
            if extra:
                raise Fail(f"{m['code']}/lessons/{f.name}: 구조에 없는 단계 {sorted(extra)}")
        if not steps:
            raise Fail(f"{w}: 단계가 없다")
        nxt = t.get("next", "")
        if nxt not in ("", "groove_tut"):
            raise Fail(f"{w}: next 는 비우거나 \"groove_tut\" (단원을 마친 뒤 SEL 이 여는 곳)")
        units.append({"id": uid, "steps": steps, "next": nxt})
    return units, strings


def param_value(p, pid):
    kind = KINDS[(pid >> 3) - 1]
    op = pid & 7
    if kind in GLOBAL_KINDS:
        return p[kind]
    if kind in ("ratio", "level", "detune", "vsens"):
        return p["op"][op][kind]
    return p["op"][op]["r" if kind[0] == "r" else "l"][int(kind[1]) - 1]


def patch_row(p):
    """fm_patch_t 초기화 한 줄(중괄호 포함)"""
    ops = ", ".join("{%d, %d, %d, %d, 0, {{%s}, {%s}}}" % (o["ratio"], o["detune"], o["level"], o["vsens"],
                    ", ".join(map(str, o["r"])), ", ".join(map(str, o["l"]))) for o in p["op"])
    return f"{{{p['algo'] - 1}, {p['fb']}, {p['trans']}, 0, {{{ops}}}}}"


# 음색 분류(자유 연주의 분류 → 음색 고르기, 순서가 화면의 순서). basic 은 수업용 12개(content/presets.toml), 나머지는 content/library/<분류>.toml
CATS = ["basic", "piano", "epiano", "bell", "organ", "bass", "brass", "strings", "lead", "pluck", "fx", "drum"]


def load_library():
    """-> [(id, 분류 번호, 패치)] 분류 순서대로. id = <분류>_<이름>"""
    out = []
    for ci, cat in enumerate(CATS):
        if cat == "basic":
            continue
        f = CONTENT / "library" / f"{cat}.toml"
        if not f.exists():
            continue
        for name, p in load_presets(f).items():
            out.append((f"{cat}_{name}", ci, p))
    return out


def library_text(langs_codes, lib):
    """언어별 이름·설명: content/<언어>/library.toml 의 [id] n = 이름, d = 한 줄 설명 -> {언어: {키: 문장}}"""
    per = {}
    for code in langs_codes:
        f = CONTENT / code / "library.toml"
        raw = tomllib.loads(f.read_text(encoding="utf-8")) if f.exists() else {}
        d = {}
        for id_, _, _ in lib:
            t = raw.get(id_)
            if not t or not t.get("n") or not t.get("d"):
                raise Fail(f"{code}/library.toml: [{id_}] 에 n(이름)과 d(설명)이 없다")
            d[f"m_lib_{id_}"], d[f"d_lib_{id_}"] = t["n"], t["d"]
        extra = set(raw) - {i for i, _, _ in lib}
        if extra:
            raise Fail(f"{code}/library.toml: 정의 없는 음색 {sorted(extra)}")
        per[code] = d
    return per


def lib_tables(lib, ids):
    """library.h 본문. 전체 음색 번호: 0..L_NPRESET-1 수업용(basic), 그 뒤 라이브러리(분류 순서)"""
    L = ["/* 생성 파일: tools/gen_lessons.py. 직접 고치지 않는다. */", "#pragma once", '#include "lesson.h"', ""]
    L.append(f"#define LIB_N {len(lib)}")
    L.append(f"#define LIB_NCAT {len(CATS)}")
    L.append("static const fm_patch_t LIB_PATCH[LIB_N + 1] = {")
    for id_, _, p in lib:
        L.append(f"    {patch_row(p)}, /* {id_} */")
    L.append("    {0}};")
    L.append("static const uint8_t LIB_CAT[LIB_N + 1] = {" + ", ".join(str(c) for _, c, _ in lib) + ", 0};")
    L.append("static const uint16_t LIB_NAME[LIB_N + 1] = {" + ", ".join(ids[f"m_lib_{i}"] for i, _, _ in lib) + ", 0};")
    L.append("static const uint16_t LIB_DESC[LIB_N + 1] = {" + ", ".join(ids[f"d_lib_{i}"] for i, _, _ in lib) + ", 0};")
    L.append("static const uint16_t LIB_CAT_NAME[LIB_NCAT] = {" + ", ".join(ids[f"n_cat_{c}"] for c in CATS) + "};")
    return "\n".join(L) + "\n"


def c_tables(units, presets, ids):
    """ids: 문자열 키 -> C 상수 이름(S_...). 반환: lessons.h 본문"""
    L = ["/* 생성 파일: tools/gen_lessons.py. 직접 고치지 않는다. */", "#pragma once", '#include "lesson.h"', ""]
    names = list(presets)
    L.append(f"#define L_NPRESET {len(names)}")
    L.append("static const fm_patch_t L_PRESET[L_NPRESET] = {")
    for n in names:
        p = presets[n]
        L.append(f"    {patch_row(p)}, /* {n} */")
    L.append("};")
    L.append("static const uint16_t L_PRESET_NAME[L_NPRESET] = {" + ", ".join(ids[f"n_p_{n}"] for n in names) + "};")
    sets, goals, steps, ulist = [], [], [], []
    knob_idx = {"K1": 0, "K2": 1, "K3": 2, "K4": 3, "ALGO": 4, "PRESET": 5}
    GK = {"key": "GK_KEY", "any": "GK_ANY", "keys": "GK_KEYS", "eq": "GK_EQ", "ge": "GK_GE", "le": "GK_LE", "btn": "GK_BTN", "enc": "GK_ENC", "master": "GK_MASTER"}

    def add_sets(lst):
        first = len(sets)
        sets.extend(lst)
        return first, len(lst)
    for u in units:
        first = len(steps)
        for st in u["steps"]:
            sf, sn = add_sets(st["set"])
            gf = len(goals)
            goals.extend(st["goal"])
            knob = [0] * 6
            for k, pid in st["knobs"].items():
                knob[knob_idx[k]] = pid
            sid = f"{u['id']}_{st['id']}"
            if st["type"] == "page":
                tx, a, b, why = ids[f"p_{sid}"], "0", "0", "0"
            elif st["type"] == "try":
                tx, a, b, why = ids[f"i_{sid}"], "0", "0", "0"
            else:
                tx, a, b, why = ids[f"q_{sid}"], ids[f"o_{sid}_a"], ids[f"o_{sid}_b"], ids[f"p_{sid}_why"]
            af, an = add_sets(st["a"]["set"]) if st["a"] else (0, 0)
            bf, bn = add_sets(st["b"]["set"]) if st["b"] else (0, 0)
            steps.append("    {ST_%s, VIS_%s, %d, %d, %d, %d, %s, %s, %s, %s, %d, %d, %d, %d, {%s}, %dU, %d, %d, %d, %d, %d, %d, %d, %dU}, /* %s */" % (
                st["type"].upper(), st["visual"].upper(), st["vis_op"] - 1, names.index(st["preset"]), st["demo"],
                (st["demo_ms"] + 99) // 100, tx, a, b, why, sf, sn, gf, len(st["goal"]), ", ".join(map(str, knob)), st["mark"], st["answer"],
                st["a"]["note"] if st["a"] else 0, st["b"]["note"] if st["b"] else 0, af, an, bf, bn, st["hl"], sid))
        ulist.append("    {%s, %d, %d, %s}, /* %s */" % (ids[f"t_{u['id']}"], first, len(u["steps"]), "U_NEXT_GTUT" if u["next"] == "groove_tut" else "U_NEXT_NONE", u["id"]))
    L.append("static const pset_t L_SETS[] = {")
    L += [f"    {{{pid}, {v}}}," for pid, v in sets] or ["    {0, 0},"]
    L.append("};")
    L.append("static const goal_t L_GOALS[] = {")
    L += [f"    {{{GK[g['kind']]}, {g['pid']}, {g['v']}, {g['tol']}}}," for g in goals] or ["    {0, 0, 0, 0},"]
    L.append("};")
    L.append("/* type, visual, vis_op, preset, demo_note, demo_ds, s_text, s_a, s_b, s_why, set_first, set_n, goal_first, goal_n, knob[6],")
    L.append("   mark, answer, a_note, b_note, a_set_first, a_set_n, b_set_first, b_set_n, hl */")
    L.append("static const step_t L_STEPS[] = {")
    L += steps or ["    {0},"]
    L.append("};")
    L.append("static const unit_t L_UNITS[] = {")
    L += ulist or ["    {0, 0, 0, 0},"]
    L.append("};")
    L.append(f"#define L_NUNIT {len(ulist)}")
    L.append(f"#define L_NSTEP {len(steps)}")
    L.append("/* 단계 번호 -> 진도 비트의 자리(고정 번호, D54) */")
    L.append("static const uint8_t L_SLOT[L_NSTEP] = {" + ", ".join(str(st["slot"]) for u in units for st in u["steps"]) + "};")
    return "\n".join(L) + "\n"


def describe(units, presets, langs, per):
    """시험 스크립트 생성기(gen_lesson_tests.py)가 읽는 설명: 단계마다 종류·목표·노브·시작 값·문장"""
    out = []
    for u in units:
        steps = []
        for st in u["steps"]:
            sid = f"{u['id']}_{st['id']}"
            d = {"id": st["id"], "slot": st["slot"], "type": st["type"], "answer": st["answer"], "demo": st["demo"], "goal": [], "text": {}, "why": {}, "visual": st["visual"], "vis_op": st["vis_op"], "preset": st["preset"], "set": st["set"], "demo_ms": st["demo_ms"], "a": st["a"], "b": st["b"], "hl": st["hl"], "mark": st["mark"]}
            key = {"page": "p", "try": "i", "quiz": "q"}[st["type"]] + "_" + sid
            for m in langs:
                d["text"][m["code"]] = per[m["code"]][key]
                if st["type"] == "quiz":
                    d["why"][m["code"]] = per[m["code"]][f"p_{sid}_why"]
            base = apply_set(presets[st["preset"]], st["set"])
            for g in st["goal"]:
                e = dict(g)
                if g["pid"]:
                    kind = KINDS[(g["pid"] >> 3) - 1]
                    e["start"] = param_value(base, g["pid"])
                    e["step"] = RANGE[kind][2]
                    e["knob"] = next(k for k, pid in st["knobs"].items() if pid == g["pid"])
                d["goal"].append(e)
            steps.append(d)
        out.append({"id": u["id"], "next": u["next"], "steps": steps})
    return out
