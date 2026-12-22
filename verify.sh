#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# 꼬리FM 전체 검증: 콘텐츠 변환 + 호스트 빌드(우리 파일의 경고는 오류) + 단위 테스트 + 시뮬레이터 스크립트
#                  (--fw 를 주면 컨테이너 펌웨어 빌드와 이미지 검사까지)
set -eu
cd "$(dirname "$0")"
mkdir -p build/sim

# --device: 실기기에서 체감 시험(시험 빌드(tools/build_test_fw.sh) 이 깔려 있어야 한다). FM1_PY: mido+python-rtmidi 가 있는 파이썬
if [ "${1:-}" = "--device" ]; then
    lang=${DEVICE_LANG:-ko}
    out=build/device; md=docs/device-run-latest.md; perf=--perf       # (ko 가 기본. en·ja 는 따로 폴더·보고서를 쓰고 수치(--perf)는 재지 않는다)
    [ "$lang" = ko ] || { out=build/device_$lang; md=docs/device-run-$lang.md; perf=; }
    mkdir -p "$out"
    .venv/bin/python tools/experience.py gen "$out" "$lang" > /dev/null
    "${FM1_PY:-python3}" tools/device_run.py "$out/exp_$lang.txt" "$out" $perf
    exec .venv/bin/python -W ignore tools/experience.py check "$out" --md "$md"
fi
step() { printf '\n== %s ==\n' "$1"; }
FAIL=0

step "콘텐츠 변환·호스트 빌드"
if ! ./build.sh host > build/build.log 2>&1; then
    cat build/build.log
    echo "빌드 실패"
    exit 1
fi
# fm1-base 자신의 파일 경고는 우리가 고치지 않는다. 우리 파일(app/)의 경고는 오류로 본다.
if grep -E "^$PWD/app/[^ ]*:[0-9]+:[0-9]+: (warning|error)" build/build.log; then
    echo "우리 코드에 경고가 있다(오류로 처리)"
    exit 1
fi
grep -E "^host " build/build.log

step "단위 테스트"
if tests/unit/run.sh > build/unit.log 2>&1; then cat build/unit.log; else cat build/unit.log; echo "단위 테스트 실패"; FAIL=1; fi

# 그래프 새로 고침(D34): 앱 프레임은 16 ms 간격이라 LIVE_MS 가 32 ms 를 넘으면 세 프레임마다 그려져 목표(30 장/초)의 70 % 로 떨어진다(실기기에서 잰 결함)
live_ms=$(sed -n 's/^#define LIVE_MS \([0-9]*\).*/\1/p' app/free_ui.c)
if [ -z "$live_ms" ] || [ "$live_ms" -gt 32 ]; then echo "LIVE_MS=$live_ms: 32 이하여야 한다(D34)"; FAIL=1; else echo "그래프 새로 고침 LIVE_MS $live_ms ms (두 프레임 간격 이하)"; fi

.venv/bin/python tests/tools/test_slots.py || FAIL=1                 # 진도 고정 번호: 단계 삽입·삭제·순서 바꿈(D54)
.venv/bin/python tests/tools/test_device_master.py || FAIL=1          # 시험 도구가 끝날 때 MASTER 고정을 푸는지(3회차 피드백 2)

step "시뮬레이터 스크립트 테스트"
HOST=app/build/host/tailfm_host
run_sim() {
    t=$1
    out=build/sim/$(basename "$t" .txt)
    mkdir -p "$out"
    if $HOST "$t" "$out" > "$out.log" 2>&1 && ! grep -q "^FAIL\|EXPECTATIONS FAILED" "$out.log"; then
        post="${t%.txt}.post"
        if [ -x "$post" ] && ! "$post" "$out" > "$out.post.log" 2>&1; then
            printf '실패 %s (사후 검사: %s)\n' "$t" "$(cat "$out.post.log")"
            FAIL=1
            return
        fi
        printf '통과 %s (확인 %s개)%s\n' "$t" "$(grep -c '^  ok' "$out.log")" "$( [ -f "$out.post.log" ] && printf ' %s' "$(cat "$out.post.log")")"
    else
        printf '실패 %s\n' "$t"
        grep "^FAIL\|EXPECTATIONS" "$out.log" | head -10
        FAIL=1
    fi
}
for t in tests/sim/*.txt; do run_sim "$t"; done

step "수업 전부 풀기(언어마다 자동 생성한 스크립트)"
rm -rf build/sim_gen
.venv/bin/python tools/gen_lesson_tests.py build/sim_gen
.venv/bin/python tools/check_footers.py static || FAIL=1                  # 안내 줄의 버튼 이름 ⊆ 그 화면에서 쓰는 버튼
.venv/bin/python tools/check_footers.py gen build/sim_gen          # 화면마다 쓰는 버튼·안 쓰는 버튼 안내(m9_buttons.txt)
.venv/bin/python tools/gen_gtut_tests.py build/sim_gen             # 그루브박스 따라 하기를 끝까지 따라 하며 소리·화면을 잰다(D56)
for t in build/sim_gen/*.txt; do run_sim "$t"; done

step "체감 시험(단계마다 학습자가 보고 듣는 것을 재서 확인한다: docs/experience-checks.md)"
for l in ko en ja; do
    out=build/exp/$l
    mkdir -p "$out"
    .venv/bin/python tools/experience.py gen "$out" "$l" > /dev/null
    if $HOST "$out/exp_$l.txt" "$out" > "$out.log" 2>&1 && ! grep -q "^FAIL\|EXPECTATIONS FAILED" "$out.log" \
        && .venv/bin/python -W ignore tools/experience.py check "$out" > "$out.check.log" 2>&1; then
        printf '통과 체감 시험 %s: %s\n' "$l" "$(tail -1 "$out.check.log")"
    else
        printf '실패 체감 시험 %s\n' "$l"
        grep "^FAIL\|EXPECTATIONS" "$out.log" | head -5
        grep "^실패" "$out.check.log" | head -20
        FAIL=1
    fi
done
.venv/bin/python tools/experience.py doc --check || FAIL=1

if [ "${1:-}" = "--fw" ]; then
    # 시험 빌드(거울·USB 오디오·시험용 SysEx)도 링크되는지: 기기용 시험 코드가 libc 함수를 몰래 쓰면(atoi 등) 여기서만 드러난다(4회차에 실제로 있었다)
    step "시험 빌드(기기 측정용)가 만들어지고 시험 기능이 들어 있다"
    tools/build_test_fw.sh > build/fw_test.log 2>&1 || { tail -30 build/fw_test.log; echo "시험 빌드 실패"; exit 1; }
    grep -E "^  ok.*image" build/fw_test.log
    grep -q "FAIL" build/fw_test.log && FAIL=1
    .venv/bin/python tools/check_release_image.py --test || FAIL=1
    step "펌웨어 빌드(컨테이너)와 이미지 검사 — 일반 빌드"
    ./build.sh fw > build/fw.log 2>&1 || { tail -30 build/fw.log; echo "펌웨어 빌드 실패"; exit 1; }
    grep -E "^  ok|^app |^package|FAIL" build/fw.log
    grep -q "FAIL" build/fw.log && FAIL=1
    .venv/bin/python tools/check_release_image.py || FAIL=1      # 일반 빌드에 화면 거울·USB 오디오·시험용 SysEx 가 없다(D35·D59)
fi

[ "$FAIL" = 0 ] && { printf '\n검증 통과\n'; exit 0; }
printf '\n검증 실패\n'
exit 1
