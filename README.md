# 꼬리FM (TailFM)

> **개발 중인 판입니다.** FM-1 실물에서 수업 전체(한국어)와 그루브박스를 자동 시험했습니다(`docs/device-report.md` 9절). 블루투스 연결, 배터리 % 의 정확도, 패턴 저장은 아직 실물에서 확인하지 못했습니다. 설치 파일은 **시험판 [0.1.0](https://github.com/BBQ-MAN/TailFM/releases/tag/v0.1.0)** 으로 올려 두었습니다. 이 파일을 실물 FM-1 한 대에 설치해 켜지는 것과 그루브박스 재생을 확인했고, 자세한 시험은 같은 소스의 시험용 빌드로 했습니다. 설치 전에 **반드시 전체 백업을 받으세요**(`docs/install.md`). M-VAVE 와 관계없는 개인 프로젝트입니다.

**▶ [브라우저에서 바로 써 보기](https://bbq-man.github.io/TailFM/)** — 기기가 없어도 됩니다. FM-1에 들어가는 것과 같은 코드를 브라우저에서 돌립니다(한국어·English·日本語).

음악을 전혀 모르는 사람이 **FM 신시사이저를 처음부터 배우는 학습 펌웨어**입니다. M-VAVE **FM-1**(화면 240×240, 건반 27개, 노브 7개)에서 돌고, 한국어·English·日本語 세 언어로 같은 내용을 가르칩니다.

- **배우기**: 16단원(0단원 기기 둘러보기 포함) · 157단계. 소리의 높이·크기·길이 → 건반과 음 이름 → 음색과 배음 → 오퍼레이터 → 변조 → 엔벨로프 → 피드백 → 알고리즘 → 소리 만들기 실습 5개(종·전자 피아노·베이스·금관·오르간) → **리듬과 박자(그루브박스 첫걸음) · 내 첫 비트 만들기**(15단원은 건반 자리 익히기까지만 하고, 비트는 **그루브박스 화면 위에서 직접 쌓습니다** — 아래). 설명 쪽, 직접 해 보기(건반·노브로 목표 맞추기), 두 소리 듣고 고르는 퀴즈로 되어 있고(**못 푼 해 보기는 SEL 두 번으로 넘길 수 있고**, 넘긴 단계는 단원 목록에 주황 표시로 남아 다시 해 볼 수 있습니다), 화면에 파형·스펙트럼·엔벨로프·건반·알고리즘 도표가 노브에 맞춰 바뀝니다. 파형·스펙트럼은 **실제로 나는 소리에서 떠서** 그리고(짧은 소리의 가장 큰 순간을 잡고, 스펙트럼에는 잔상 기둥을 남김), 엔벨로프 점과 오퍼레이터 크기 막대가 소리와 함께 움직입니다. 눌러야 할 건반은 LED로 알려 줍니다. **0단원은 기기 둘러보기**(어느 버튼이 무엇인지)이고, 아래 안내 줄에는 **그 화면에서 쓰는 버튼만** 나오며, 쓰지 않는 버튼을 누르면 짧은 안내가 뜹니다.
- **자유 연주**: **음색 89개**(수업용 12개 + 직접 만든 라이브러리 77개, 피아노·전자 피아노·종·오르간·베이스·금관·현·리드·플럭·효과음·드럼용 등 분류별)를 FX 로 분류 → 음색 순서로 고르고, 알고리즘·오퍼레이터 값과 **오퍼레이터별 엔벨로프**를 바꿔 가며 연주합니다. 바꾼 소리는 SAVE 로 **사용자 칸 16개**에 이름을 붙여 저장합니다. SEL 로 4개 쪽(값 / 속도 / 레벨 / 소리 그림)을 돌립니다. GLO 로 연주 설정을 엽니다: **옮기기(±12), 건반 세기 곡선, 음계 고정(틀린 음 없이), 한 손가락 화음**, ARP 로 **아르페지오**(위·아래·오르내림·무작위, 속도, 1~4옥타브), PLAY/STOP 으로 **홀드**.
- **비트 따라 만들기**(메뉴 4번째, 또는 15단원을 마치고 SEL): 실제 그루브박스 화면에서 킥 → 스네어 → 하이햇 → 베이스를 차례로 쌓고 빈 패턴 칸에 저장합니다. 화면 안내가 시키는 일을 **시퀀서의 실제 칸 상태로 판정**하고, 눌러야 할 건반은 LED 로 알려 주며, 버튼은 인쇄된 이름과 위치로 안내합니다. 연습은 임시 패턴에서 하므로 **저장해 둔 패턴은 덮어쓰지 않습니다**(빈 칸이 없으면 저장하지 않음). SEL 두 번으로 단계 넘기기, HOME 으로 그만두기(D56).
- **그루브박스**(메뉴 3번째): 드럼·베이스·코드·리드 4트랙 시퀀서. 건반 왼쪽 16개가 박자 칸 버튼이고 불이 재생 위치를 따라갑니다. 8·16·32칸, 템포·스윙, 칸마다 켜기·음·세기·길이, **연주하며 녹음**과 칸 입력, 패턴 16개(체인으로 이어 붙이기), 트랙 뮤트·솔로, **SAVE 로 플래시에 저장(전원을 꺼도 남음)**, **MIDI 클록 보내기·받기**. 직접 작곡한 **예제 14개**(팝·록·하우스·테크노·힙합·트랩·로파이·디스코·펑크·레게·보사노바·드럼앤베이스·블루스·발라드)를 EDIT 로 불러옵니다.
- **소리 맞히기**: 정답 소리를 듣고 노브로 맞춥니다. 파라미터 거리로 점수를 매기고 최고 점수를 기록합니다. 정답 그림을 보여 주면 답이 드러나므로 **이 화면에는 그래프를 넣지 않았습니다**(`docs/decisions.md` D29).
- **연주 설정은 껐다 켜도 남습니다**: 옮기기·세기 곡선·음계·기준음·한 손가락 화음·아르페지오 방식(홀드와 ARP 켜짐은 제외, 놀라지 않도록). 값이 바뀐 뒤 3초 가만히 있을 때 한 번만 쓰고, 연주 설정 화면에서 EDIT 로 처음 값으로 돌립니다(D55). **진도는 단계마다 고정 번호로 저장**해서 수업을 고쳐도 푼 단계가 밀리지 않습니다(D54).
- 사용자 데이터(언어, 진도, 점수)는 기기 안에만 저장됩니다. **블루투스는 MIDI 만 켜 두었습니다**(설정 → 블루투스, 기본 켜짐). 폰·컴퓨터의 건반 앱으로 꼬리FM을 연주할 수 있고, 블루투스 MIDI 건반을 FM-1에 직접 연결할 수도 있습니다. 와이파이와 블루투스 오디오(이어폰·스피커)는 끄고 빌드했습니다.

소리는 6오퍼레이터·32알고리즘 FM 엔진(직접 구현)이 냅니다. 비율·디튠·레벨·피드백, 4속도·4레벨 엔벨로프, 건반 세기 반응, 8음 동시 발음(화음은 동시 발음 수에 맞춰 자동으로 줄여 왜곡 없이 섞음, D37). 그루브박스의 드럼은 가벼운 2연산 FM+잡음 엔진(D41)이 내고, 베이스·코드·리드는 트랙마다 따로 둔 FM 엔진(발음 수 2·4·4)이 냅니다.

## 화면

| 언어 선택 | 메뉴 | 단원 목록 | 파형 |
| --- | --- | --- | --- |
| ![](docs/screenshots/ko_1_lang.png) | ![](docs/screenshots/ko_2_menu.png) | ![](docs/screenshots/ko_3_units.png) | ![](docs/screenshots/ko_4_wave.png) |

| 스펙트럼 | 엔벨로프 | 알고리즘 | 자유 연주 | 소리 맞히기 |
| --- | --- | --- | --- | --- |
| ![](docs/screenshots/ko_5_spectrum.png) | ![](docs/screenshots/ko_6_envelope.png) | ![](docs/screenshots/ko_7_algo.png) | ![](docs/screenshots/ko_8_free.png) | ![](docs/screenshots/ko_9_challenge.png) |

English·日本語 화면도 `docs/screenshots/`에 있습니다(`en_*`, `ja_*`).

### 넘기기와 엔벨로프 편집 (세 언어)
해 보기에서 SEL을 한 번 누르면 안내가 뜨고, 한 번 더 누르면 다음으로 넘어갑니다. 넘기면 단원 목록에 주황 표시가 남습니다. 자유 연주에서는 SEL로 값 → 엔벨로프 속도 → 엔벨로프 레벨 → 소리 그림 화면을 돌립니다.

| | 해 보기(아래 안내) | SEL 한 번: 안내 | 넘긴 뒤 | 단원 목록(표시) | 엔벨로프 속도 | 엔벨로프 레벨 |
| --- | --- | --- | --- | --- | --- | --- |
| 한국어 | ![](docs/screenshots/ko_10_skip_try.png) | ![](docs/screenshots/ko_11_skip_ask.png) | ![](docs/screenshots/ko_12_skipped.png) | ![](docs/screenshots/ko_13_units_skip.png) | ![](docs/screenshots/ko_14_env_rate.png) | ![](docs/screenshots/ko_15_env_level.png) |
| English | ![](docs/screenshots/en_10_skip_try.png) | ![](docs/screenshots/en_11_skip_ask.png) | ![](docs/screenshots/en_12_skipped.png) | ![](docs/screenshots/en_13_units_skip.png) | ![](docs/screenshots/en_14_env_rate.png) | ![](docs/screenshots/en_15_env_level.png) |
| 日本語 | ![](docs/screenshots/ja_10_skip_try.png) | ![](docs/screenshots/ja_11_skip_ask.png) | ![](docs/screenshots/ja_12_skipped.png) | ![](docs/screenshots/ja_13_units_skip.png) | ![](docs/screenshots/ja_14_env_rate.png) | ![](docs/screenshots/ja_15_env_level.png) |

### 블루투스 MIDI (세 언어)
설정 → 블루투스. 처음 열면 안내 한 화면이 먼저 나옵니다. 블루투스로 들어온 음은 USB·TRS 와 똑같이 소리가 나고 수업의 건반 누르기에도 쓰입니다. FM-1 의 건반으로 친 음은 USB 와 블루투스 둘 다로 나갑니다. **실제 무선 연결은 기기에서만 확인할 수 있습니다**(시뮬레이터는 스택의 대역입니다).

| | 처음 안내 | 설정(폰·컴퓨터 연결됨) | 건반 찾기 |
| --- | --- | --- | --- |
| 한국어 | ![](docs/screenshots/ko_16_bt_info.png) | ![](docs/screenshots/ko_17_bt.png) | ![](docs/screenshots/ko_18_bt_find.png) |
| English | ![](docs/screenshots/en_16_bt_info.png) | ![](docs/screenshots/en_17_bt.png) | ![](docs/screenshots/en_18_bt_find.png) |
| 日本語 | ![](docs/screenshots/ja_16_bt_info.png) | ![](docs/screenshots/ja_17_bt.png) | ![](docs/screenshots/ja_18_bt_find.png) |

### 자유 연주 확장과 그루브박스 (세 언어)
FX = 음색 고르기(분류 → 음색, 이름과 한 줄 설명), GLO = 연주 설정(1/2: 옮기기·세기·음계·기준음, 2/2: 화음·아르페지오), 그루브박스 메인(트랙 4줄 × 16칸, 아래는 고른 칸의 음·세기·길이), 재생 중(점등 위치가 따라감), 예제 목록(EDIT), 설정(GLO).

| | 음색 고르기 | 연주 설정 1/2 | 연주 설정 2/2 | 그루브박스 | 재생 중 | 예제 목록 | 그루브 설정 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| 한국어 | ![](docs/screenshots/ko_24_browse.png) | ![](docs/screenshots/ko_25_play_a.png) | ![](docs/screenshots/ko_26_play_b.png) | ![](docs/screenshots/ko_27_groove.png) | ![](docs/screenshots/ko_28_groove_play.png) | ![](docs/screenshots/ko_29_groove_ex.png) | ![](docs/screenshots/ko_30_groove_set.png) |
| English | ![](docs/screenshots/en_24_browse.png) | ![](docs/screenshots/en_25_play_a.png) | ![](docs/screenshots/en_26_play_b.png) | ![](docs/screenshots/en_27_groove.png) | ![](docs/screenshots/en_28_groove_play.png) | ![](docs/screenshots/en_29_groove_ex.png) | ![](docs/screenshots/en_30_groove_set.png) |
| 日本語 | ![](docs/screenshots/ja_24_browse.png) | ![](docs/screenshots/ja_25_play_a.png) | ![](docs/screenshots/ja_26_play_b.png) | ![](docs/screenshots/ja_27_groove.png) | ![](docs/screenshots/ja_28_groove_play.png) | ![](docs/screenshots/ja_29_groove_ex.png) | ![](docs/screenshots/ja_30_groove_set.png) |

### 비트 따라 만들기 (세 언어)
메뉴 4번째. 소개 → 킥을 놓을 칸(주황 상자)과 눌러야 할 건반(LED) 안내 → … → 저장. 아래는 소개와 첫 단계.

| | 소개 | 킥 단계 |
| --- | --- | --- |
| 한국어 | ![](docs/screenshots/ko_34_gtut_intro.png) | ![](docs/screenshots/ko_35_gtut_kick.png) |
| English | ![](docs/screenshots/en_34_gtut_intro.png) | ![](docs/screenshots/en_35_gtut_kick.png) |
| 日本語 | ![](docs/screenshots/ja_34_gtut_intro.png) | ![](docs/screenshots/ja_35_gtut_kick.png) |

### 상단 줄: 배터리 %와 볼륨 팝업 (세 언어)
모든 화면의 오른쪽 위에 **배터리 %**(5 % 단위)가 나옵니다. 충전 중이면 초록 번개, USB 전원이면 플러그, 15 % 이하는 빨강, 5 % 이하는 아래에 저장 권유가 5초 뜹니다. **MASTER 를 돌리면** 위쪽에 "볼륨 74%"와 막대가 1.2초 뜨고 사라집니다(손잡이 위치 %, 끝에서 0·100). **배터리 %는 추정치입니다**: 전압을 리튬이온 1셀 표로 환산할 뿐이라 부하·온도·충전 중에는 어긋나고, 이 기기의 분압비는 가정입니다(`docs/decisions.md` D51). 기기에서 실제 값은 아직 확인하지 못했습니다(`docs/device-report.md` 8절).

| | 볼륨 팝업(자유 연주) | 배터리 5 % 이하 | 충전 중 |
| --- | --- | --- | --- |
| 한국어 | ![](docs/screenshots/ko_31_volume.png) | ![](docs/screenshots/ko_32_lowbat.png) | ![](docs/screenshots/ko_33_charging.png) |
| English | ![](docs/screenshots/en_31_volume.png) | ![](docs/screenshots/en_32_lowbat.png) | ![](docs/screenshots/en_33_charging.png) |
| 日本語 | ![](docs/screenshots/ja_31_volume.png) | ![](docs/screenshots/ja_32_lowbat.png) | ![](docs/screenshots/ja_33_charging.png) |

수업 화면의 "몇 번째 단계"는 글자 대신 머리 줄 밑의 가는 주황 막대로 보여 줍니다(오른쪽 위가 배터리 자리이기 때문, D51).

## 써 보기

### 받기
필요한 것: git, C 컴파일러, [uv](https://docs.astral.sh/uv/)(파이썬은 uv 가 받습니다). 브라우저 에뮬레이터와 펌웨어 빌드에는 도커도 필요합니다. 개발과 검증은 macOS(Apple Silicon)에서만 했습니다.
```sh
git clone --recursive https://github.com/BBQ-MAN/TailFM.git
cd TailFM
```

### 기기 없이: 시뮬레이터와 브라우저
```sh
./build.sh host                         # 호스트 시뮬레이터 app/build/host/tailfm_host (스크립트로 조작)
tools/demo.sh                           # 언어마다 처음 두 단원을 끝까지 진행, 화면(PNG)·소리(WAV)를 out/ 에 저장
base/tools/setup_toolchain.sh --only fm1-reader   # 처음 한 번: 화면 읽기 낱말 도구
./build.sh pages                        # 브라우저 에뮬레이터 app/build/site/ (도커 필요)
node tests/web/emu_smoke.mjs            # 에뮬레이터의 화면·소리 자동 확인(Node 필요)
python3 -m http.server 8765 -d app/build/site   # → http://localhost:8765/
```
main 에 올라간 코드는 GitHub Actions(`.github/workflows/emulator.yml`)가 같은 방법으로 빌드하고, 자동 확인을 통과하면 위 주소에 올립니다. 키보드로는 Tab으로 옮겨 Space/Enter를 누르고 있으면 됩니다.

### 기기에서
`docs/install.md` 를 보세요. **설치 전에 M-Flasher로 전체 백업을 받아 두세요.** 4회차 판은 **FM-1 실물에서 한국어 체감 시험을 끝까지 돌렸고**(영어·일본어는 2회차 판까지), 그루브박스의 CPU·끊김·박자도 쟀습니다(`docs/device-report.md` 9절; `./verify.sh --device` 로 다시 돌립니다. 화면 거울·USB 오디오·시험용 SysEx 가 들어간 시험 빌드 `tools/build_test_fw.sh` 가 필요합니다). **기기의 MASTER 손잡이가 왼쪽 끝에 가까우면 소리가 거의 나지 않습니다.**

### 조작
| 화면 | SELECT | SEL | PLAY | HOME | 노브 |
| --- | --- | --- | --- | --- | --- |
| 단원 목록 | 위아래 | 열기 | | 메뉴 | |
| 설명 쪽 | 앞·뒤 쪽 | 다음 | 다시 듣기 | 목록 | |
| 해 보기 | 앞·뒤(목표를 이뤄야 앞으로) | 다음(못 풀었으면 **두 번 눌러 넘기기**) | 다시 듣기 | 목록 | K1~K4, ALGO가 화면의 값을 바꿈 |
| 퀴즈 | A·B 고르기 | 확인 | A→B 듣기 | 목록 | |
| 자유 연주 | 오퍼레이터 고르기 | 화면 돌리기: 값 → 엔벨로프 속도 → 엔벨로프 레벨 → 소리 그림 | **홀드**(PLAY/STOP) | 메뉴 | PRESET 음색, ALGO, K1~K4(값 / R1~R4 / L1~L4). **FX** 음색 고르기 · **GLO** 연주 설정 · **ARP** 아르페지오 · **SAVE** 사용자 칸 저장 |
| 그루브박스 | 트랙(드럼·베이스·코드·리드) | 지운 줄 확인(두 번 = 그 트랙 지우기) | 시작·정지 | 메뉴 | KNOB1~3 음·세기·길이(드럼은 소리 종류·악센트), KNOB4 템포, PRESETS 음색·드럼 세트, ALGORITHM 패턴. 건반 1~16 = 칸, 17~27 = 연주. REC 녹음 · ENV 뮤트 · LFO 솔로 · SEQ 이어 붙이기 · GLO 설정 · EDIT 예제 · SAVE 저장 |
| 설정 → 블루투스 | 줄 고르기 | 켜기·끄기 / 건반 찾기 열기 | | 설정 | |
| 건반 찾기 | 찾은 장치 고르기 | 연결 / (연결돼 있으면) 끊기 | | 블루투스 | |

## 검증

```sh
./verify.sh            # 호스트 빌드(경고는 오류) + 단위 시험 + 시뮬레이터 시험 + 수업 전부 풀기(언어마다)
./verify.sh --fw       # + 컨테이너 펌웨어 빌드와 이미지 검사
./verify.sh --device   # 기기에 시험 빌드(tools/build_test_fw.sh)를 올린 뒤: 단계마다 기기 상태를 읽으며 화면 거울·녹음·CPU 를 재서 docs/device-run-latest.md 에 기록(DEVICE_LANG=en|ja 로 다른 언어; 사람이 기기를 만져도 한 단계만 잃는다)
tools/check_content.sh # 콘텐츠만 빠르게(변환·글자 폭·줄 수·모든 수업 풀이)
```

검증 결과(최종 실행은 `docs/progress.md` 참고):

| 항목 | 결과 |
| --- | --- |
| 단위 시험 (총 3,534개) | 문장 3개 언어(글리프 100 %·폭 넘침 0·줄 머리 금칙 0·낱말 중간 줄바꿈 0·안내 줄 오른쪽 끝) 등 364개, 알고리즘 도표 상자 겹침·숫자 3개, 엔진 443개(파라미터 보간·`fm_hush` 포함), 수업 상태기계(모든 단계 자동 풀이·넘기기·모든 음색의 소리·크기) 2,263개, 도전 점수 216개, **그래프용 스코프 245개(파형 창·스펙트럼 기둥·짧은 소리 잡기)** — 실패 0 |
| **체감 시험** (언어마다 452개, 실패 0) | **단계마다 학습자가 보고 듣는 것을 잰다**(`tools/experience.py`, 표는 `docs/experience-checks.md`): 퀴즈는 묻는 성질(높이 ≥ 2반음·크기 ≥ 6 dB·길이 ≥ 2배·밝기 ≥ 30 %)만 다르고 나머지 크기 차이는 ±4 dB 이내인지, 해 보기는 하기 전과 후의 소리·그림이 달라지는지, 설명 쪽은 시범이 들리고 그림이 앞 쪽과 같지 않은지, 자유 연주·도전의 노브가 소리나 그림을 바꾸는지. 이 시험으로 앞 단계 여운, 멈춘 엔벨로프 점, 안 들리는 종소리·'땅' 소리 같은 결함 12건을 찾아 고쳤다(`docs/progress.md`) |
| 버튼 안내 시험 | 화면 12종 × 3개 언어의 안내 줄이 그 화면에서 쓰는 버튼만 말하는지(정적), 시뮬레이터에서 217개 확인(`m9_buttons`) |
| 시뮬레이터 (확인 약 2,500개) | 부팅·언어 저장, **블루투스 MIDI(설정·처음 안내·켜기/끄기 저장·연결 상태·USB 와 같은 입력 길·건반 찾기, m8 59개)**, 440 Hz 연주(측정 440.00 Hz), 자유 연주·도전, **엔벨로프 편집(소리가 실제로 바뀌는지 WAV 로 확인)**, **모든 수업 13단원을 언어마다 처음부터 끝까지**(자동 생성 스크립트) + 다시 켠 뒤 진도 유지 + **넘기기·다시 켠 뒤에도 넘김 표시·다시 풀기** |
| 펌웨어 빌드 | 이미지 검사 통과(double 없음, 레지스터 접근 규칙) |

### 측정한 숫자
| 항목 | 값 |
| --- | --- |
| 펌웨어 이미지 | 268,252 B (앱 영역 581,564 B 중 약 46 %; 체감 시험 전 255,508 B, 블루투스 MIDI 를 켜기 전 190,620 B, 그 전 1회차 185,336 B) |
| RAM | `.data+.bss` 약 61 KB / 98,304 B(블루투스 켠 직후 56,236 B, 블루투스 전 43,804 B, 1회차 43,596 B), 화면 풀 115,204 B / 344,064 B |
| 글꼴(쓰는 글자만) | 한글·영어용 19.9 KB + 일본어용 15.9 KB |
| 문장 | 268개 × 3개 언어 = 45.6 KB |
| 엔진 정확도(호스트 시험) | 사인 주파수 오차 ≤ 0.045 %, 순도 −62 dB, 변조 옆띠 세기 이론값과 ±0.1 dB, 엔벨로프 시간 오차 ≤ 6 % |
| 노브 보간(호스트 시험) | 레벨을 99↔40 으로 바꿀 때 64표본 구간 사이 크기 변화 최대 4.9 dB(보간 전 39.7~44.4 dB), 비율 1→2 에서 이어지는 두 주기의 주파수 비 최대 1.13(보간 전 1.73) |
| 엔진 부하(호스트) | 8음 동시 128표본 블록당 약 9.5~10 µs (실시간의 약 0.33 %) — 보간을 넣어도 거의 같다 |
| 기기 CPU·그래프 그리는 시간(실기기) | CPU 는 조용할 때 2 %, 건반 1개 5 %, **8음 22 %(최대 24 %)**, 띠(84행) 한 번 그리는 데 평균 1.6~3.9 ms(최대 6.1 ms), 화면 거울을 켜도 CPU 는 같다(blit 6 µs → 1.2 ms), 음색 12개 8음 최대 36 %. 새로 고침은 21.6 장/초였고 `LIVE_MS 30` 으로 고쳐 31.6 장/초(끊김 0)(`docs/device-report.md`, D34) |
| 동시 발음 | 8음(넘으면 가장 오래된 음을 부드럽게 빼앗음). 그루브박스는 트랙별 한도(베이스 2·코드 4·리드 4·드럼 6레인)이고 손으로 치는 음이 우선(D44) |
| 3회차 이미지·RAM(`./verify.sh --fw`) | 이미지 **339,740 B**(앱 영역의 약 58 %), RAM `.data+.bss` **78,156 B / 98,304 B**, 화면 풀 115,204 B. 시험 빌드(거울·USB 오디오)는 350,284 B |
| **4회차 이미지·RAM·시험(시뮬레이터)** | **일반 빌드** 이미지 **346,108 B**(앱 영역의 약 60 %), RAM `.data+.bss` **67,868 B / 98,304 B**(USB 오디오를 끄면서 약 10 KB 줄었다, D59), 화면 풀 115,204 B. 시험 빌드(거울·USB 오디오·시험용 SysEx) 361,420 B / 84,572 B. 단위 5,640개(text 587 · lesson 2,443 · settings 1,377 · engine 443 …), 스크립트 확인 약 3,640개(그루브 따라 하기 168개 × 3개 언어, 연주 설정 저장 46, 진도 저장 18, 예제 소리 크기 21 포함), 체감 시험 475개 × 3개 언어, 모두 실패 0 |
| 3b회차 시험(시뮬레이터) | 단위 4,302개(text 548 · power 59 포함), 스크립트 17개 확인 3,090개(상단 줄 `m13_status_{ko,en,ja}` 포함), 체감 시험 478개 × 3개 언어, 모두 실패 0. 이미지 341,900 B, RAM 78,220 B / 98,304 B |
| 3회차 시험(시뮬레이터) | 단위 4,107개(text 412 · engine 443 · lesson 2,544 · challenge 216 · chord 98 · scope 274 · drum 27 · groove 60 · perf 30 · 기타), 스크립트 확인 약 2,900개, 체감 시험 478개 × 3개 언어, 모두 실패 0 |
| 그루브박스 정확도(시뮬레이터 WAV) | 120 BPM 칸 시작 오차 최대 0.88 ms(기준 ±2 ms), 스윙 66.0 %(설정 66), 외부 클록 평균 간격 125.84 ms(기대 126), 클록 보내기 100개/4분음표 24개 일치 |

## 한계 (정직하게)
- **실기기 체감 시험은 한국어·English·日本語 모두 끝까지 돌렸습니다**(`docs/device-report.md`): 142단계와 단원 열기·끝, 자유 연주·소리 맞히기를 기기에서 읽은 상태로 확인했고(통과 172/172), 소리·화면 측정은 언어마다 594/594 통과입니다(처음 실패한 2개는 원인을 가려 고치고 세 언어를 다시 돌렸습니다). 다만 **노브를 손으로 돌리는 것**은 원격으로 흉내 낼 수 없어 손 조작은 사용자 확인 항목입니다(`tools/device_hand.py`). 스피커로 들리는 소리의 느낌과 화면 가독성도 사람이 봐야 합니다.
- 기기 앞면 인쇄 이름(KNOB1~4, ALGORITHM, PRESETS, PLAY/STOP 등)은 사용자가 준 앞면 사진에 맞췄습니다(D40).
- **블루투스의 무선 연결은 시험하지 못했습니다.** 시뮬레이터는 스택의 대역이라 짝짓기, 맥·아이폰·안드로이드 연결, 실제 블루투스 건반, 번호 입력 화면, 지연은 기기에서 확인해야 합니다. 건반을 잇는 동안은 폰·컴퓨터가 붙지 못합니다(한 번에 한 링크).
- **그루브박스는 실물에서 쟀습니다**: 예제 14곡과 건반 8개를 함께 쳐도 끊김 0, CPU 최대 66 %, 박자 벗어남 최대 0.51 ms(`docs/device-report.md` 9절). 기기에서의 MIDI 클록과 음색 77개를 스피커로 들은 느낌은 아직 확인하지 못했습니다.
- **사람이 확인할 것이 남아 있습니다.** 소리의 느낌, 화면 가독성, 노브·건반 감촉, LED 는 자동 시험으로 알 수 없습니다.
- 엔진은 DX7 방식을 따르되 **같은 소리를 내는 DX7 복제가 아닙니다.** 엔벨로프 속도·레벨의 단위는 직접 정했고(`docs/decisions.md` D11), 키 스케일링·LFO·피치 엔벨로프는 없습니다. DX7 음색 한 개(128바이트)를 읽어 오는 함수는 있지만(고정 주파수 모드 제외) USB로 받는 연결은 아직 없습니다.
- 수업 문장은 사람이 읽고 다듬어야 합니다(일본어·영어는 특히). 별도 검토에서 사실 오류는 못 찾았지만 귀로 확인하지 않은 퀴즈가 있습니다(검토 보고서에 목록).
- 일본어 줄바꿈은 빌드 때 BudouX(통계 모델)가 문절 경계를 정합니다. 낱말이 쪼개지면 `content/ja/nobreak.txt` 에 적습니다(`docs/decisions.md` D22). 새 일본어 문장을 쓴 뒤에는 화면 사진으로 한 번 확인하세요.
- 알고리즘(ALGO) 노브를 돌리는 순간의 소리 바뀜은 보간하지 않습니다(D23). 엔벨로프 레벨 화면의 L4 이름표는 선과 조금 겹칠 수 있습니다.
- 화면 읽기(스크린 리더)는 ASCII 만 지원하는 채널이라 한국어·일본어 화면에서도 영어로 읽습니다(D5).
- 웹 설치 페이지는 없습니다. 릴리스 파일을 받아 M-Flasher 로 설치합니다(`docs/install.md`).

## 구성
```
app/        앱(app.c 화면·입력, lesson_ui.c 수업 화면, free_ui.c 자유 연주·도전, bt_ui.c 블루투스, ui_draw.c, audio.c)
  engine/   FM 엔진·드럼 엔진(C99, 플랫폼 무관)   groove/  그루브박스 시퀀서(순수 C, 표본 단위 박자)   play/  연주 보조(옮기기·음계·세기 곡선·화음)
               lesson/  수업 상태기계·도전 점수·scope(그래프용 파형·스펙트럼)   text/  UTF-8·줄바꿈
content/    presets.toml(수업용 음색), library/(음색 77개), groove/examples.toml(예제 패턴 14개), lessons/(수업 구조), {ko,en,ja}/(문구·수업 문장)   형식: docs/content-format.md
tools/      콘텐츠 변환기, 수업 시험 생성기, 체감 시험(experience.py), 버튼 안내 시험(check_footers.py), 실기기 시험(device_run.py), 데모·화면 캡처, 글꼴 받기
tests/      unit/(C 단위 시험) sim/(시뮬레이터 스크립트, .post = 소리 파일 사후 검사)
docs/       decisions.md(결정 기록) progress.md install.md content-format.md review/
base/       fm1-base(서브모듈, MPL-2.0)
```

## 라이선스
우리 파일은 MPL-2.0(`LICENSE`). 외부 자료와 표기는 `THIRD_PARTY.md`, `NOTICE`.
