# SPDX-License-Identifier: MPL-2.0
"""버튼 안내 검사: 화면 아래 안내 줄에 이름이 나온 버튼은 그 화면에서 실제로 쓰이는 버튼이어야 하고,
쓰지 않는 버튼을 누르면 '여기서 쓰지 않아요' 안내가 떠야 한다.

  check_footers.py static          안내 줄(content/<언어>/ui.toml)의 버튼 이름이 아래 표(CTX)의 '쓰는 버튼' 안에 드는지 정적으로 본다
  check_footers.py gen OUT         시뮬레이터 스크립트 OUT/m9_buttons.txt 를 만든다: 화면마다 `expect buttons`(실제로 쓰는 버튼 묶음),
                                   안내 줄이 화면에 그려졌는지, 쓰지 않는 버튼마다 안내가 뜨는지 확인

'쓰는 버튼'의 진실은 앱의 active_buttons() 하나(불 켜지는 버튼·안내·시험이 모두 이것을 본다)이고, 이 표는 그것이 맞는지 시험하는 쪽이다."""
import json
import re
import sys
import tomllib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import gen_lesson_tests as G          # noqa: E402

ROOT = Path(__file__).resolve().parent.parent
BTN = {n: i for i, n in enumerate(G.BTN_N)}

# 화면 종류 -> (안내 줄 키, 쓰는 버튼). SELECT(돌리는 노브)는 버튼이 아니라서 넣지 않는다.
CTX = {
    "lang": ("h_lang", {"SEL"}),
    "menu": ("h_menu", {"SEL"}),
    "learn": ("h_learn", {"SEL", "HOME"}),
    "page_snd": ("h_page", {"SEL", "HOME", "PLAY"}),
    "page_np": ("h_page_np", {"SEL", "HOME"}),
    "try": ("h_try", {"SEL", "HOME", "PLAY"}),
    "quiz": ("h_quiz", {"SEL", "HOME", "PLAY"}),
    "udone": ("h_unit_done", {"SEL", "HOME"}),
    "udone_groove": ("h_unit_done_groove", {"SEL", "HOME"}),       # 15단원을 마친 화면(SEL = 그루브박스 따라 하기)
    "free": ("h_free", {"SEL", "HOME", "OCT-", "OCT+", "FX", "GLO", "SAVE", "ARP", "PLAY"}),
    "free_env": ("h_free_env", {"SEL", "HOME", "OCT-", "OCT+", "FX", "GLO", "SAVE", "ARP", "PLAY"}),
    "play": ("h_play", {"SEL", "HOME", "OCT-", "OCT+", "FX", "GLO", "SAVE", "ARP", "PLAY", "EDIT"}),
    "groove": ("h_groove", {"SEL", "HOME", "PLAY", "REC", "ENV", "LFO", "GLO", "EDIT", "SAVE", "SEQ", "OCT-", "OCT+"}),
    "gtut": ("h_gt_next", {"SEL", "HOME"}),                 # 따라 하기 첫 화면(PLAY 는 두 번째 단계부터)
    "chal": ("h_chal", {"SEL", "HOME", "PLAY"}),
    "settings": ("h_settings", {"SEL", "HOME"}),
}


PRE = {"quiz": ["tap PLAY", "wait 2800"]}          # 퀴즈는 두 소리를 한 번 듣기 전에는 안내 줄 자리에 'PLAY로 두 소리를…' 가 뜬다


def footer_buttons(text):
    """안내 줄에서 버튼 이름을 뽑는다. 'SELECT'(노브)는 버튼이 아니고, 'OCT+/-' 는 두 버튼"""
    names = set()
    for m in re.finditer(r"OCT\+/-|OCT[+-]|SELECT|SEL|PLAY|HOME|FX|ENV|LFO|EDIT|GLO|SAVE|ARP|SEQ|REC", text):
        t = m.group(0)
        if t == "SELECT":
            continue
        names |= {"OCT+", "OCT-"} if t == "OCT+/-" else {t}
    return names


def ui_strings(lang):
    return tomllib.loads((ROOT / "content" / lang / "ui.toml").read_text(encoding="utf-8"))


def find_key(d, key):
    """ui.toml 은 표 안에 키가 있을 수 있어 재귀로 찾는다"""
    if key in d:
        return d[key]
    for v in d.values():
        if isinstance(v, dict):
            r = find_key(v, key)
            if r is not None:
                return r
    return None


def static_check():
    bad = 0
    for lang in ("ko", "en", "ja"):
        ui = ui_strings(lang)
        for ctx, (key, use) in CTX.items():
            text = find_key(ui, key)
            if text is None:
                print(f"실패 {lang}.{key}: 안내 줄이 없다")
                bad += 1
                continue
            extra = footer_buttons(text) - use
            if extra:
                print(f"실패 {lang}.{key}({ctx}): 안내 줄에 쓰지 않는 버튼이 있다 {sorted(extra)}")
                bad += 1
    print(f"버튼 안내(정적): 화면 {len(CTX)}종 x 언어 3, 실패 {bad}")
    return bad


def mask(names):
    return sum(1 << BTN[n] for n in names)


def block(ctx, text):
    """한 화면의 확인: 쓰는 버튼 묶음·안내 줄이 그려졌는지, 쓰지 않는 버튼마다 안내"""
    key, use = CTX[ctx]
    L = [f"# --- {ctx}: {key} ---"] + PRE.get(ctx, []) + [f"expect buttons {mask(use)}", f"screen_has {text}"]
    for n in G.BTN_N:
        if n not in use:
            L += [f"tap {n}", f"expect toast {BTN[n]}"]
    L += ["wait 2700", "expect toast -1"]
    for n in sorted(use - {"SEL"}):                       # 쓰는 버튼은 안내를 띄우지 않는다(SEL 은 화면마다 다른 동작이라 건너뛴다)
        if n in ("PLAY",):
            L += [f"tap {n}", "expect toast -1", "wait 400"]
            if ctx in ("free", "free_env", "play", "groove"):          # PLAY 는 자유 연주에서 홀드, 그루브박스에서 시작: 한 번 더 눌러 되돌린다
                L += [f"tap {n}", "wait 200"]
    return L


def build(units, lang="ko"):
    ui = ui_strings(lang)
    foot = {c: find_key(ui, k) for c, (k, _) in CTX.items()}
    L = ["# 자동 생성(tools/check_footers.py): 화면마다 쓰는 버튼·안내 줄·안 쓰는 버튼 안내", "listen", "wait 600", "expect screen 0"]
    L += block("lang", foot["lang"])
    L += [f"turn SELECT {G.LANG_INDEX[lang]}", "tap SEL", "wait 80", "expect screen 1"]
    L += block("menu", foot["menu"])
    L += ["tap SEL", "wait 80", "expect screen 2"]
    L += block("learn", foot["learn"])
    seen = set()
    for ui_i, u in enumerate(units[:2]):                  # 0단원(둘러보기)과 1단원
        if ui_i:
            L.append("turn SELECT 1")
        L += ["tap SEL", "wait 80", "expect screen 7"]
        for si, st in enumerate(u["steps"]):
            snd = bool(st["demo"] or st["a"])
            kind = ("quiz" if st["type"] == "quiz" else "try" if st["type"] == "try" else "page_snd" if snd else "page_np")
            if st["type"] == "try" and any(g["kind"] in ("btn", "enc", "master") for g in st["goal"]):
                kind = None                               # 목표가 버튼인 해 보기는 그 버튼도 쓰인다(수업 시험이 따로 본다)
            L += [f"expect step {si}", "wait 150"]
            if kind and kind not in seen:
                seen.add(kind)
                L += block(kind, foot[kind])
            if st["type"] == "try":
                L += G.solve(st)
            elif st["type"] == "quiz":
                L += (["tap SEL"] if st["answer"] == 0 else ["turn SELECT 1", "tap SEL"]) + ["wait 30", "expect solved 1"]
            L += ["tap SEL", "wait 40"]
        L += ["expect screen 8"]
        if ui_i == 0:
            L += block("udone", foot["udone"])
        L += ["tap SEL", "wait 40", "expect screen 2"]
    L += ["tap HOME", "wait 60", "turn SELECT -3", "turn SELECT 1", "tap SEL", "wait 100", "expect screen 3"]
    L += block("free", foot["free"])
    L += ["tap SEL", "wait 80"] + block("free_env", foot["free_env"])
    L += ["tap GLO", "wait 60"] + block("play", foot["play"]) + ["tap HOME", "wait 60"]        # 연주 설정 화면(EDIT = 처음 값)
    L += ["tap HOME", "wait 60", "turn SELECT 1", "tap SEL", "wait 100", "expect screen 13"] + block("groove", foot["groove"])
    L += ["tap HOME", "wait 60", "turn SELECT 1", "tap SEL", "wait 100", "expect screen 13", "expect gt_on 1"] + block("gtut", foot["gtut"])
    L += ["tap HOME", "wait 60", "expect gt_on 0", "tap HOME", "wait 60", "turn SELECT 2", "tap SEL", "wait 100", "expect screen 9"] + block("chal", foot["chal"])
    L += ["tap HOME", "wait 60", "turn SELECT 1", "tap SEL", "wait 100", "expect screen 4"] + block("settings", foot["settings"])
    missing = {"page_snd", "page_np", "try", "quiz"} - seen
    if missing:
        raise SystemExit(f"수업에서 못 찾은 화면 종류: {missing}")
    return L


def main():
    cmd = sys.argv[1] if len(sys.argv) > 1 else ""
    if cmd == "static":
        sys.exit(1 if static_check() else 0)
    if cmd == "gen":
        units = json.loads((ROOT / "app/gen/lessons.json").read_text(encoding="utf-8"))
        out = Path(sys.argv[2])
        out.mkdir(parents=True, exist_ok=True)
        (out / "m9_buttons.txt").write_text("\n".join(build(units)) + "\n", encoding="utf-8")
        print(f"check_footers: {out}/m9_buttons.txt")
    else:
        print(__doc__)
        sys.exit(2)


if __name__ == "__main__":
    main()
