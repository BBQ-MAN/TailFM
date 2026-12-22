#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# 데모: 호스트 시뮬레이터로 처음 두 단원을 언어마다 처음부터 끝까지 진행하며 화면(PNG)과 소리(WAV)를 out/ 에 남긴다.
set -eu
cd "$(dirname "$0")/.."
./build.sh host > build/demo_build.log 2>&1 || { tail -20 build/demo_build.log; exit 1; }
.venv/bin/python tools/gen_lesson_tests.py build/demo_gen --demo >/dev/null
for t in build/demo_gen/demo_*.txt; do
    lang=$(basename "$t" .txt | sed 's/demo_//')
    mkdir -p "out/$lang"
    if app/build/host/tailfm_host "$t" "out/$lang" > "out/$lang/run.log" 2>&1 && ! grep -q "^FAIL\|EXPECTATIONS FAILED" "out/$lang/run.log"; then
        printf '%s: 화면 %s장, 소리 %s개 -> out/%s/\n' "$lang" "$(ls out/$lang/*.png | wc -l | tr -d ' ')" "$(ls out/$lang/*.wav | wc -l | tr -d ' ')" "$lang"
    else
        echo "$lang: 실패"; grep "^FAIL" "out/$lang/run.log" | head; exit 1
    fi
done
