#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""브라우저 에뮬레이터(app/build/emu)를 GitHub Pages 에 올릴 폴더 app/build/site 로 모은다(D61).

    ./build.sh pages        # --web 빌드 뒤에 이 도구를 부른다

- 내장 음성(eSpeak NG, GPL-3.0-or-later)은 넣지 않는다. 컴퓨터의 화면 읽기 프로그램은 그대로 쓸 수 있다.
- 페이지에 세 언어 안내를 넣고, 마우스로 짧게 눌러도 놓치지 않게 한다(키보드처럼 50 ms 는 눌러 둔다).
- fm1-base 의 페이지가 바뀌어 고칠 자리를 못 찾으면 조용히 넘어가지 않고 멈춘다.
"""
import pathlib
import shutil
import subprocess

ROOT = pathlib.Path(__file__).resolve().parent.parent
BUILD = ROOT / "app" / "build"
EMU, SITE = BUILD / "emu", BUILD / "site"
READER = ROOT / "base" / ".toolchain" / "fm1-reader"
REPO = "https://github.com/BBQ-MAN/TailFM"

HELP = """
<section class="help" id="tailfm-help">
<div lang="ko"><h2>처음이라면</h2><ul>
<li><b>전원 켜기</b>를 누르면 소리가 납니다. 이어폰이나 스피커 음량을 먼저 낮춰 두세요.</li>
<li>SELECT 노브로 고르고 <b>SEL</b>로 들어갑니다. <b>HOME</b>은 뒤로 가기입니다.</li>
<li>노브는 위아래로 끌거나, 올려 두고 휠을 굴립니다.</li>
<li>건반은 마우스로 누르거나 <kbd>Q</kbd>~<kbd>I</kbd>, <kbd>A</kbd>~<kbd>K</kbd>(흰건반), 숫자 키(검은건반)로 칩니다. 화음은 Shift 를 누른 채 클릭합니다.</li>
<li>진도와 저장한 소리는 이 브라우저에만 남습니다.</li></ul></div>
<div lang="en"><h2>New here?</h2><ul>
<li>Press <b>Switch on</b> to start the sound. Turn your volume down first.</li>
<li>Choose with the SELECT knob, enter with <b>SEL</b>, go back with <b>HOME</b>.</li>
<li>Drag a knob up or down, or point at it and scroll.</li>
<li>Play the keys with the mouse, or <kbd>Q</kbd>–<kbd>I</kbd> and <kbd>A</kbd>–<kbd>K</kbd> (white) and the number keys (black). Shift-click holds a key for chords.</li>
<li>Your progress and sounds are saved in this browser only.</li></ul></div>
<div lang="ja"><h2>はじめての方へ</h2><ul>
<li><b>電源を入れる</b>を押すと音が出ます。先に音量を下げておいてください。</li>
<li>SELECT ノブで選び、<b>SEL</b> で決定、<b>HOME</b> で戻ります。</li>
<li>ノブは上下にドラッグするか、重ねてホイールを回します。</li>
<li>鍵盤はマウスか、<kbd>Q</kbd>~<kbd>I</kbd>・<kbd>A</kbd>~<kbd>K</kbd>(白鍵)と数字キー(黒鍵)で弾けます。和音は Shift を押しながらクリックします。</li>
<li>進み具合と保存した音は、このブラウザーにだけ残ります。</li></ul></div>
</section>
<p class="speak" style="font-size:.92rem">
<span lang="ko">FM-1 펌웨어와 같은 코드를 브라우저에서 돌립니다. 블루투스·배터리·실제 스피커 소리는 여기서 확인할 수 없습니다.</span><br>
<a href="%(repo)s">GitHub</a> · <a href="%(repo)s/tree/%(rev)s">source %(short)s</a> (MPL-2.0) · <a href="../licenses/">licenses</a></p>
</main>
"""


def patch(text, pairs):
    for old, new in pairs:
        if text.count(old) != 1:
            raise SystemExit(f"make_pages: 고칠 자리가 {text.count(old)}곳이다(1곳이어야 한다): {old[:70]!r}")
        text = text.replace(old, new)
    return text


def git(*args, cwd=ROOT):
    return subprocess.run(["git", *args], cwd=cwd, capture_output=True, text=True, check=True).stdout.strip()


def main():
    rev = git("rev-parse", "HEAD")
    shutil.rmtree(SITE, ignore_errors=True)
    (SITE / "emu" / "reader").mkdir(parents=True)
    for f in ("app.wasm", "app.js", "app_worklet.js", "worklet.js"):
        if (EMU / f).exists():
            shutil.copy(EMU / f, SITE / "emu" / f)
    if (EMU / "parts").is_dir():
        shutil.copytree(EMU / "parts", SITE / "emu" / "parts")
    words_js = READER / "web" / "words.js"                 # MIT. 음성(espeak/, tts*.js)은 가져오지 않는다
    if not words_js.exists():
        raise SystemExit("make_pages: fm1-reader 가 없다. base/tools/setup_toolchain.sh --only fm1-reader")
    shutil.copy(words_js, SITE / "emu" / "reader" / "words.js")
    shutil.copytree(BUILD / "fonts", SITE / "fonts")
    shutil.copytree(ROOT / "app" / "web" / "words", SITE / "words")

    page = patch((EMU / "index.html").read_text(encoding="utf-8"), [
        ("<title>TAILFM in the browser</title>", "<title>꼬리FM (TailFM) — 브라우저 체험판</title>"),
        ("<h1>TAILFM</h1>", "<h1>꼬리FM <small>TailFM</small></h1>"),
        ('id="go">Switch on</button>', 'id="go">전원 켜기 · Switch on · 電源を入れる</button>'),
        ('    <label><input type="radio" name="speak" value="voice"> Built-in voice</label>\n', ""),
        ('["sr", "voice", "off"].includes(prefs.speak)', '["sr", "off"].includes(prefs.speak)'),
        # 짧은 클릭: 펌웨어는 버튼을 16 ms 마다 읽는다. 키보드에 있던 최소 50 ms 를 마우스·터치에도 쓴다
        ('btnHeldBy.set("p" + e.pointerId, b.bit);\n    syncButtons();', 'holdDown("p" + e.pointerId, "btn", b.bit);'),
        ('keyHeldBy.set("p" + e.pointerId, i);\n    syncKeys();', 'holdDown("p" + e.pointerId, "key", i);'),
        ("  if (btnHeldBy.delete(id)) syncButtons();\n  if (keyHeldBy.delete(id)) syncKeys();\n}\nconst device", "  letGo(id);\n}\nconst device"),
        ("</main>\n", HELP % {"repo": REPO, "rev": rev, "short": rev[:7]}),
    ])
    (SITE / "emu" / "index.html").write_text(page, encoding="utf-8")

    (SITE / "index.html").write_text(
        '<!doctype html>\n<html lang="ko"><meta charset="utf-8"><title>꼬리FM (TailFM)</title>\n'
        '<meta http-equiv="refresh" content="0; url=emu/">\n<a href="emu/">꼬리FM 브라우저 체험판 · Open the emulator</a></html>\n',
        encoding="utf-8")

    # 함께 내보내는 것의 라이선스 전문
    lic = SITE / "licenses"
    lic.mkdir()
    texts = [
        ("TailFM, fm1-base, felucca-bsp (MPL-2.0)", ROOT / "LICENSE", "MPL-2.0.txt"),
        ("MSFA algorithm table (Apache-2.0)", ROOT / "LICENSES" / "Apache-2.0.txt", "Apache-2.0.txt"),
        ("Noto Sans KR/JP (OFL-1.1)", ROOT / "assets" / "fonts" / "OFL-NotoSans.txt", "OFL-NotoSans.txt"),
        ("Barlow (OFL-1.1)", ROOT / "base" / "web" / "fonts" / "OFL.txt", "OFL-Barlow.txt"),
        ("fm1-reader words.js (MIT)", READER / "LICENSE", "fm1-reader.txt"),
        ("Emscripten runtime (MIT / NCSA)", BUILD / "emscripten-LICENSE.txt", "Emscripten.txt"),
        ("musl libc (MIT)", BUILD / "musl-COPYRIGHT.txt", "musl.txt"),
    ]
    items = []
    for name, src, out in texts:
        shutil.copy(src, lic / out)                        # 없으면 여기서 멈춘다
        items.append(f'<li><a href="{out}">{name}</a></li>')
    (lic / "index.html").write_text(
        '<!doctype html>\n<html lang="en"><meta charset="utf-8"><title>TailFM licenses</title><h1>Licenses</h1>\n<ul>'
        + "\n".join(items) + f'</ul>\n<p>Source: <a href="{REPO}/tree/{rev}">{REPO} @ {rev[:7]}</a>, '
        f'<a href="{REPO}/blob/{rev}/THIRD_PARTY.md">THIRD_PARTY.md</a></p></html>\n', encoding="utf-8")

    bad = [str(p.relative_to(SITE)) for p in SITE.rglob("*") if "espeak" in p.name.lower() or p.name.startswith("tts")]
    if bad:
        raise SystemExit(f"make_pages: 음성 파일이 들어갔다: {bad}")
    size = sum(p.stat().st_size for p in SITE.rglob("*") if p.is_file())
    print(f"site     {SITE}  ({size // 1024} KB)")


if __name__ == "__main__":
    main()
