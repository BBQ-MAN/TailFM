# 서드파티 목록

꼬리FM(TailFM)의 우리 파일은 MPL-2.0 입니다(각 파일 머리의 `SPDX-License-Identifier`, 전문은 `LICENSE`). 아래는 쓰는 외부 자료와 그 라이선스입니다. 출처 쪽에서 확인한 대로만 적었습니다.

| 자료 | 어디에 쓰나 | 라이선스 | 출처·고정한 버전 |
| --- | --- | --- | --- |
| fm1-base | 플랫폼 층 전체(화면·건반·노브·USB·오디오 출력·빌드/설치 도구). `base/` 서브모듈 | MPL-2.0 (파일마다 SPDX 머리). 어느 부분이 누구 것인지는 `base/LICENSING.md`, 기여자는 `base/CREDITS.md` | <https://github.com/charlesvestal/fm1-base> `290bd39` |
| felucca-bsp | 칩 드라이버(fm1-base 의 `bsp/` 서브모듈) | MPL-2.0 | <https://github.com/hugelton/felucca-bsp> `033f827` |
| music-synthesizer-for-android (MSFA) | `app/engine/fm_engine.c` 의 **알고리즘 32개 표**(`FmCore::algorithms` 와 같은 데이터). 나머지 엔진 코드는 직접 썼다 | Apache-2.0, Copyright 2012 Google Inc. (전문 `LICENSES/Apache-2.0.txt`) | <https://github.com/google/music-synthesizer-for-android> `f67d41d` |
| Noto Sans KR · Noto Sans JP | 화면 글꼴. 쓰는 글자만 뽑아 비트맵으로 `app/gen/`에 만든다(원본 ttf 는 저장소에 없고 `tools/fetch_fonts.sh` 가 받는다) | SIL Open Font License 1.1, "Copyright 2014-2021 Adobe (http://www.adobe.com/), with Reserved Font Name 'Source'" (전문 `assets/fonts/OFL-NotoSans.txt`) | google/fonts 저장소 커밋 `ba5b6e57f9ba58c967fbe54dafb5eaa12fcc77c9`, SHA-256 은 `tools/fetch_fonts.sh` 에 고정 |
| BudouX 0.11.0 (Python) | **빌드할 때만** 쓴다. 일본어 문장의 줄바꿈 가능 위치(문절 경계)를 정해 `app/gen/` 문자열 표에 표시로 넣는다. 펌웨어와 에뮬레이터에는 들어가지 않는다 | Apache-2.0 (Google LLC) | PyPI `budoux==0.11.0`, `pyproject.toml`·`uv.lock` 에 고정 |
| JieLi AC79 SDK 의 일부 파일(`uboot.boot`, `cfg_tool.bin`, `eq_cfg_hw.bin`) | 펌웨어 패키지(.fwsc)에 들어간다. 저장소에는 없고 빌드 때 툴체인 내려받기에서 읽는다 | Apache-2.0 (Zhuhai Jieli Technology Co., Ltd.) | `base/LICENSING.md` "Not part of fm1-base" 표 |
| 자체 블루투스 스택(`base/bt/`)과 felucca-bsp 의 무선 드라이버 | 블루투스 MIDI(짝짓기·중앙 장치 포함)에 쓰인다. 펌웨어에 링크된다 | MPL-2.0 (Henri David, [Optimist](https://github.com/w0ts/optimist) 에서; GPL-3.0-only 또는 MPL-2.0 중 MPL-2.0 으로 사용) | `base/CREDITS.md`, `base/LICENSING.md` |
| Barlow Semi Condensed | fm1-base 의 기본 글꼴 묶음(빌드 로그의 `font set barlow`). 꼬리FM 화면은 Noto 글꼴을 쓰지만 fm1-base 빌드가 함께 만든다 | SIL OFL 1.1 (The Barlow Project Authors) | `base/assets/fonts/Barlow-OFL.txt` |

## 쓰지 않은 것 (의도적으로)

- Felucca, Dinghy, foma, M-VAVE FM1 Open 같은 GPL 기반 코드.
- M-VAVE 의 바이너리 엔진 `libfm1_engine.a`.
- JieLi 의 블루투스·와이파이 바이너리 라이브러리와 Ableton Link(GPL-3.0). 꼬리FM 은 블루투스 MIDI 를 fm1-base 의 **자체 스택**(아래)으로만 켜고, 와이파이·블루투스 오디오·Link 는 끈다.

- fm1-base `bt/br/` 의 micro-ecc(BSD-2-Clause, 블루투스 오디오 쪽 P-192 키). 우리 빌드는 블루투스 오디오를 끄므로 링크되지 않는다 — 4회차에 이미지의 함수 이름표에서 `uECC` 가 없음을 확인했다. 블루투스 오디오를 켜게 되면 `LICENSES/BSD-2-Clause-micro-ecc.txt` 를 함께 두어야 한다(`base/LICENSING.md`).

## 브라우저 에뮬레이터 쪽 (`./build.sh web`)

4회차에 `app/build/emu/` 를 열어 확인했다(D60). **들어 있다**: `reader/espeak/espeak.wasm`(약 1.0 MB)·`espeak.js` — eSpeak NG(**GPL-3.0-or-later**)를 WebAssembly 로 만든 것으로, 화면 읽기 음성용이다. 같은 폴더에 `LICENSE`(GPL 전문)와 `README.md`(출처: espeak-ng 커밋 `ba90c8e9f440ad544f674a790bb5f53878b6ffc5`, 래퍼 `tts_wrap.c`, 빌드 스크립트 `tools/build_espeak_web.sh`)가 함께 복사된다. 페이지는 이것을 **별도 프로그램(웹 워커)으로 불러 쓰고** 우리 코드와 한 덩어리로 링크하지 않는다. 기기 펌웨어(.fwsc)에는 들어가지 않는다.

**공개 체험판(<https://bbq-man.github.io/TailFM/>)에는 eSpeak NG 를 넣지 않는다**(D61). `tools/make_pages.py` 가 음성 파일을 빼고, 들어 있으면 멈춘다. 대신 fm1-reader 의 `words.js`(MIT)와 Emscripten 런타임(MIT/NCSA)·musl(MIT)이 들어가며, 전문은 체험판의 `licenses/` 에 함께 올린다.

음성까지 넣어 **따로 올릴 때** 지킬 것: (1) `reader/espeak/` 를 `LICENSE`·`README.md` 와 함께 그대로 올린다, (2) 대응하는 소스(위 커밋과 래퍼·빌드 스크립트)를 받을 수 있는 곳을 안내한다 — 이 저장소에는 그 소스가 없고 fm1-reader 쪽에 있다, (3) 음성이 필요 없으면 `reader/espeak/` 를 빼고 올려도 페이지는 글자 읽기로 동작한다(빌드가 그렇게 안내한다). 이 판단은 변호사 검토를 받은 것이 아니다.

또한 페이지는 화면 읽기 낱말 파일을 `../words/`(에뮬레이터 폴더 옆)에서 가져오므로 `app/web/words/` 도 `emu/` 옆에 올려야 한다(없으면 `app/words.tsv` 의 `# url:` 주소, 지금은 자리표시 `example.invalid`, 로 한 번 더 요청하고 콘솔에 오류가 찍힌다).

## 라이선스 전문

- `LICENSE` — MPL-2.0 (fm1-base 의 것과 같은 전문)
- `LICENSES/Apache-2.0.txt` — MSFA, JieLi
- `assets/fonts/OFL-NotoSans.txt` — Noto Sans KR/JP
