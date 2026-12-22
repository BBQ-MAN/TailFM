#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# 글꼴 원본(Noto Sans KR/JP, SIL OFL 1.1)을 assets/fonts/ 에 받는다. 용량이 커서 저장소에는 넣지 않는다.
# 출처: https://github.com/google/fonts (고정 커밋). 받은 파일은 SHA-256 으로 확인하고, 다르면 멈춘다.
set -eu
cd "$(dirname "$0")/.."
COMMIT=ba5b6e57f9ba58c967fbe54dafb5eaa12fcc77c9
BASE="https://raw.githubusercontent.com/google/fonts/$COMMIT/ofl"
DEST=assets/fonts
mkdir -p "$DEST"
get() { # 이름 경로 sha256
    if [ -f "$DEST/$1" ] && [ "$(shasum -a 256 "$DEST/$1" | cut -d' ' -f1)" = "$3" ]; then return; fi
    echo "받는 중: $1"
    curl -fsSL -o "$DEST/$1.part" "$BASE/$2"
    [ "$(shasum -a 256 "$DEST/$1.part" | cut -d' ' -f1)" = "$3" ] || { rm -f "$DEST/$1.part"; echo "SHA-256 불일치: $1" >&2; exit 1; }
    mv "$DEST/$1.part" "$DEST/$1"
}
get NotoSansKR-VF.ttf "notosanskr/NotoSansKR%5Bwght%5D.ttf" 194018e6b2b293a7964f037b25c0249ce1418bc9ab3c971060a03aa57861e252
get NotoSansJP-VF.ttf "notosansjp/NotoSansJP%5Bwght%5D.ttf" c2f3b4d463500a2ddcd3849cded1fceeb9fd6d1c32e6cbecd568453ba50fc68f
echo "글꼴 준비 완료: $DEST"
