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

## 브라우저 에뮬레이터 쪽 (`./build.sh web`)

에뮬레이터 페이지(fm1-base 가 만든 것)는 화면 읽기 음성을 위해 eSpeak NG(GPL-3.0-or-later)를 **별도 프로그램으로** 불러올 수 있다고 `base/LICENSING.md` 에 적혀 있다. 꼬리FM 의 에뮬레이터 빌드 산출물에 그것이 들어가는지는 확인하지 못했다. 에뮬레이터를 따로 배포할 때는 `app/build/emu/` 안의 파일과 그 라이선스를 한 번 더 확인할 것.

## 라이선스 전문

- `LICENSE` — MPL-2.0 (fm1-base 의 것과 같은 전문)
- `LICENSES/Apache-2.0.txt` — MSFA, JieLi
- `assets/fonts/OFL-NotoSans.txt` — Noto Sans KR/JP
