#!/bin/sh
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
for i, lang in enumerate(["ko", "en", "ja"]):
    L = ["listen", "wait 600", f"turn SELECT {i}", "wait 30", f"shot {lang}_1_lang.png", "tap SEL", "wait 100", f"shot {lang}_2_menu.png"]
    L += ["tap SEL", "wait 100", f"shot {lang}_3_units.png"]
    L += walk("u01", 1, f"{lang}_4_wave", True) + walk("u03", 4, f"{lang}_5_spectrum") + walk("u06", 2, f"{lang}_6_envelope") + walk("u08", 3, f"{lang}_7_algo")
    L += ["tap HOME", "wait 60", "tap HOME", "wait 60", "turn SELECT 1", "wait 30", "tap SEL", "wait 100", "turn PRESET 6", "wait 100", f"shot {lang}_8_free.png"]
    L += ["tap HOME", "wait 60", "turn SELECT 1", "wait 30", "tap SEL", "wait 100", f"shot {lang}_9_challenge.png"]
    # 넘기기: 첫 단원의 첫 해 보기에서 SEL 한 번(안내) -> 한 번 더(넘김) -> 목록의 표시
    t0 = next(i for i, st in enumerate(units[0]["steps"]) if st["type"] == "try")
    L += ["tap HOME", "wait 60", "turn SELECT -5", "wait 30", "tap SEL", "wait 100", "tap SEL", "wait 120"]
    L += ["tap SEL", "wait 60"] * t0
    L += ["wait 300", f"shot {lang}_10_skip_try.png", "tap SEL", "wait 100", f"shot {lang}_11_skip_ask.png", "tap SEL", "wait 100",
          f"shot {lang}_12_skipped.png", "tap HOME", "wait 100", f"shot {lang}_13_units_skip.png"]
    # 자유 연주 엔벨로프 편집(앞의 자유 연주 화면에서 고른 종 음색): 속도 화면, 레벨 화면
    L += ["tap HOME", "wait 60", "turn SELECT 1", "wait 30", "tap SEL", "wait 100", "turn SELECT 1", "wait 30",
          "tap SEL", "wait 100", "turn K2 -12", "wait 60", f"shot {lang}_14_env_rate.png", "tap SEL", "wait 100", "turn K1 -8", "wait 60",
          f"shot {lang}_15_env_level.png"]
    # 블루투스(D7): 처음 안내 -> 설정 화면(폰·컴퓨터가 붙은 모습) -> 건반 찾기(시뮬레이터의 대역 장치)
    L += ["tap HOME", "wait 60", "turn SELECT 2", "wait 30", "tap SEL", "wait 100", "turn SELECT 1", "wait 30", "tap SEL", "wait 100",
          f"shot {lang}_16_bt_info.png", "tap SEL", "wait 100", "ble connect", "wait 100", f"shot {lang}_17_bt.png",
          "turn SELECT 1", "wait 30", "tap SEL", "wait 1000", f"shot {lang}_18_bt_find.png"]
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
ls docs/screenshots | wc -l
