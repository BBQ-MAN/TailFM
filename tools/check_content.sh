#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# 콘텐츠 검사: 변환(구조·문장 짝·글자 있음) + 글자 폭·줄 수 시험 + 수업 자동 풀이. 몇 초면 끝난다.
set -eu
cd "$(dirname "$0")/.."
.venv/bin/python tools/gen_content.py
mkdir -p build/unit
CF="-std=c99 -O2 -ffp-contract=off -Wall -Wextra -Werror -Ibase/include -Iapp/text -Iapp/gen -Iapp/engine -Iapp/lesson -Itests/unit"
cc $CF tests/unit/text_test.c app/text/tt_text.c -o build/unit/text_test -lm
cc $CF tests/unit/lesson_test.c app/engine/fm_engine.c -o build/unit/lesson_test -lm
build/unit/text_test
build/unit/lesson_test
