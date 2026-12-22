#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# 시험 빌드(기기 측정용): 화면 거울·USB 오디오·시험용 SysEx 를 넣어 app/build/tailfm.fwsc 를 만든다. 배포하지 않는다(D35·D59).
# 일반 빌드는 ./build.sh fw. 두 빌드가 같은 파일 이름으로 나오니 바로 이름을 바꿔 둘 것.
cd "$(dirname "$0")/.." || exit 1
FM1B_MIRROR=1 FM1B_UAC=1 FM1B_UAC_OUT=1 exec ./build.sh fw
