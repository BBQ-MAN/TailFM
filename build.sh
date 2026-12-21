#!/bin/sh
# 꼬리FM 빌드 묶음: 콘텐츠 변환 -> (host | web | fw)
#   ./build.sh host   호스트 시뮬레이터  app/build/host/tailfm_host
#   ./build.sh web    브라우저 에뮬레이터 app/build/emu/
#   ./build.sh fw     펌웨어 .fwsc       app/build/tailfm-usb.fwsc (--no-ble: 블루투스 없음)
set -eu
cd "$(dirname "$0")"
[ -x .venv/bin/python ] || uv sync --frozen
tools/fetch_fonts.sh >/dev/null
.venv/bin/python tools/gen_content.py
case "${1:-host}" in
    host) base/.venv/bin/python base/tools/build.py app --host ;;
    web)  base/.venv/bin/python base/tools/build.py app --web ;;
    fw)   base/.venv/bin/python base/tools/build.py app --no-ble ;;
    *) echo "사용법: ./build.sh host|web|fw" >&2; exit 2 ;;
esac
