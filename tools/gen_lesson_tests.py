# SPDX-License-Identifier: MPL-2.0
"""모든 수업을 처음부터 끝까지 푸는 시뮬레이터 스크립트를 언어마다 하나씩 만든다.
사용: gen_lesson_tests.py 출력폴더 [--demo]   (--demo: 처음 두 단원만, 단계마다 화면 사진과 소리 파일을 남긴다)  (app/gen/lessons.json 을 읽는다). 만든 스크립트는 tests/sim 과 같은 방식으로 돌린다."""
import json
import math
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
FIRST = 1                                      # 이어하기·넘기기 시험은 1단원(0단원은 기기 둘러보기)에서 한다
BTN_N = ["FX", "SEL", "ENV", "LFO", "EDIT", "GLO", "HOME", "SAVE", "ARP", "SEQ", "PLAY", "REC", "OCT-", "OCT+"]   # plat.h 의 B_*
ENC_N = ["SELECT", "ALGO", "PRESET", "K1", "K2", "K3", "K4"]                                                      # plat.h 의 EN_*
LANG_INDEX = {"ko": 0, "en": 1, "ja": 2}      # 언어 고르는 화면의 순서(content/<언어>/lang.toml 의 order)


def head(s, n=22):
    line = s.split("\n")[0].strip()
    return line[:n].rstrip()


def solve(st):
    """해 보기 단계의 목표를 모두 이루는 시뮬레이터 명령"""
    L = []
    for g in st["goal"]:
        k = g["kind"]
        if k == "key":
            L += [f"key {g['v'] - 53} down 100", "wait 40", f"key {g['v'] - 53} up", "wait 20"]
        elif k == "any":
            L += ["key 0 down 100", "wait 40", "key 0 up", "wait 20"]
        elif k == "btn":
            L += [f"tap {BTN_N[g['v']]}", "wait 40"]
        elif k == "enc":
            L += [f"turn {ENC_N[g['v']]} 1", "wait 40"]
        elif k == "master":
            L += ["master 1200", "wait 100", "master 2048", "wait 100"]        # (시뮬레이터의 master 는 0~4096, 기본 2048. 돌린 뒤 되돌린다)
        elif k == "keys":
            for i in range(g["v"]):
                L += [f"key {i} down 100", "wait 30", f"key {i} up", "wait 20"]
        else:
            d = (g["v"] - g["start"]) / g["step"]
            n = round(d) if k == "eq" else (math.ceil(d) if k == "ge" else -math.ceil(-d))
            if k == "le":
                n = -math.ceil((g["start"] - g["v"]) / g["step"])
            L += [f"turn {g['knob']} {n}", "wait 40"]
    return L


def main():
    out = Path(sys.argv[1])
    demo = "--demo" in sys.argv
    out.mkdir(parents=True, exist_ok=True)
    units = json.loads((ROOT / "app/gen/lessons.json").read_text(encoding="utf-8"))
    langs = [json.loads((ROOT / "app/gen/content_report.json").read_text(encoding="utf-8"))["langs"]][0]
    for lang in langs + ([] if demo else ["persist", "skip"]):
        persist, skipping = lang == "persist", lang == "skip"
        if persist or skipping:
            lang = "en"
        L = ["# 자동 생성(tools/gen_lesson_tests.py): 모든 수업을 끝까지 푼다 — 언어 " + lang, "listen", "wait 600",
             f"turn SELECT {langs.index(lang)}", "tap SEL", "wait 80", "tap SEL", "wait 80", "expect screen 2"]
        for ui, u in list(enumerate(units))[FIRST:FIRST + 1] if persist or skipping else list(enumerate(units))[:3] if demo else list(enumerate(units)):
            if ui:
                L.append("turn SELECT 1")        # (이어하기·넘기기 시험은 0단원 다음 칸으로 한 칸만 간다)
            L += ["tap SEL", "wait 80", "expect screen 7", f"expect unit {ui}"]
            t0 = next(i for i, st in enumerate(u["steps"]) if st["type"] == "try")      # 넘길 해 보기(skip 스크립트만 쓴다)
            for si, st in enumerate(u["steps"]):
                L.append(f"expect step {si}")
                L.append(f"screen_has {head(st['text'][lang])}")
                if demo:
                    tag = f"{lang}_u{ui + 1:02d}_s{si + 1:02d}_{st['type']}"
                    L += ["wait 200", f"shot {tag}.png"]
                    if st["type"] == "page" and st["demo"]:
                        L += [f"wav {tag}.wav", "wait 1500", "wavstop"]
                    elif st["type"] == "quiz":
                        L += [f"wav {tag}.wav", "tap PLAY", "wait 2800", "wavstop"]
                if skipping and st["type"] == "try" and si == t0:      # 넘기기(D15): SEL 한 번은 안내만, 안내가 떠 있는 동안 한 번 더 누르면 넘어간다
                    L += ["tap SEL", "wait 40", f"expect step {si}", "expect solved 0", "expect skip_arm 1", "screen_has Press SEL once more",
                          "tap SEL", "wait 40", "expect skipped 1"]
                    if si + 1 < len(u["steps"]):
                        L += [f"expect step {si + 1}", "screen_has Skipped"]
                    continue
                if st["type"] == "try":
                    if not any(g["kind"] == "btn" and g["v"] == 1 for g in st["goal"]):      # (SEL 이 목표인 단계는 이 확인을 건너뛴다)
                        L += ["tap SEL", "wait 40", f"expect step {si}", "expect solved 0"]      # 마치기 전엔 못 넘어간다
                    L += solve(st)
                    L.append("expect solved 1")
                elif st["type"] == "quiz":
                    L += ["tap SEL" if st["answer"] == 1 else "turn SELECT 1", "wait 30"]
                    if st["answer"] == 0:
                        L.append("tap SEL")
                    L += ["wait 30", "expect wrong 1", "expect solved 0"]
                    L += ["turn SELECT 1" if st["answer"] == 1 else "turn SELECT -1", "wait 30", "tap SEL", "wait 30",
                          "expect solved 1", f"screen_has {head(st['why'][lang])}"]
                else:
                    L.append("expect solved 1")
                L += ["tap SEL", "wait 40"]
            if skipping:
                L += ["expect screen 8", "screen_has Some steps were skipped", "tap SEL", "wait 40", "expect screen 2",
                      "expect done 0", "expect unit_skips 1", "screen_has Orange mark", "reboot", "wait 600", "tap SEL", "wait 80",
                      "expect screen 2", "expect skipped 1", "turn SELECT 1", "wait 30", f"expect cursor {FIRST}", "expect unit_skips 1",
                      "tap SEL", "wait 80", f"expect step {t0}", "expect solved 0"]       # 다시 들어가면 넘긴 단계에서 이어진다
                L += solve(u["steps"][t0]) + ["expect solved 1", "tap SEL", "wait 40", "tap HOME", "wait 40", "expect screen 2",
                                              "expect skipped 0", "expect done 1"]
                continue
            if u.get("next") == "groove_tut":      # 그루브박스 단원: 마치고 SEL 을 누르면 따라 하기가 열린다(D56). 마지막 단원이어야 이어 쓰는 스크립트가 맞는다
                assert ui == len(units) - 1, "next 가 있는 단원은 마지막이어야 한다"
                L += ["expect screen 8", "screen_has SEL", "tap SEL", "wait 200", "expect screen 13", "expect gt_on 1", "expect gt_step 0", "tap HOME", "wait 60",
                      "expect gt_on 0", "tap HOME", "wait 60", "expect screen 1"]
                continue
            L += ["expect screen 8", "tap SEL", "wait 40", "expect screen 2", "expect done 1"]
        if persist:     # 첫 단원만 끝내고 다시 켜도 완료 표시가 남는다
            L += ["reboot", "wait 600", "tap SEL", "wait 80", "expect screen 2", "turn SELECT 1", "wait 30", f"expect cursor {FIRST}", "expect done 1"]
        (out / ("lessons_persist.txt" if persist else "lessons_skip.txt" if skipping else f"{'demo' if demo else 'lessons'}_{lang}.txt")).write_text("\n".join(L) + "\n", encoding="utf-8")
    print(f"gen_lesson_tests: 단원 {len(units)}개 x 언어 {len(langs)}개 스크립트 -> {out}")


if __name__ == "__main__":
    main()
