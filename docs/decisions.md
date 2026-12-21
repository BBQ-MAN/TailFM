# 결정 기록

결정할 때마다 추천안을 잠정으로 채택하고 여기에 남긴다. 형식: **선택지 → 추천(채택) → 이유 → 되돌리는 법**.
검토 보고서(`docs/review/`)의 "결정 대기" 항목은 이 기록에서 모은다.

## D1. 이름 — 잠정
- 선택지: 꼬리FM(TailFM) / 다른 이름.
- **채택: 꼬리FM / TailFM / しっぽFM(일본어).** 사용자가 가칭으로 준 이름을 그대로 쓴다.
- 이유: 정해진 이름이 없고, 이름은 문자열 몇 곳(`content/*/ui.toml`의 `t_app`, `app/app.h`의 `APP_NAME`, `app/fm1.toml`)에만 있다.
- 되돌리는 법: 위 세 곳을 바꾸고 `./verify.sh`.

## D2. 기반 — fm1-base를 서브모듈로 고정
- 선택지: (a) fm1-base를 서브모듈로 고정 (b) 복사해서 가져오기 (c) 다른 기반.
- **채택: (a) `base/` = https://github.com/charlesvestal/fm1-base, 커밋 `290bd39`(2026-12-20).** felucca-bsp는 그 안의 서브모듈(`033f827`).
- 이유: MPL-2.0이라 앱은 어떤 라이선스든 가능하고(DESIGN.md·LICENSING.md 확인), 화면·패널·LED·오디오·저장·호스트 시뮬레이터·브라우저 에뮬레이터·`.fwsc` 패키징이 이미 있다. GPL 기반(Felucca, Dinghy, foma, FM1 Open)과 M-VAVE의 바이너리 엔진은 쓰지 않는다.
- 되돌리는 법: `git -C base checkout <다른 커밋>`; 플랫폼 인터페이스(`include/plat.h`)가 바뀌면 `app/`을 맞춘다.

## D3. 저장소 모양
- 선택지: 앱을 `base/` 안에 두기 / 별도 `app/` 폴더.
- **채택: `app/`(앱·엔진·글자·수업 코드) + `content/`(원본 문구) + `tools/` + `tests/`.** `base/tools/build.py app ...`로 빌드한다(`./build.sh host|web|fw`).
- 이유: 기반을 건드리지 않아 MPL 의무("기반 파일을 고치면 그 파일을 공개")에 걸리지 않는다. 생성물(`app/gen/`, `app/build/`, `app/web/`)은 저장소에 넣지 않는다.

## D4. 글꼴 — 쓰인 글자만 뽑은 비트맵
- 선택지: (a) Noto Sans KR/JP에서 쓰인 글자만 14px 2비트 비트맵으로 (b) 도트(픽셀) 글꼴 (c) 벡터 글꼴을 기기에서 래스터화.
- **채택: (a).** 굵기 500(중간), 14px, 투명도 4단계. 영어는 한국어 글꼴의 영문자를 쓴다(`lang.toml`의 `font = "kr"`).
- 이유: 원 출처(google/fonts, SIL OFL 1.1; 커밋 `ba5b6e5` 고정, SHA-256 확인)가 분명하고, 14px에서도 한글·가나·한자가 읽힌다(스크린샷 확인). 글자 수 ~100~700개 → 수십 KB.
- 주의: Noto Sans KR/JP의 저작권 표기에 예약 글꼴 이름 `Source`가 있다. 부분집합에 그 이름을 쓰지 않는다.
- 되돌리는 법: `tools/gen_content.py`의 `FONTS`·`FONT_PX`·`FONT_WGHT`를 바꾼다. 도트 글꼴로 바꿀 때는 `raster_font`만 교체한다.

## D5. 화면 읽기 프로그램(스크린 리더) 연결
- 사실: 플랫폼의 읽기 채널은 7비트 글자만 보낼 수 있다(한글·가나는 깨짐; 시험에서 확인).
- **채택:** 읽을 때는 ASCII 문장만 보낸다. 한국어·일본어 화면은 같은 키의 영어 문장으로 대신 읽고, 언어 이름은 `lang.toml`의 `name_ascii`("Korean" 등)를 쓴다.
- 되돌리는 법: `app/app.c`의 `speak_id`. 기반 쪽에서 UTF-8을 지원하면 그대로 보내도록 바꾼다.

## D6. 화면 캔버스
- **채택: 240×240 전체를 한 번에 그린다**(`APP_CANVAS_PX`, 풀 RAM 약 115 KB, 풀 336 KB 중). 글자가 띠 경계에 걸리지 않아 코드가 단순하다. 필요하면 띠로 나눈다.

## D7. 블루투스·와이파이
- **채택: 끈다.** 사용자 데이터를 기기 밖으로 보내지 않는 방침과 플래시·RAM 절약. JieLi 전체 SDK도 필요 없다(설치 부담 감소).

## D8. 패키지 이름표
- **채택: `id_prefix = "FM-1_64"`** (개발 빌드 `FM-1_6400`). 다른 펌웨어와 겹치지 않는 값이면 된다. 되돌리는 법: `app/fm1.toml`.

## D9. 시험 방식
- **채택:** 호스트 시뮬레이터 스크립트(`tests/sim/*.txt`)에 우리 명령을 추가: `screen_has 글`, `screen_not 글`, `screen_dump`(지금 화면에 그린 글을 확인), `expect lang|screen|cursor ...`. 단위 테스트는 `tests/unit/*.c`(경고를 오류로 컴파일).
