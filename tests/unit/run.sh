#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# 호스트 단위 테스트: 각 시험을 경고를 오류로 보고 컴파일해 실행한다. (경고 하나라도 있으면 실패)
set -eu
cd "$(dirname "$0")/../.."
OUT=build/unit
mkdir -p "$OUT"
CF="-std=c99 -O2 -ffp-contract=off -Wall -Wextra -Werror -Ibase/include -Iapp/text -Iapp/gen -Iapp/engine -Iapp/lesson -Iapp/play -Itests/unit"
run() { # 이름 소스... (링크 옵션은 -l로 시작하는 인자)
    name=$1; shift
    cc $CF "tests/unit/$name.c" "$@" -o "$OUT/$name" -lm
    "$OUT/$name"
}
run text_test app/text/tt_text.c
run algo_layout_test app/engine/fm_engine.c app/text/tt_text.c
run engine_test app/engine/fm_engine.c
run lesson_test app/engine/fm_engine.c
run settings_test app/engine/fm_engine.c
run challenge_test app/engine/fm_engine.c
run chord_test app/engine/fm_engine.c
run scope_test
run drum_test
run groove_test
run perf_test
run power_test
