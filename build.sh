#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# 꼬리FM 빌드 묶음: 콘텐츠 변환 -> (host | web | fw)
#   ./build.sh host   호스트 시뮬레이터  app/build/host/tailfm_host
#   ./build.sh web    브라우저 에뮬레이터 app/build/emu/ (도커 필요, Emscripten 은 컨테이너 안)
#   ./build.sh pages  위의 것을 웹에 올릴 폴더로 모으기 app/build/site/ (D61)
#   ./build.sh fw     펌웨어 .fwsc       app/build/tailfm.fwsc (블루투스 MIDI 포함, D7)
set -eu
cd "$(dirname "$0")"
[ -f base/tools/build.py ] && [ -d base/bsp/. ] && [ -n "$(ls base/bsp)" ] || git submodule update --init --recursive
[ -x .venv/bin/python ] || uv sync --frozen
[ -x base/.venv/bin/python ] || (cd base && uv sync --frozen)      # fm1-base 빌드 도구의 파이썬(처음 받은 저장소에는 없다)
tools/fetch_fonts.sh >/dev/null
.venv/bin/python tools/gen_content.py
case "${1:-host}" in
    host) base/.venv/bin/python base/tools/build.py app --host ;;
    web|pages)  # Emscripten 이 없는 컴퓨터를 위해 컨테이너에서 빌드한다(처음에는 이미지를 만든다)
          docker image inspect tailfm-web >/dev/null 2>&1 || docker build -q -t tailfm-web -f tools/web.Dockerfile tools
          docker run --rm --user "$(id -u):$(id -g)" -e HOME=/tmp -e TAILFM_CONTENT -v "$PWD":/work -w /work \
              ${TAILFM_CONTENT:+-v "$TAILFM_CONTENT":"$TAILFM_CONTENT"} tailfm-web python3 base/tools/build.py app --web
          [ "$1" = pages ] || exit 0
          docker run --rm tailfm-web cat /emsdk/upstream/emscripten/LICENSE > app/build/emscripten-LICENSE.txt
          docker run --rm tailfm-web cat /emsdk/upstream/emscripten/system/lib/libc/musl/COPYRIGHT > app/build/musl-COPYRIGHT.txt
          .venv/bin/python tools/make_pages.py ;;
    fw)   base/.venv/bin/python base/tools/build.py app ;;
    *) echo "사용법: ./build.sh host|web|pages|fw" >&2; exit 2 ;;
esac
