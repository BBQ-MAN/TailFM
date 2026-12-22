#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""꼬리FM 콘텐츠 변환기: content/<언어>/*.toml 과 글꼴 원본 -> app/gen/*.h (C 테이블).

  tools/gen_content.py [--check]

- 언어 = content/ 아래의 lang.toml 이 있는 폴더. 폴더만 추가하면 언어가 늘어난다.
- 문자열은 ui.toml 의 `키 = "문장"`. 키의 첫 글자가 종류(칸 크기)를 정한다(CLASSES).
- 모든 언어의 키 집합이 같아야 한다(다르면 실패).
- 쓰인 글자만 모아 글꼴 부분집합(2비트 비트맵)을 만든다. 글꼴에 없는 글자가 있으면 실패.
- --check: 파일을 쓰지 않고 검사만 한다.
"""
import json
import os
import re
import sys
import tomllib
from pathlib import Path

import gen_groove
import gen_lessons

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parent.parent
CONTENT = Path(os.environ.get("TAILFM_CONTENT", ROOT / "content"))   # 시험용으로 다른 폴더를 가리킬 수 있다
GEN = Path(os.environ.get("TAILFM_GEN", ROOT / "app" / "gen"))
FONT_PX = 14          # 본문 글꼴 크기(픽셀)
FONT_WGHT = 500       # 작은 글씨가 어두운 화면에서 또렷하도록 중간 굵기
FONTS = {"kr": ROOT / "assets/fonts/NotoSansKR-VF.ttf", "jp": ROOT / "assets/fonts/NotoSansJP-VF.ttf"}
ALPHA_STEPS = (32, 96, 176)   # 0..255 투명도를 4단계(0,1,2,3)로 나누는 경계

# 문자열 종류: 첫 글자 -> (최대 폭 px, 최대 줄 수). 화면 폭 240, 좌우 여백 8.
CLASSES = {
    "t": (176, 1),   # 제목
    "m": (200, 1),   # 메뉴 항목
    "h": (224, 1),   # 아래쪽 조작 안내(x 8 에서 시작해 오른쪽에도 8 의 여백을 남긴다)
    "n": (112, 1),   # 짧은 이름표(노브 이름, 단위 등)
    "p": (224, 3),   # 설명 쪽(한 화면 3줄)
    "i": (224, 2),   # 해 보기 지시문
    "q": (224, 3),   # 퀴즈 질문
    "o": (104, 1),   # 퀴즈 보기
    "d": (224, 2),   # 음색 한 줄 설명(라이브러리)
}


class Fail(Exception):
    pass


gen_lessons.Fail = Fail      # 수업 변환기의 오류도 같은 방식으로 알린다


def load_langs():
    langs = []
    for d in sorted(CONTENT.iterdir()):
        f = d / "lang.toml"
        if d.is_dir() and f.exists():
            m = tomllib.loads(f.read_text(encoding="utf-8"))
            m["code"] = d.name
            langs.append(m)
    langs.sort(key=lambda m: (m.get("order", 99), m["code"]))
    if not langs:
        raise Fail("content/ 에 언어 폴더(lang.toml)가 없다")
    for m in langs:
        if not m.get("name_ascii", "").isascii() or not m.get("name_ascii"):
            raise Fail(f"{m['code']}/lang.toml: name_ascii 는 ASCII 글자여야 한다")
    return langs


def load_strings(langs):
    """-> (키 목록, {언어코드: {키: 문장}}); 키 집합이 언어마다 다르면 실패"""
    per = {}
    for m in langs:
        per[m["code"]] = tomllib.loads((CONTENT / m["code"] / "ui.toml").read_text(encoding="utf-8"))
    ref = langs[0]["code"]
    errs = []
    for m in langs[1:]:
        a, b = set(per[ref]), set(per[m["code"]])
        errs += [f"{m['code']}: 키 없음 {k}" for k in sorted(a - b)]
        errs += [f"{m['code']}: 남는 키 {k}" for k in sorted(b - a)]
    if errs:
        raise Fail("언어 사이 키가 다르다:\n  " + "\n  ".join(errs))
    return check_keys(langs, per)


def check_keys(langs, per):
    keys = sorted(per[langs[0]["code"]])
    for k in keys:
        if k[0] not in CLASSES or k[1] != "_":
            raise Fail(f"키 {k!r}: 첫 글자는 {''.join(CLASSES)} 중 하나, 그 뒤에 '_'")
        for m in langs:
            v = per[m["code"]][k]
            if not isinstance(v, str) or not v:
                raise Fail(f"{m['code']}.{k}: 빈 문장")
    return keys, per


BRK = "\x1f"          # 줄바꿈 가능 표시(app/text/tt_text.h 의 TT_BRK)


def add_breaks(langs, per, keys):
    """lang.toml 에 breaks = "budoux-ja" 인 언어의 여러 줄 문장에 문절 경계 표시를 넣는다(빌드할 때만 쓰는 BudouX)"""
    for m in langs:
        if m.get("breaks") != "budoux-ja":
            continue
        try:
            import budoux
        except ImportError:
            raise Fail("budoux 가 없다: uv sync --frozen")
        parser = budoux.load_default_japanese_parser()
        nb = CONTENT / m["code"] / "nobreak.txt"          # 쪼개면 안 되는 낱말(없어도 된다)
        words = [w.strip() for w in nb.read_text(encoding="utf-8").splitlines() if w.strip() and not w.startswith("#")] if nb.exists() else []
        glue = [(re.compile((re.escape(BRK) + "?").join(re.escape(ch) for ch in w)), w) for w in words]
        for k in keys:
            if CLASSES[k[0]][1] < 2:
                continue
            v = per[m["code"]][k]
            if BRK in v:
                raise Fail(f"{m['code']}.{k}: 원문에 줄바꿈 표시(0x1F)가 있다")
            out = "\n".join(BRK.join(parser.parse(line)) for line in v.split("\n"))
            for rx, w in glue:
                out = rx.sub(w, out)
            per[m["code"]][k] = out


def c_str(s):
    out = []
    for ch in s:
        if ch == BRK:
            out.append("\\037")
        elif ch == "\n":
            out.append("\\n")
        elif ch in '"\\':
            out.append("\\" + ch)
        else:
            out.append(ch)
    return '"' + "".join(out) + '"'


def raster_font(fid, cps):
    """글꼴 fid 의 글자 cps 를 2비트로 뽑는다 -> (메타, 비트맵 바이트, 줄 높이, 기준선)"""
    from fontTools.ttLib import TTFont
    path = FONTS[fid]
    if not path.exists():
        raise Fail(f"글꼴이 없다: {path} (tools/fetch_fonts.sh)")
    f = ImageFont.truetype(str(path), FONT_PX)
    f.set_variation_by_axes([FONT_WGHT])
    asc, desc = f.getmetrics()
    cmap = TTFont(str(path)).getBestCmap()
    missing, metas, blob = [], [], bytearray()
    for cp in sorted(cps):
        if cp != 0x20 and cp not in cmap:
            missing.append(cp)
            continue
        ch = chr(cp)
        adv = max(1, round(f.getlength(ch)))
        im = Image.new("L", (48, 48), 0)
        ImageDraw.Draw(im).text((12, 12 + asc), ch, font=f, fill=255, anchor="ls")
        bb = im.getbbox()
        if bb is None:           # 공백
            metas.append((cp, adv, 0, 0, 0, 0, len(blob)))
            continue
        g = im.crop(bb)
        w, h = g.size
        bits = [0 if a < ALPHA_STEPS[0] else 1 if a < ALPHA_STEPS[1] else 2 if a < ALPHA_STEPS[2] else 3 for a in g.tobytes()]
        off = len(blob)
        for i in range(0, len(bits), 4):
            q = bits[i:i + 4] + [0] * (4 - len(bits[i:i + 4]))
            blob.append(q[0] | q[1] << 2 | q[2] << 4 | q[3] << 6)
        xoff, yoff = bb[0] - 12, bb[1] - 12
        if not (-128 <= xoff < 128 and 0 <= yoff < 256 and w < 256 and h < 256):
            raise Fail(f"U+{cp:04X}: 글자 상자가 범위를 벗어났다")
        metas.append((cp, adv, xoff, yoff, w, h, off))
    if missing:
        raise Fail(f"글꼴 {fid} 에 없는 글자: " + " ".join(f"{chr(c)}(U+{c:04X})" for c in missing))
    return metas, bytes(blob), asc + desc


def main():
    check = "--check" in sys.argv
    langs = load_langs()
    keys, per = load_strings(langs)
    presets = gen_lessons.load_presets()
    units, extra = gen_lessons.load_units(langs, presets)
    added = gen_lessons.apply_slots(units, write=not check)
    if added:
        print(f"gen_content: 새 단계 {added}개에 진도 번호를 붙였다 -> content/lessons/slots.txt 를 커밋할 것")
    for k, v in extra.items():
        if k in per[langs[0]["code"]]:
            raise Fail(f"수업 문장 키 {k} 가 ui.toml 과 겹친다")
        for m in langs:
            per[m["code"]][k] = v[m["code"]]
    lib = gen_lessons.load_library()
    for code, d in gen_lessons.library_text([m["code"] for m in langs], lib).items():
        for k, v in d.items():
            if k in per[code]:
                raise Fail(f"라이브러리 키 {k} 가 ui.toml 과 겹친다")
            per[code][k] = v
    gex = gen_groove.load()
    for m in langs:                      # 예제 패턴 이름은 ui.toml 의 m_gp_<id>
        for e in gex:
            if f"m_gp_{e['id']}" not in per[m['code']]:
                raise Fail(f"{m['code']}/ui.toml: 예제 패턴 {e['id']} 의 이름 m_gp_{e['id']} 이 없다")
    keys, per = check_keys(langs, per)
    for c in gen_lessons.CATS:
        if f"n_cat_{c}" not in keys:
            raise Fail(f"음색 분류 {c}: ui.toml 에 n_cat_{c} 이 없다")
    plain = {c: dict(d) for c, d in per.items()}     # 줄바꿈 표시를 넣기 전의 원문(시험 스크립트용 lessons.json)
    add_breaks(langs, per, keys)
    for n in presets:
        if f"n_p_{n}" not in keys:
            raise Fail(f"음색 {n}: ui.toml 에 n_p_{n} 이 없다")
    fonts_used = sorted({m["font"] for m in langs})
    cps = {fid: set(range(0x20, 0x7F)) for fid in fonts_used}   # 코드가 그리는 ASCII(음 이름·숫자·단위)는 항상 넣는다
    for m in langs:                       # 언어 이름은 자기 언어의 글꼴로 그린다(언어 고르는 화면)
        cps[m["font"]] |= {ord(c) for c in m["name"]}
    for m in langs:
        for k in keys:
            cps[m["font"]] |= {ord(c) for c in per[m["code"]][k] if c not in "\n" + BRK}
    if any(c > 0xFFFF for s in cps.values() for c in s):
        raise Fail("BMP 밖의 글자는 지원하지 않는다")
    report = {"langs": [m["code"] for m in langs], "strings": len(keys), "fonts": {}}

    # ---- 글꼴 ----
    fh = ["/* 생성 파일: tools/gen_content.py. 직접 고치지 않는다. */", "#pragma once", "#include <stdint.h>",
          f"#define TT_FONT_PX {FONT_PX}", f"#define TT_NFONT {len(fonts_used)}",
          "typedef struct { uint16_t cp, off; uint8_t adv, w, h, yoff; int8_t xoff, pad; } tt_glyph_t;", ""]
    heights = {}
    for n, fid in enumerate(fonts_used):
        metas, blob, height = raster_font(fid, cps[fid])
        heights[fid] = height
        if len(blob) > 0xFFFF:
            raise Fail("글꼴 비트맵이 64 KB 를 넘는다(오프셋 16비트)")
        fh.append(f"static const tt_glyph_t TT_G{n}[] = {{")
        fh += [f"    {{0x{cp:04X}, {off}, {adv}, {w}, {h}, {yoff}, {xoff}, 0}}," for (cp, adv, xoff, yoff, w, h, off) in metas]
        fh.append("};")
        fh.append(f"static const uint8_t TT_B{n}[] = {{")
        fh += ["    " + ",".join(str(b) for b in blob[i:i + 24]) + "," for i in range(0, len(blob), 24)] or ["    0,"]
        fh.append("};")
        report["fonts"][fid] = {"glyphs": len(metas), "bitmap_bytes": len(blob), "flash_bytes": len(metas) * 10 + len(blob)}
        fh.append("")
    fh.append("typedef struct { const tt_glyph_t *g; uint16_t n; const uint8_t *bits; uint8_t height; } tt_font_t;")
    fh.append("static const tt_font_t TT_FONTS[TT_NFONT] = {")
    for n, fid in enumerate(fonts_used):
        fh.append(f"    {{TT_G{n}, (uint16_t)(sizeof TT_G{n} / sizeof TT_G{n}[0]), TT_B{n}, {heights[fid]}}},")
    fh.append("};")
    fh.append(f"#define TT_LINE_H {max(heights.values())}")

    # ---- 문자열 ----
    sh = ["/* 생성 파일: tools/gen_content.py. 직접 고치지 않는다. */", "#pragma once", "#include <stdint.h>",
          f"#define TT_NLANG {len(langs)}", f"#define TT_NSTR {len(keys)}", "enum {"]
    sh += [f"    S_{k.upper()}," for k in keys]
    sh += ["};", ""]
    sh.append("static const char *const TT_LANG_CODE[TT_NLANG] = {" + ", ".join(c_str(m["code"]) for m in langs) + "};")
    sh.append("static const char *const TT_LANG_NAME[TT_NLANG] = {" + ", ".join(c_str(m["name"]) for m in langs) + "};")
    sh.append("static const char *const TT_LANG_ASCII[TT_NLANG] = {" + ", ".join(c_str(m["name_ascii"]) for m in langs) + "};")
    sh.append("static const uint8_t TT_LANG_FONT[TT_NLANG] = {" + ", ".join(str(fonts_used.index(m["font"])) for m in langs) + "};")
    sh.append("typedef struct { uint8_t w, lines; } tt_limit_t;")
    sh.append("static const tt_limit_t TT_LIMIT[TT_NSTR] = {")
    sh += [f"    {{{CLASSES[k[0]][0]}, {CLASSES[k[0]][1]}}}, /* {k} */" for k in keys]
    sh.append("};")
    sh.append("static const char *const TT_KEY[TT_NSTR] = {" + ", ".join(c_str(k) for k in keys) + "};")
    sh.append("static const char *const TT_STR[TT_NLANG][TT_NSTR] = {")
    for m in langs:
        sh.append("  {")
        sh += [f"    {c_str(per[m['code']][k])}," for k in keys]
        sh.append("  },")
    sh.append("};")
    report["string_bytes"] = sum(len(per[m["code"]][k].encode()) + 1 for m in langs for k in keys)

    if not check:
        GEN.mkdir(parents=True, exist_ok=True)
        ids = {k: f"S_{k.upper()}" for k in keys}
        lh = gen_lessons.c_tables(units, presets, ids).split("\n")
        (GEN / "lessons.json").write_text(json.dumps(gen_lessons.describe(units, presets, langs, plain), ensure_ascii=False, indent=1) + "\n", encoding="utf-8")
        lbh = gen_lessons.lib_tables(lib, ids).split("\n")
        gxh = gen_groove.tables(gex, ids).split("\n")
        for name, lines in (("tt_font.h", fh), ("tt_strings.h", sh), ("lessons.h", lh), ("library.h", lbh), ("groove_ex.h", gxh)):
            p = GEN / name
            new = "\n".join(lines) + "\n"
            if not p.exists() or p.read_text(encoding="utf-8") != new:
                p.write_text(new, encoding="utf-8")
        (GEN / "content_report.json").write_text(json.dumps(report, ensure_ascii=False, indent=1) + "\n", encoding="utf-8")
    print(f"gen_content: 언어 {len(langs)}, 문자열 {len(keys)}, 글꼴 "
          + ", ".join(f"{k} 글자 {v['glyphs']}개 {v['flash_bytes']} B" for k, v in report["fonts"].items()))


if __name__ == "__main__":
    try:
        main()
    except Fail as e:
        print(f"gen_content: 실패: {e}", file=sys.stderr)
        sys.exit(1)
