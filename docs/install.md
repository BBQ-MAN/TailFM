# 기기에 설치하기 (M-VAVE FM-1)

> **무엇을 직접 해 봤고 무엇은 못 해 봤는지** (4회차 기준)
> - 해 봤음(개발 기기 FM-1, M-Flasher 0.13): `M-Flasher download-mode` → `M-Flasher firmware … --yes --restart --backup-dir …` 로 **시험 빌드**를 올리고 칩 검증을 통과해 USB 로 다시 올라오는 것까지(`docs/device-report.md`).
> - 못 해 봤음: `restore`(백업 되돌리기)와 `bootloader` 명령, 그리고 위 명령으로 **일반 빌드**를 올리는 것(4회차에는 기기를 건드리지 않았습니다).
> - 막힌 적 있음: macOS **관리자 승인 창**이 떠 있으면(화면이 잠겨 있으면 누를 수 없음) `firmware` 가 "Connecting to usb:…" 에서 멈춥니다(세 번). 아래 "승인 창에서 멈출 때" 참고.
> - `restore` 쪽은 도구 도움말(`M-Flasher --help`)만 보고 적었습니다. **백업을 되돌리는 연습은 기기에서 따로 해 보세요.**

## 0. 무엇이 바뀌나

- FM-1의 **앱 영역**(펌웨어)을 꼬리FM으로 바꿉니다. 원래 펌웨어는 지워집니다. 그래서 **백업이 꼭 필요합니다.**
- 꼬리FM은 설정·진행(배운 기록, 소리 맞히기 최고 점수, 연주 설정, 그루브박스 패턴, 사용자 음색)을 플래시의 저장 칸에 적습니다(`app/app.h` 의 `APP_STORE_MAP`). 다른 펌웨어가 같은 자리에 둔 저장 데이터는 덮일 수 있습니다(전체 백업이 있으면 되살릴 수 있습니다).
- **블루투스는 MIDI 만 켜서** 빌드했습니다(설정 → 블루투스에서 끌 수 있고, 기본은 켜짐). 와이파이와 블루투스 오디오는 끄고 빌드했습니다. 진도·설정은 기기 밖으로 나가지 않고, 블루투스로는 연주한 음 정보만 오갑니다. 켜 두는 동안 `FM1-XXXX` 이름이 근처에 보입니다. 설치한 뒤 폰·컴퓨터의 건반 앱에서 `FM1-` 로 시작하는 이름을 고르는 것이 블루투스의 첫 시험입니다. 펌웨어를 바꾼 뒤에는 폰에서 FM-1을 "잊기" 하고 다시 짝지으세요.
- **일반 빌드와 시험 빌드가 다릅니다.** 쓰는 분께 드리는 것은 일반 빌드(`./build.sh fw`)입니다. 화면 거울·USB 오디오·시험용 SysEx 는 **들어 있지 않습니다**(D35·D59, `tools/check_release_image.py` 가 이미지에서 확인). 시험 빌드(`tools/build_test_fw.sh`)에만 들어 있고 기기 측정용입니다.

## 1. 먼저 전체 백업 (필수)

M-Flasher(M-VAVE 공식 도구, 0.13 에서 확인)를 준비하세요. 창 없이 쓰는 명령줄 모드가 있습니다. 앱 안의 실행 파일은 `/Applications/M-Flasher.app/Contents/MacOS/M-Flasher` 이고, 아래에서는 `M-Flasher` 라고 줄여 씁니다. 쓰는 법은 `M-Flasher --help`:

```
m-flasher [find | download-mode | restart | info | backup [DIR] | restore BACKUP.bin [--keep-bootloader]
           | firmware PACKAGE.fwsc | bootloader … | run-ram …]
 옵션: --device PATH  --board fm1|smk37  --backup-dir DIR  --yes  --restart
```

1. FM-1을 USB로 연결하고, 다른 음악 프로그램은 FM-1의 MIDI 포트를 닫아 둡니다(녹음 중인 `ffmpeg` 같은 것도 끝냅니다).
2. 백업을 받습니다.

   ```sh
   M-Flasher download-mode            # 기기를 업데이트 모드로
   M-Flasher backup ~/fm1-backups     # 플래시 전체를 파일로
   ```

   `firmware` 에 `--backup-dir` 를 주면 설치 직전에 백업이 자동으로 만들어집니다(개발 중 실제로 쓴 방법). 그래도 **따로 한 번 받아 두기를 권합니다.**
3. 백업 파일이 만들어졌는지, 크기가 0 이 아닌지 확인하고 한 부 더 복사해 둡니다(예: 클라우드 + 외장 디스크).
4. **백업이 없으면 설치하지 마세요.**

## 2. 설치 파일 만들기

직접 빌드하지 않으려면 [시험판 0.1.0](https://github.com/BBQ-MAN/TailFM/releases/tag/v0.1.0)의 `tailfm-0.1.0.fwsc` 를 받아 3단계로 가세요. 아래는 소스에서 만드는 방법입니다.

```sh
./verify.sh --fw       # 모든 시험 + 펌웨어 빌드 + 이미지 검사(크기·RAM·소프트 실수형·레지스터 접근)
./build.sh fw          # app/build/tailfm.fwsc: 일반 빌드
tools/build_test_fw.sh # 같은 소스의 시험 빌드(거울·USB 오디오·시험용 SysEx 포함, 기기 측정용)
```

두 빌드가 같은 파일 이름(`tailfm.fwsc`)으로 나오므로 **바로 이름을 바꿔 두세요**(예: `tailfm-r4-plain.fwsc`, `tailfm-r4-mirror.fwsc`).

## 3. 설치

```sh
M-Flasher download-mode
M-Flasher firmware tailfm-0.1.0.fwsc --yes --restart --backup-dir ~/fm1-backups
```

- 설치 도중에 USB를 뽑거나 전원을 끄지 마세요. 끝나면 칩 검증을 거쳐 기기가 다시 켜지고 USB 장치 이름 `TailFM FM-1` 로 다시 나타납니다. 처음 켜면 언어 고르는 화면이 나옵니다.
- fm1-base 의 `base/tools/fm1_install.py` 도 있지만 이 저장소에서는 쓰지 않았습니다(실제로 쓴 것은 M-Flasher).

### 승인 창에서 멈출 때

`firmware` 는 시작할 때 macOS 의 관리자 승인(`AuthorizationCopyRights`)을 요청합니다. **화면 잠금이 걸려 있거나 승인 창이 떠 있으면 "Connecting to usb:…" 에서 아무 진전 없이 멈춥니다.** 이때는:

1. 도구를 끝냅니다(Ctrl-C). 기기에는 아무것도 쓰이지 않았고, 업데이트 모드에 있던 기기는 몇 분 뒤 스스로 앱으로 돌아옵니다(직전 펌웨어 그대로).
2. 화면 잠금을 풀고, 승인 창이 보이면 승인한 뒤 같은 명령을 다시 실행합니다.

## 4. 원래 펌웨어로 돌아가기

1. **백업 복원(권장):** `M-Flasher restore ~/fm1-backups/<백업 파일>.bin --restart`. (`--keep-bootloader` 는 기기의 부트로더를 그대로 두는 옵션입니다.) **이 명령은 개발 중에 실행해 보지 못했습니다.**
2. 백업이 없거나 기기가 켜지지 않을 때: M-VAVE 공식 펌웨어 파일(`.fwsc`)을 `M-Flasher firmware` 로 설치합니다. 부트로더 복구가 필요하면 fm1-base 문서(`base/README.md`)를 보세요. 이 경로도 시험하지 못했습니다.
3. 꼬리FM 기록만 지우고 싶다면 기기의 **설정 → 진도 지우기** 를 쓰면 됩니다(펌웨어는 그대로).

## 5. 문제가 생기면

- 화면이 안 켜지거나 소리가 이상하면 전원을 껐다 켜 보고, 그래도 안 되면 4단계로 돌아갑니다.
- 화면이 깨지거나 글자가 잘리면: 어느 화면·언어인지 적어 주세요(시뮬레이터로 같은 장면을 재현할 수 있습니다).
- 소리가 끊기면 알려 주세요. 시험에서는 그루브박스와 건반 8개를 함께 쳐도 CPU 최대 66 %, 끊김 0 이었습니다(`docs/device-report.md` 9절).

## 릴리스 빌드

`./build.sh fw` 는 개발 빌드(식별 `FM-1_6400`)입니다. 릴리스 파일은 이렇게 만듭니다.

```sh
base/.venv/bin/python base/tools/build.py app --release 0.1.0   # app/build/tailfm-0.1.0.fwsc
.venv/bin/python tools/check_release_image.py                   # 시험용 기능이 없는지 확인
```

받을 수 있는 곳: <https://github.com/BBQ-MAN/TailFM/releases/tag/v0.1.0> (시험판). 받은 뒤 `shasum -a 256 -c SHA256SUMS` 로 파일이 온전한지 확인하세요.
