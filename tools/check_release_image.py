#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""일반(배포용) 빌드 이미지에 시험용 기능이 없는지 확인한다(D35·D59). app/build/ 의 디스어셈블리(tailfm.dis)에서 함수 이름표를 읽는다.
  check_release_image.py          일반 빌드: 화면 거울·USB 오디오·시험용 SysEx 이름표가 하나도 없어야 한다
  check_release_image.py --test   시험 빌드(tools/build_test_fw.sh): 위 셋이 모두 있어야 한다(이 검사가 눈이 먼 게 아닌지 본다)
firmware.json 의 features 도 같이 본다(usb-audio-in/out)."""
import json
import re
import sys
from pathlib import Path

B = Path(__file__).resolve().parent.parent / "app" / "build"
# 이름표 하나라도 걸리면 그 기능이 이미지에 들어 있다고 본다(app_sysex·app_expect 는 app.c 가 거울 또는 시뮬레이터에서만 만든다)
FEATURES = {
    "화면 거울": r"mirror",
    "USB 오디오": r"uac_|usb_audio",
    "시험용 SysEx(앱)": r"app_sysex$|app_expect$",
}


def main():
    want = "--test" in sys.argv
    labels = set(re.findall(r"^([A-Za-z_][A-Za-z0-9_.$]*):$", (B / "tailfm.dis").read_text(errors="replace"), re.M))
    feats = json.loads((B / "firmware.json").read_text()).get("hardware", {}).get("features", [])
    bad = 0
    for name, pat in FEATURES.items():
        hit = sorted(l for l in labels if re.search(pat, l))
        ok = bool(hit) if want else not hit
        bad += not ok
        print(f"{'ok  ' if ok else '실패'} {name}: {'있음' if hit else '없음'}" + (f" ({', '.join(hit[:4])}{' …' if len(hit) > 4 else ''})" if hit else ""))
    audio = [f for f in feats if f.startswith("usb-audio")]
    ok = bool(audio) if want else not audio
    bad += not ok
    print(f"{'ok  ' if ok else '실패'} firmware.json features 의 USB 오디오: {audio or '없음'}")
    print(f"{'시험 빌드' if want else '일반 빌드'} 이미지 검사: " + ("통과" if not bad else f"{bad}가지 실패"))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
