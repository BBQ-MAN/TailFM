#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""손으로 돌리고 누른 것이 앱에 어떻게 들어갔는지 본다(시험 빌드(tools/build_test_fw.sh) 필요: app/app.c 의 시험용 SysEx).

  device_hand.py [SECONDS]      기본 60 초. 기기의 노브를 돌리고 버튼을 눌러 보면 바뀐 것만 한 줄씩 나온다:
      노브 K1  +3 (합 +3)        앱이 받은 칸 수(시계 방향이 +). 한 칸(딸깍)이 1 이어야 한다
      버튼 PLAY 눌림 1
  끝나면 패널 보정표(역할→하드웨어 노브·버튼 번호, 방향)도 적는다. 원격 조작(fm1_remote.py)과 손 조작은 같은 plat_enc/plat_buttons 로 들어오므로
  여기서 본 값이 곧 수업·자유 연주가 받는 값이다. 파이썬은 mido+python-rtmidi 가 있는 것으로."""
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "base" / "tools"))
import fm1_remote as R  # noqa: E402

SX = [0x7D, 0x54, 0x46]


def q(r, name):
    r.sysex(SX + [5] + [ord(c) for c in name])
    for f in reversed(r.frames(SX, 0.4, until=lambda f: bool(f) and f[0] == 0x10 and f[1:].decode().startswith(name + "="))):
        t = f[1:].decode()
        if f[0] == 0x10 and t.startswith(name + "="):
            return int(t.split("=", 1)[1]) if t.split("=", 1)[1] != "?" else None
    return None


def main():
    secs = float(sys.argv[1]) if len(sys.argv) > 1 else 60.0
    r = R.FM1()
    names = [("노브", n, f"enc{i}") for i, n in enumerate(R.ENC)] + [("버튼", n, f"btn{i}") for i, n in enumerate(R.BTN)]
    last = {k: q(r, k) for _, _, k in names}
    print(f"{secs:.0f} 초 동안 노브를 돌리고 버튼을 눌러 보세요(Ctrl-C 로 끝)")
    t0 = time.time()
    try:
        while time.time() - t0 < secs:
            for kind, n, k in names:
                v = q(r, k)
                if v is not None and v != last[k]:
                    print(f"{kind} {n:6s} {'%+d' % (v - last[k]) if kind == '노브' else '눌림 %d' % (v - last[k])}   (합 {v})")
                    last[k] = v
    except KeyboardInterrupt:
        pass
    print("패널 보정표 — 역할(" + ",".join(R.ENC) + ") → 하드웨어 노브:", [q(r, f"pe{k}") for k in range(7)], "방향:", [q(r, f"pd{k}") for k in range(7)])
    print("버튼(" + ",".join(R.BTN) + ") → 매트릭스 번호:", [q(r, f"pb{k}") for k in range(14)])


if __name__ == "__main__":
    main()
