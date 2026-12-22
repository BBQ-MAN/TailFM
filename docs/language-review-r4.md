# 영어·일본어 문장 검토 (4회차 M5)

**이 검토는 AI 모델 둘(언어마다 하나)이 한국어 원문과 맞춰 읽고 고친 것입니다. 원어민 검수가 아닙니다.** 자연스러운지는 원어민이 한 번 더 봐 주세요. 한국어 원문은 한 곳(`00-tour` 의 SEL 위치)만 고쳤고, 나머지 의심 지점은 아래 "한국어 쪽에서 볼 것"에 적었습니다.

시험: 모든 문장의 줄 폭·줄 수(`text_test` 589개)·글자 모양 존재·안내 줄이 쓰는 버튼만 말하는지(`check_footers`)가 통과합니다. 글 뜻이 한국어와 같은지는 시험으로 잴 수 없어 사람이 읽어야 합니다.

## 영어 (27개 문장)

- 어색한 직역·뜻 어긋남: 둘러보기 소개("FM-1 teaches…" → "You learn with this device's buttons…"), `try_c4`(옥타브 설명), `overtone`·`shape`("pom" → "plunk")·`tempo`·`swing`("every other step"), 15단원의 스네어 설명("clap" → "snap": "Clap"은 다른 드럼 줄 이름이라 헷갈렸다).
- 용어 통일: 뒤로 = *back*, 나가기 = *exit*(그만두기만 *quit*), 패턴 = *pattern*(beat 아님), 세기 = *velocity*, 기준음 = *root note*, 한 손가락 화음 = *1-finger chord*, 닫힌 햇 = *Closed hat*(열린 햇과 짝), *E.Piano* 표기 통일.
- 뜻 맞춤: `n_gt_cells` "Placed" → "Matched"(맞춘 칸), `n_mine` "Mine / target" → "Yours / target", `n_cat_bell` "Bells/Mallets"(종·말렛).
- 제목 이름 통일: 그루브박스 따라 하기의 메뉴·화면 제목을 **"비트 따라 만들기" / "Make a beat" / "ビートを作りましょう"** 로 맞췄다(한국어는 메뉴와 화면 제목이 달랐다).

## 일본어 (620개 중 271개)

- 말투: 설명은 です・ます, 안내는 〜しましょう/〜します 로 통일(〜しよう·〜してね·〜だ 가 섞여 있었다). 느낌표·물음표는 전각.
- 용어: **ホールド**(保持 하나가 `h_play` 에 남아 있던 것을 고침), トランスポーズ, ベロシティ(感度·曲線), メジャーペンタ/マイナーペンタ, クローズハット/オープンハット, ドラムキット, エレピ(電子ピアノ는 디지털 피아노로 읽혀서), グルーヴボックス(오타 グルーブ 정리), ノブ(つまみ 정리), 버튼 이름은 KNOB1·ALGORITHM 으로 기기 인쇄와 같게.
- 라이브러리 설명 3곳의 한국어에 없는 덧붙임을 뺐고(`lead_ocarina`·`bell_crystal`), 빠진 것을 더했다(`lead_flute`·`bass_slap`).
- 줄바꿈 금지 목록(`nobreak.txt`): 쓰지 않는 낱말 5개를 빼고 2개를 더했다.
- 쓸 수 있는 글자(글꼴에 있는 글자)만 썼다. 자유(自由) 같은 글자가 없어 `じゆうに弾く` 는 `フリー演奏` 로 바꿨다.

## 폭 때문에 한국어와 뜻이 덜 같은 곳(남은 일)

영어·일본어는 한국어보다 길어서 못 담은 것이 있다. 모두 시험은 통과한다.

- 안내 줄: 영어 `h_free_env`(SAVE 없음)·`h_page`(PLAY 듣기 없음)·`h_btdev`(HOME 뒤로 없음)·`h_browse`(FX 닫기 없음); 일본어 `h_groove`(ミュート/ソロ 대신 消音/単独)·`h_browse`·`h_btdev`·`h_unit_done_groove`(グルーヴボックス 말 없음).
- 실습 안내에서 줄여 뺀 결과 힌트: 일본어 `try_depth`·`try_down`·`try_attack`·`try_mod`·`try_algo32`·`try_algo5`; 영어 `00-tour.unused`·`05-modulation.sideband`.
- 영어 `m_bt_pc_on`·`m_bt_scanning`·`i_bt_code` 는 시뮬레이터 시험(`m8_bluetooth.txt`)이 글 그대로 찾기 때문에 "linked/Looking…" 로 두었다. 시험을 고치면 "connected/Searching…" 으로 맞출 수 있다.
- 영어 라이브러리 이름 4개(`piano_honky`·`organ_perc`·`bass_pluck`·`pluck_steel`)가 112 px 를 넘을 수 있다는 지적이 있었으나 화면 폭 시험은 통과한다(실제 표시 폭이 더 넓은 곳에 쓰임).

## 한국어 쪽에서 볼 것(고치지 않음)

- `h_back`·`h_chal_res` 는 "HOME 나가기", `h_page`·`h_page_np` 는 "HOME 뒤로": 같은 동작의 이름이 둘이다.
- "전자 피아노"·"일렉트릭 피아노" 가 분류·음색·라이브러리 이름에 섞여 있다. "닫힌 햇"(라벨)과 "닫힌 하이햇"(본문).
- `n_trans`("높이 이동")와 `n_pf_trans`("음 높이") 가 같은 개념의 두 이름. `m_locked` 는 "해 보세요 · SEL 두 번: 넘기기" 로 시작하는 말이 지시가 아니다.
- `pluck_funk` 는 이름이 "건반"인데 설명은 "줄 소리". `p_bt_info`·`p_bt_info2` 의 줄바꿈 표시가 영어에는 없다.
- 고친 것: `00-tour.try_sel` 의 "SEL(오른쪽 윗줄)" 은 기기 앞면(윗줄 FX **SEL** ENV LFO EDIT GLO)에서 왼쪽 둘째인데 "오른쪽"만 읽으면 헷갈려 "윗줄 왼쪽 둘째" 로 고쳤다(세 언어).
