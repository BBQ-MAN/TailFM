# SPDX-License-Identifier: MPL-2.0
"""진도 고정 번호(D54): 단원 추가·단계 삽입·삭제·순서 바꿈 뒤에도 푼 단계의 비트 자리가 그 단계에 남는다.
순수 함수(assign_slots)와, 실제 변환기를 복사한 콘텐츠 폴더에 돌린 결과(lessons.json 의 slot)를 모두 시험한다."""
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import gen_lessons as G  # noqa: E402

fails = 0


def check(cond, what):
    global fails
    if not cond:
        fails += 1
        print("FAIL", what)


# 1. 순수 함수
m = G.assign_slots({}, ["a.x", "a.y", "b.z"])
check(m == {"a.x": 0, "a.y": 1, "b.z": 2}, "처음 번호는 순서대로")
m2 = G.assign_slots(m, ["a.x", "a.new", "a.y", "b.z"])            # 가운데 삽입: 기존 번호는 그대로, 새 단계는 맨 뒤 번호
check(m2["a.x"] == 0 and m2["a.y"] == 1 and m2["b.z"] == 2 and m2["a.new"] == 3, "삽입해도 기존 번호 유지")
m3 = G.assign_slots(m2, ["b.z", "a.x"])                            # 삭제 + 순서 바꿈
check(m3["a.x"] == 0 and m3["b.z"] == 2 and m3["a.y"] == 1 and m3["a.new"] == 3, "삭제·순서 바꿈에도 번호 유지, 빠진 번호도 남음")
m4 = G.assign_slots(m3, ["b.z", "a.x", "c.q"])
check(m4["c.q"] == 4, "빠진 단계의 번호는 다시 쓰지 않는다")
try:
    G.assign_slots({}, [f"k.{i}" for i in range(G.SLOT_MAX + 1)])
    check(False, "256개를 넘으면 실패해야 한다")
except G.Fail:
    pass

# 2. 저장소의 slots.txt 가 현재 수업과 맞는다(빠진 단계 없음, 번호 겹침 없음)
man = G.read_slots(ROOT / "content" / "lessons" / "slots.txt")
check(len(set(man.values())) == len(man), "slots.txt 번호 겹침")
lj = json.loads((ROOT / "app" / "gen" / "lessons.json").read_text(encoding="utf-8"))
cur = {f"{u['id']}.{s['id']}": s["slot"] for u in lj for s in u["steps"]}
check(all(man.get(k) == v for k, v in cur.items()), "lessons.json 의 slot 이 slots.txt 와 같다")

# 3. 실제 변환기: 복사한 콘텐츠를 고치며 몇 번 돌린다
tmp = Path(tempfile.mkdtemp(prefix="tailfm_slots_"))
try:
    content, gen = tmp / "content", tmp / "gen"
    shutil.copytree(ROOT / "content", content)
    env = dict(os.environ, TAILFM_CONTENT=str(content), TAILFM_GEN=str(gen))

    def run():
        r = subprocess.run([sys.executable, str(ROOT / "tools" / "gen_content.py")], env=env, capture_output=True, text=True)
        if r.returncode:
            print(r.stdout, r.stderr)
            check(False, "변환 실패")
            return {}
        d = json.loads((gen / "lessons.json").read_text(encoding="utf-8"))
        return {f"{u['id']}.{s['id']}": s["slot"] for u in d for s in u["steps"]}

    base = run()
    check(len(base) == len(cur) and base == cur, "복사본 기준선이 저장소와 같다")

    def block_of(text, sid):                                      # 구조 파일에서 [[step]] 블록 하나
        for b in re.split(r"(?m)^(?=\[\[step\]\])", text):
            if re.search(rf'(?m)^id = "{sid}"', b):
                return b
        raise KeyError(sid)

    # (a) 단원 02 의 names 쪽 뒤에 새 단계를 끼운다(구조 + 세 언어 문장)
    f = content / "lessons" / "02-keys.toml"
    t = f.read_text(encoding="utf-8")
    src = block_of(t, "names")
    t = t.replace(src, src + src.replace('id = "names"', 'id = "names_extra"'))
    f.write_text(t, encoding="utf-8")
    for lang in ("ko", "en", "ja"):
        lf = content / lang / "lessons" / "02-keys.toml"
        lt = lf.read_text(encoding="utf-8")
        mm = re.search(r"(?ms)^\[names\]\n.*?(?=^\[|\Z)", lt)
        lf.write_text(lt[:mm.end()] + mm.group(0).replace("[names]", "[names_extra]") + lt[mm.end():], encoding="utf-8")
    ins = run()
    check(all(ins.get(k) == v for k, v in base.items()), "삽입 뒤에도 기존 단계의 번호가 그대로")
    check(ins.get("u02.names_extra") == max(base.values()) + 1, "새 단계는 맨 뒤 번호")

    # (b) 단원 07 을 통째로 지운다(구조·문장)
    for p in [content / "lessons" / "07-feedback.toml"] + [content / l / "lessons" / "07-feedback.toml" for l in ("ko", "en", "ja")]:
        p.unlink()
    dele = run()
    check(all(dele.get(k) == v for k, v in ins.items() if not k.startswith("u07.")), "단원을 지워도 나머지 번호 유지")
    check(not any(k.startswith("u07.") for k in dele), "지운 단원은 표에서 빠진다")

    # (c) 순서 바꿈: 단원 02 의 앞 두 단계를 뒤바꾼다(문장 표는 순서와 무관)
    t = f.read_text(encoding="utf-8")
    blocks = re.split(r"(?m)^(?=\[\[step\]\])", t)
    head, steps = blocks[0], blocks[1:]
    steps[0], steps[1] = steps[1], steps[0]
    f.write_text(head + "".join(steps), encoding="utf-8")
    reo = run()
    check(all(reo.get(k) == v for k, v in dele.items()), "순서를 바꿔도 번호 유지")

    # (d) 새 단원 파일을 더한다(02 를 복사해 id 를 바꾼다)
    nu = content / "lessons" / "16-extra.toml"
    nu.write_text(f.read_text(encoding="utf-8").replace('id = "u02"', 'id = "u16"'), encoding="utf-8")
    for lang in ("ko", "en", "ja"):
        (content / lang / "lessons" / "16-extra.toml").write_text((content / lang / "lessons" / "02-keys.toml").read_text(encoding="utf-8"), encoding="utf-8")
    add = run()
    check(all(add.get(k) == v for k, v in reo.items()), "새 단원을 더해도 기존 번호 유지")
    new = sorted(v for k, v in add.items() if k.startswith("u16."))
    check(new and new[0] > max(base.values()) + 1, "새 단원의 번호는 지운 단계의 번호와 겹치지 않는다")
    sl = G.read_slots(content / "lessons" / "slots.txt")
    check(all(sl.get(k) == v for k, v in base.items()), "슬롯 파일에 지운 단계의 번호도 남아 있다")
finally:
    shutil.rmtree(tmp, ignore_errors=True)

print("test_slots:", "통과" if not fails else f"실패 {fails}개")
sys.exit(1 if fails else 0)
