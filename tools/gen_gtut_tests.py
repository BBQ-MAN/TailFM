# SPDX-License-Identifier: MPL-2.0
"""그루브박스 따라 하기(D56)를 처음부터 끝까지 따라 하는 시뮬레이터 스크립트를 언어마다 하나씩 만든다.
사용: gen_gtut_tests.py 출력폴더   → gtut_<언어>.txt + .post(소리 검사). 문장은 content/<언어>/ui.toml 에서 읽어 화면에 나온 글로 확인한다."""
import sys
import tomllib
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
LANG_INDEX = {"ko": 0, "en": 1, "ja": 2}
# 버튼 번호(plat.h B_*): FX SEL ENV LFO EDIT GLO HOME SAVE ARP SEQ PLAY REC OCT- OCT+
B = {n: i for i, n in enumerate(["FX", "SEL", "ENV", "LFO", "EDIT", "GLO", "HOME", "SAVE", "ARP", "SEQ", "PLAY", "REC", "OCT-", "OCT+"])}


def mask(*names):
    return sum(1 << B[n] for n in names)


def snip(s, n):
    return s.replace("\n", " ").strip()[:n].rstrip()


def build(lang):
    ui = tomllib.loads((ROOT / "content" / lang / "ui.toml").read_text(encoding="utf-8"))
    n = 8 if lang != "en" else 14
    S = lambda k: snip(ui[k], n)
    L = [f"# 자동 생성(tools/gen_gtut_tests.py): 그루브박스 따라 하기 {lang}", "listen", "wait 600", "expect screen 0",
         f"turn SELECT {LANG_INDEX[lang]}", "tap SEL", "wait 100", "expect screen 1",
         f"screen_has {snip(ui['m_gtut'], 6)}", "mark_hash"]

    def open_tut(turn=1):                  # 메뉴 줄: 처음은 0 번(3 칸 아래), 그루브박스를 나온 뒤는 2 번(1 칸 아래)
        return [f"turn SELECT {turn}", "tap SEL", "wait 300", "expect screen 13", "expect gt_on 1", "expect gt_step 0"]

    def key(k, hold=40):
        return [f"key {k} down 100", f"wait {hold}", f"key {k} up", "wait 40"]

    # ---- A. 시작해 한 칸 놓고 HOME 으로 그만둔다: 원래 패턴이 그대로 ----
    L += ["# --- A: 그만두기는 원래 패턴을 돌려놓는다 ---"] + open_tut(3)
    L += [f"screen_has {snip(ui['t_gtut'], 4)}", f"screen_has {S('p_gt_intro')}", "expect g_len 16", "expect gl0.0 0", "expect gl0.8 0", "expect g_bpm 110",
          f"expect buttons {mask('SEL', 'HOME')}", "expect gt_solved 1", "shot gt_a_intro.png", "tap SEL", "wait 60", "expect gt_step 1"] + key(0) + ["expect gl0.0 1"]
    L += ["tap HOME", "wait 100", "expect gt_on 0", "expect screen 13", "expect g_page 0", "expect g_hash_mark 1", "expect g_bpm 118", "expect gl0.0 1" if False else "expect g_len 16"]
    L += ["tap HOME", "wait 100", "expect screen 1", "expect g_run 0"]

    # ---- B. 끝까지 따라 하고 저장 ----
    L += ["# --- B: 처음부터 끝까지 ---", "mark_hash"] + open_tut()
    L += ["tap SEL", "wait 60", "expect gt_step 1", "expect gt_solved 0", f"screen_has {S('p_gt_kick')}", "screen_has 0/2", "expect key_leds 257",
          f"expect buttons {mask('SEL', 'HOME')}", "shot gt_b_kick0.png"]
    L += ["tap SEL", "wait 60", f"screen_has {snip(ui['h_gt_arm'], 8)}", "expect gt_step 1", "expect gt_solved 0", "wait 2700"]      # 한 번만 누르면 넘어가지 않는다
    L += key(0) + ["expect gl0.0 1", "expect gt_solved 0", "screen_has 1/2", "expect key_leds 256"]
    L += key(3) + ["expect gl0.3 1", "expect gt_solved 0", "expect key_leds 264"]                              # 잘못 켠 칸: 꺼야 할 칸도 불이 켜진다
    L += key(3) + ["expect gl0.3 0", "expect key_leds 256"]
    L += key(8) + ["expect gl0.8 1", "expect gt_solved 1", "screen_has 2/2", "expect key_leds 257", "shot gt_b_kick1.png"]
    L += ["tap SEL", "wait 60", "expect gt_step 2", "expect gt_solved 0", "expect g_run 0", f"screen_has {S('p_gt_play1')}", f"expect buttons {mask('SEL', 'HOME', 'PLAY')}"]
    L += ["wav gt_kick.wav", "tap PLAY", "wait 4600", "wavstop", "expect g_run 1", "expect gt_solved 1", "shot gt_b_play1.png"]
    L += ["tap SEL", "wait 60", "expect gt_step 3", "expect gt_solved 0", f"screen_has {S('p_gt_lane_sn')}", "expect g_run 1", "turn K1 1", "wait 60", "expect g_lane 1", "expect gt_solved 1"]
    L += ["tap SEL", "wait 60", "expect gt_step 4", "expect gt_solved 0", f"screen_has {S('p_gt_snare')}", "expect key_leds 4112"] + key(4) + key(12) + ["expect gl1.4 1", "expect gl1.12 1", "expect gt_solved 1", "shot gt_b_snare.png"]
    L += ["wav gt_snare.wav", "wait 4400", "wavstop"]
    L += ["tap SEL", "wait 60", "expect gt_step 5", f"screen_has {S('p_gt_lane_hat')}", "tap SEL", "wait 60", f"screen_has {snip(ui['h_gt_arm'], 8)}", "tap SEL", "wait 60",      # 넘기기: 두 번 눌러 대신 해 준다
          "expect g_lane 2", "expect gt_solved 1", "expect gt_step 5"]
    L += ["tap SEL", "wait 60", "expect gt_step 6", f"screen_has {S('p_gt_hat')}", "expect key_leds 17476", "expect gt_solved 0"] + key(2) + ["expect gl2.2 1", "screen_has 1/4"]
    L += ["tap SEL", "wait 60", "tap SEL", "wait 60", "expect gt_solved 1", "expect gl2.6 1", "expect gl2.10 1", "expect gl2.14 1", "screen_has 4/4", "shot gt_b_hat.png"]   # 남은 칸은 대신 놓아 준다
    L += ["wav gt_hat.wav", "wait 4400", "wavstop"]
    L += ["tap SEL", "wait 60", "expect gt_step 7", f"screen_has {S('p_gt_play2')}", "expect gt_solved 1"]                         # 이미 재생 중이면 바로 통과
    L += ["tap SEL", "wait 60", "expect gt_step 8", "expect gt_solved 0", f"screen_has {S('p_gt_bass_sel')}", "turn SELECT 1", "wait 60", "expect g_track 1", "expect gt_solved 1", "shot gt_b_bass_row.png"]
    L += ["tap SEL", "wait 60", "expect gt_step 9", f"screen_has {S('p_gt_bass')}", "expect key_leds 257"] + key(0) + key(8) + ["expect gs1.0 1", "expect gs1.8 1", "expect gt_solved 1", "shot gt_b_bass.png"]
    L += ["wav gt_bass.wav", "wait 4400", "wavstop"]
    L += ["tap SEL", "wait 60", "expect gt_step 10", "tap SEL", "wait 60", "expect gt_step 11", f"screen_has {S('p_gt_save')}", "expect gt_empty 2", "expect gt_dest 14", "screen_has P15",
          f"expect buttons {mask('SEL', 'HOME', 'PLAY', 'SAVE')}", "expect gt_saved 0", "expect gt_solved 0", "shot gt_b_save.png",
          "turn ALGO 1", "wait 60", "expect gt_dest 15", "screen_has P16", "turn ALGO 5", "wait 60", "expect gt_dest 15", "turn ALGO -1", "wait 60", "expect gt_dest 14",
          "expect g_same13 1", "tap SAVE", "wait 400", "expect gt_saved 1", "expect gt_solved 1", "expect g_cur_pat 14", "expect g_run 0",
          "expect g_same0 1", "expect g_same1 1", "expect g_same13 1", "expect g_same14 0", "expect gl0.0 1", "expect gl1.4 1", "expect gs1.8 1", "expect gl2.14 1", "shot gt_b_saved.png"]
    L += ["tap SEL", "wait 60", "expect gt_step 12", f"screen_has {S('p_gt_done')}", "shot gt_b_done.png", "tap SEL", "wait 100", "expect gt_on 0", "expect screen 13", "expect g_page 0",
          "expect g_cur_pat 14", "expect g_same0 1", "expect g_bpm 110", "expect g_mute 0", "expect g_solo 0"]
    L += ["reboot", "wait 800", "expect g_cur_pat 14", "expect g_same0 1", "expect g_same13 1", "expect gl0.0 1", "expect gl0.8 1", "expect gl1.12 1", "expect gl2.10 1", "expect gs1.8 1", "expect g_bpm 110"]

    # ---- C. 빈 칸이 하나도 없으면 저장하지 않고 설명만(저장해 둔 패턴을 지킨다) ----
    L += ["# --- C: 빈 칸 없음 ---", "turn SELECT 2", "tap SEL", "wait 300", "expect screen 13", "turn ALGO 1", "wait 60", "expect g_cur_pat 15",
          "tap EDIT", "wait 60", "expect g_page 3", "tap SEL", "wait 100", "expect g_page 0", "mark_hash",
          "tap HOME", "wait 100", "expect screen 1"] + open_tut()
    L += ["expect g_cur_pat 15"]
    # 단계마다 SEL 횟수: 풀지 못한 단계는 세 번(한 번 안내·두 번 대신 해 줌·세 번 다음), 이미 푼 단계(설명, 재생 중이면 듣기)는 한 번
    for taps in (1, 3, 3, 3, 3, 3, 3, 1, 3, 3, 1):
        L += ["tap SEL", "wait 50"] * taps
    L += ["expect gt_step 11", "expect gt_empty 0", f"screen_has {S('p_gt_noslot')}", "expect gt_solved 1", f"expect buttons {mask('SEL', 'HOME', 'PLAY')}"]
    L += ["tap SAVE", "wait 100", "expect gt_saved 0", "shot gt_c_noslot.png", "tap SEL", "wait 60", "expect gt_step 12", "tap SEL", "wait 100", "expect gt_on 0",
          "expect g_hash_mark 1", "expect g_same15 1", "expect g_run 0"]
    return L


def main():
    out = Path(sys.argv[1])
    out.mkdir(parents=True, exist_ok=True)
    for lang in LANG_INDEX:
        (out / f"gtut_{lang}.txt").write_text("\n".join(build(lang)) + "\n", encoding="utf-8")
        post = out / f"gtut_{lang}.post"
        post.write_text('#!/bin/sh\ncd "$(dirname "$0")/../.."\n.venv/bin/python tools/wav_check.py gtut "$1" | tail -1\n', encoding="utf-8")
        post.chmod(0o755)
    print(f"gen_gtut_tests: {out}/gtut_*.txt")


if __name__ == "__main__":
    main()
