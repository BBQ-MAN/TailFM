# 실기기 시험 보고서

**상태: 실행하지 못함.** 새 빌드(그래프·버튼 안내·체감 시험 이후)는 기기에 설치되지 않았고, 따라서 기기에서 잰 숫자가 없다.

## 막힌 이유
`M-Flasher firmware` 가 두 번 모두 macOS 관리자 승인 호출(`AuthorizationCopyRights`)에서 멈췄다(화면이 잠겨 있어 승인 창을 누를 수 없었던 것으로 보인다). 규칙("설치가 두 번 실패하면 멈추고 기록")에 따라 더 시도하지 않았다. 멈춘 프로세스는 종료했고, 기기는 다운로드 모드에서 스스로 나와 **이전 진단 빌드**로 다시 켜졌다(원본 SKIFF 백업은 그대로다).

## 확인한 것 (이전 빌드로 도구 연결만)
- `tools/device_run.py` 로 탭·노브·건반 입력, 화면 거울 캡처 3장, ffmpeg 녹음("TailFM FM-1" 2.8 초, 시작 0.25 초, 피크 0.35, 누르는 동안 RMS 약 −12 dB)이 끝까지 돌았다.
- `--dry-run` 으로 시뮬레이터 스크립트가 모두 파싱된다(체감 스크립트 2,626개 명령, 확인 378개는 기기에서 건너뜀).

## 직접 하시려면
1. 화면 잠금을 풀고 Mac 에서 아래를 실행한다(승인 창이 뜨면 허용).
```sh
M=/Applications/M-Flasher.app/Contents/MacOS/M-Flasher
$M download-mode
$M firmware /Users/bbqman/HermesAgents/ETC/_inbox/fm1/test/tailfm-verified-latest-mirror.fwsc --yes --restart --backup-dir /Users/bbqman/HermesAgents/ETC/_inbox/fm1/backups
```
2. 기기가 "TailFM FM-1" 로 다시 나타나면: `FM1_PY=/Users/bbqman/.hermes/profiles/etc/cache/scratch/fm1venv/bin/python ./verify.sh --device`
3. 결과는 이 파일과 `build/device/device_stats.txt` 에 쌓인다: CPU %, xrun, 띠 그리는 시간(µs)·화면 전체 그리는 시간, 거울 화면 변화(그래프가 정말 움직이는지), 녹음 소리의 변화.
4. 끝나면 일반 빌드를 올려 둔다: `tailfm-verified-latest-plain.fwsc` (같은 폴더, 같은 명령).

## 측정해서 정할 것 (미정)
| 항목 | 지금 값 | 기준 |
| --- | --- | --- |
| 그래프 새로 고침 | 33 ms(약 30 fps) | 띠 그리는 시간이 33 ms 의 절반 이하이고 CPU 가 여유 있으면 유지, 아니면 늘림 |
| 띠 높이 | 84행 | 그리는 시간이 길면 줄임 |
| 릴리스에 거울·USB 오디오 | 시험 빌드에만 있음 | CPU·RAM 영향을 보고 결정 |
