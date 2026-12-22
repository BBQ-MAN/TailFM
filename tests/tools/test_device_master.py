# SPDX-License-Identifier: MPL-2.0
"""device_run 이 끝날 때(정상·예외) 원격 MASTER 고정을 풀어 손잡이가 다시 먹게 하는지(3회차 피드백 2). 기기 없이 가짜 원격으로 시험한다."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent.parent / "tools"))
import device_run as D  # noqa: E402


class FakeRemote:
    def __init__(self):
        self.calls = []

    def run(self, cmd, args=None):
        pass

    def __getattr__(self, name):
        raise AttributeError(name)


def make():
    d = object.__new__(D.Device)
    d.calls = []
    d.ff, d.mirror_ok, d.master_level = None, False, 2000
    d.logf, d.grp0, d.deadline = None, None, None
    d._safe = lambda name, *a: d.calls.append((name, *a))
    d.wavstop = lambda: None
    return d


def released_last(d):
    runs = [c for c in d.calls if c[0] == "run"]
    return bool(runs) and runs[-1][1] == ["release-all"]


# 1) close 는 release-all 로 끝난다(MASTER 를 다시 걸지 않는다)
d = make()
d.close()
assert released_last(d), d.calls

# 2) 명령 실행 중 예외가 나도 run_cmds 의 finally 와 close 가 잇따라 풀어 준다(마지막 호출은 release-all)
d = make()
d.run = lambda w, ctx: (_ for _ in ()).throw(RuntimeError("boom"))
try:
    d.run_cmds([(1, ["wait", "1"])], None)
except RuntimeError:
    pass
d.close()
assert released_last(d), d.calls

# 3) 시험 음량의 기본값은 낮다(스피커로 불쾌하지 않게)
assert D.MASTER_DEFAULT <= 2200
print("test_device_master: 통과")
