#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# README 용 주요 화면: 언어마다 메뉴·수업(그림 종류별)·자유 연주·소리 맞히기·넘기기·엔벨로프·블루투스를 찍어 docs/screenshots/ 에 둔다.
set -eu
cd "$(dirname "$0")/.."
./build.sh host > build/shots_build.log 2>&1 || { tail -20 build/shots_build.log; exit 1; }
mkdir -p build/shots docs/screenshots
.venv/bin/python - <<'PY'
import json
from pathlib import Path
units = json.loads(Path("app/gen/lessons.json").read_text(encoding="utf-8"))
ids = [u["id"] for u in units]
def walk(uid, want, name, first=False):
    """단원 uid 를 열어, 설명 쪽을 넘기며 want 번째(1부터) 쪽을 찍는다"""
    ui = ids.index(uid)
    L = ([] if first else ["tap HOME", "wait 60"]) + ["turn SELECT -20", "wait 30", f"turn SELECT {ui}", "wait 30", "tap SEL", "wait 120"]
    for _ in range(want - 1):
        L += ["tap SEL", "wait 60"]
    return L + ["wait 300", f"shot {name}.png"]
def menu(n):
    """메뉴에서 n번째 항목(0 배우기 · 1 자유 연주 · 2 그루브박스 · 3 비트 따라 만들기 · 4 소리 맞히기 · 5 설정)을 연다"""
    return ["turn SELECT -9", "wait 30"] + ([f"turn SELECT {n}", "wait 30"] if n else []) + ["tap SEL", "wait 100"]
for i, lang in enumerate(["ko", "en", "ja"]):
    L = ["listen", "wait 600", f"turn SELECT {i}", "wait 30", f"shot {lang}_1_lang.png", "tap SEL", "wait 100", f"shot {lang}_2_menu.png", "tap ARP", "wait 100", f"shot {lang}_2b_toast.png", "wait 2700"]
    L += ["tap SEL", "wait 100", f"shot {lang}_3_units.png"]
    L += walk("u01", 1, f"{lang}_4_wave", True) + walk("u03", 4, f"{lang}_5_spectrum") + walk("u06", 2, f"{lang}_6_envelope") + walk("u08", 3, f"{lang}_7_algo")
    L += ["tap HOME", "wait 60", "tap HOME", "wait 60"] + menu(1) + ["turn PRESET 6", "wait 100", f"shot {lang}_8_free.png"]
    L += ["tap SEL", "tap SEL", "tap SEL", "wait 100", "key 5 down 100", "wait 600", f"shot {lang}_8b_free_scope.png", "key 5 up", "wait 800", "tap SEL", "wait 100"]
    L += ["tap HOME", "wait 60"] + menu(4) + [f"shot {lang}_9_challenge.png"]
    # 넘기기: 첫 단원의 첫 해 보기에서 SEL 한 번(안내) -> 한 번 더(넘김) -> 목록의 표시
    t0 = next(i for i, st in enumerate(units[1]["steps"]) if st["type"] == "try")      # 0단원은 기기 둘러보기: 넘기기는 1단원에서
    L += ["tap HOME", "wait 60"] + menu(0) + ["turn SELECT -20", "wait 30", "turn SELECT 1", "wait 30", "tap SEL", "wait 120"]
    L += ["tap SEL", "wait 60"] * t0
    L += ["wait 300", f"shot {lang}_10_skip_try.png", "tap SEL", "wait 100", f"shot {lang}_11_skip_ask.png", "tap SEL", "wait 100",
          f"shot {lang}_12_skipped.png", "tap HOME", "wait 100", f"shot {lang}_13_units_skip.png"]
    # 자유 연주 엔벨로프 편집(앞의 자유 연주 화면에서 고른 종 음색): 속도 화면, 레벨 화면
    L += ["tap HOME", "wait 60"] + menu(1) + ["turn SELECT 1", "wait 30",
          "tap SEL", "wait 100", "turn K2 -12", "wait 60", f"shot {lang}_14_env_rate.png", "tap SEL", "wait 100", "turn K1 -8", "wait 60",
          f"shot {lang}_15_env_level.png"]
    # 블루투스(D7): 처음 안내 -> 설정 화면(폰·컴퓨터가 붙은 모습) -> 건반 찾기(시뮬레이터의 대역 장치)
    L += ["tap HOME", "wait 60"] + menu(5) + ["turn SELECT 1", "wait 30", "tap SEL", "wait 100",
          f"shot {lang}_16_bt_info.png", "tap SEL", "wait 100", "ble connect", "wait 100", f"shot {lang}_17_bt.png",
          "turn SELECT 1", "wait 30", "tap SEL", "wait 1000", f"shot {lang}_18_bt_find.png"]
    # 3회차: 자유 연주의 음색 고르기(FX)·연주 설정(GLO)·소리 저장(SAVE), 그루브박스 메인·예제 목록·설정
    L += ["tap HOME", "wait 60"] * 4 + menu(1) + ["tap FX", "wait 100", "turn SELECT 3", "wait 60", f"shot {lang}_24_browse.png", "tap HOME", "wait 60",
          "tap GLO", "wait 100", "turn K3 2", "wait 60", f"shot {lang}_25_play_a.png", "tap GLO", "wait 100", f"shot {lang}_26_play_b.png",
          "tap HOME", "wait 60", "tap HOME", "wait 60"] + menu(2) + ["wait 300", f"shot {lang}_27_groove.png", "tap PLAY", "wait 1500", f"shot {lang}_28_groove_play.png", "tap PLAY", "wait 100",
          "tap EDIT", "wait 100", "turn SELECT 3", "wait 60", f"shot {lang}_29_groove_ex.png", "tap HOME", "wait 60", "tap GLO", "wait 100", f"shot {lang}_30_groove_set.png"]
    # 3b회차(D51): 상단 줄 — 자유 연주에서 MASTER 를 돌리면 위쪽에 볼륨 팝업, 배터리 5 % 이하(빨강 + 저장 권유), 충전 중(번개), 수업 화면의 상단 줄
    L += ["tap HOME", "wait 60", "tap HOME", "wait 60"] + menu(1) + ["master 2048", "wait 1600", "master 3000", "wait 150", f"shot {lang}_31_volume.png", "wait 1500",
          "batt 560 0 0", "wait 800", f"shot {lang}_32_lowbat.png", "wait 5200", "batt 560 2 1", "wait 800", f"shot {lang}_33_charging.png", "batt off", "wait 800", "master pot"]
    # 4회차(D56): 비트 따라 만들기 — 소개, 킥을 놓을 칸 안내(주황 상자), 저장 단계
    L += ["tap HOME", "wait 60", "tap HOME", "wait 60"] + menu(3) + ["wait 300", f"shot {lang}_34_gtut_intro.png", "tap SEL", "wait 200", f"shot {lang}_35_gtut_kick.png"]
    Path(f"build/shots/shots_{lang}.txt").write_text("\n".join(L) + "\n", encoding="utf-8")
PY
for lang in ko en ja; do
    app/build/host/tailfm_host "build/shots/shots_$lang.txt" docs/screenshots > "build/shots/$lang.log" 2>&1 || { tail -5 "build/shots/$lang.log"; exit 1; }
done
# 저장소가 커지지 않게 256색으로 줄인다
.venv/bin/python - <<'PY'
from pathlib import Path
from PIL import Image
for f in Path('docs/screenshots').glob('*.png'):
    Image.open(f).convert('RGB').quantize(256).save(f, optimize=True)
PY
# 0단원(기기 둘러보기)과 해 보기의 그림은 체감 시험이 찍은 것을 가져온다(verify.sh 가 build/exp/<언어>/ 에 둔다)
.venv/bin/python - <<'PY'
from pathlib import Path
from PIL import Image
for lang in ("ko", "en", "ja"):
    for src, dst in (("u00_intro_1", "19_tour_intro"), ("u00_try_k1_after", "20_tour_k1"), ("u00_unused_1", "21_tour_unused"),
                     ("u10_try_tine_level_after", "22_spectrum_hold"), ("u06_try_release_after", "23_envelope_dot")):
        p = Path(f"build/exp/{lang}/{src}.png")
        if p.exists():
            Image.open(p).convert('RGB').quantize(256).save(f"docs/screenshots/{lang}_{dst}.png", optimize=True)
PY
ls docs/screenshots | wc -l
