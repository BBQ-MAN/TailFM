# SPDX-License-Identifier: MPL-2.0
"""체감 시험: 단계마다 학습자가 실제로 보고 듣는 것을 잰다(시뮬레이터와 실기기에서 같은 스크립트를 쓴다).

  experience.py gen  OUT [lang]   시뮬레이터 스크립트 OUT/exp_<lang>.txt 와 무엇을 어느 파일로 잴지 OUT/plan.json 을 만든다
  experience.py check OUT         스크립트가 남긴 WAV·PNG 를 재서 기준과 비교한다(실패가 있으면 종료 코드 1). 보고서 OUT/report.json
  experience.py doc [--check]     docs/experience-checks.md(단계별 약속·측정·기준 표)를 만든다. --check: 최신인지만 확인

기준(임계값)과 이유는 이 파일 한 곳(THRESH·QUIZ_PROP)에 있고, 표(docs/experience-checks.md)도 같은 곳에서 만든다.
라이브러리는 표준 라이브러리 + PIL(.venv) 뿐이다(numpy 없음)."""
import cmath
import json
import math
import sys
import wave
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import gen_lesson_tests as G          # noqa: E402  (solve·버튼/노브 이름표를 같이 쓴다)

ROOT = Path(__file__).resolve().parent.parent
DOC = ROOT / "docs" / "experience-checks.md"

# ---- 기준: (이름) -> (값, 이유) ------------------------------------------------------------------------------------
THRESH = {
    "pitch_st": (2.0, "음 높이 차이: 반음 2개(온음) 이상이면 초보자도 구별한다"),
    "loud_db": (6.0, "크기 차이: 6 dB(진폭 2배) 이상이면 분명히 다르게 들린다"),
    "length_x": (2.0, "길이 차이: 2배 이상"),
    "bright_x": (1.30, "밝기(스펙트럼 무게중심) 차이: 30 % 이상"),
    "rise_x": (2.0, "차오르는 시간 차이: 2배 이상"),
    "sustain_db": (6.0, "유지 차이: 끝 쪽 크기가 앞쪽보다 6 dB 이상 더 남는 정도"),
    "hi_x": (2.0, "소리가 시작한 직후(약 90 ms)의 2 kHz 위 에너지 비율 차이: 2배 이상('땅' 같은 높은 소리)"),
    "sub_x": (2.0, "낮은 소리 에너지 비율 차이: 2배 이상"),
    "brighten_x": (1.20, "소리가 가는 동안 밝아지는 정도 차이: 20 % 이상"),
    "same_loud_db": (4.0, "묻지 않은 성질(크기)은 ±4 dB 안에서 비슷해야 한다"),
    "silence_db": (-50.0, "이보다 작으면 소리가 없다고 본다(dBFS)"),
    "pic_diff": (0.002, "그림 띠(84 x 240 점)에서 바뀐 점이 이 비율(약 40 점)보다 많아야 '그림이 바뀐 것'(막대 하나가 6 dB 자라면 약 20~40 점)"),
    "wave_amp_px": (4, "물결의 위아래 폭(점)이 이보다 커야 '움직이는 물결'(평평한 선은 0~1)"),
    "wave_cycles_tol": (1.6, "물결 그림의 물결 수는 (측정한 높이 x 12 ms) 와 이 값 안으로 같아야 한다"),
    "snd_change_db": (1.5, "해 보기 전·후 소리: 크기가 이만큼(dB) 바뀌면 '소리가 바뀜'"),
    "snd_change_br": (1.10, "해 보기 전·후 소리: 밝기가 이 배수만큼 바뀌면 '소리가 바뀜'"),
    "snd_change_st": (0.25, "해 보기 전·후 소리: 높이가 이만큼(반음) 바뀌면 '소리가 바뀜'"),
    "free_pic_diff": (0.0005, "자유 연주에서 노브를 돌리면 화면(값 줄 숫자·그림)에서 바뀐 점이 이 비율보다 많아야 한다(숫자 하나만 바뀌어도 이 정도)"),
    "snd_change_band": (3.0, "해 보기 전·후 소리: 1/3 옥타브 띠 중 하나의 크기가 이만큼(dB) 바뀌면 '소리 결이 바뀜'"),
    "snd_change_env": (2.0, "해 보기 전·후 소리: 크기 곡선(20 ms 간격)의 평균 차이가 이만큼(dB)이면 '모양이 바뀜'"),
}
T = {k: v[0] for k, v in THRESH.items()}

# 퀴즈마다 '묻는 성질'과 정답 쪽이 그것을 더 많이(more)/적게(less) 가지는지
QUIZ_PROP = {
    "u01_quiz_high": ("pitch", "more", "높이"), "u01_quiz_loud": ("loud", "more", "크기"), "u01_quiz_long": ("length", "more", "길이"),
    "u02_quiz_c5": ("pitch", "less", "높이"), "u03_quiz_more": ("bright", "more", "밝기(배음)"),
    "u04_quiz_mod": ("bright", "more", "밝기(변조)"), "u05_quiz_ratio": ("bright", "more", "밝기(쇳소리)"),
    "u05_quiz_depth": ("bright", "more", "밝기(깊이)"), "u06_quiz_attack": ("rise", "less", "차오르는 시간"),
    "u06_quiz_hold": ("sustain", "more", "유지"), "u07_quiz_fb": ("bright", "more", "밝기(피드백)"),
    "u08_quiz_stack": ("bright", "more", "밝기(쌓기)"), "u09_quiz_bell": ("bright", "more", "밝기(종)"),
    "u10_quiz_tine": ("hi_early", "more", "처음의 높은 소리(땅)"), "u11_quiz_sub": ("sub", "more", "낮은 울림"),
    "u12_quiz_swell": ("brighten", "more", "점점 밝아짐"), "u13_quiz_full": ("bright", "more", "밝기(꽉 참)"),
}
# 묻지 않은 성질(크기)이 ±4 dB 밖이어도 되는 퀴즈(이유가 있어야 한다): 묻는 성질을 바꾸면 크기도 함께 바뀌는 것들
SAME_EXEMPT = {
    "u04_quiz_mod": "변조기를 켜면 배음이 늘어 같은 레벨에서도 크기가 달라진다",
    "u05_quiz_ratio": "비율을 바꾸면 에너지 분포가 바뀌어 크기가 달라진다",
    "u05_quiz_depth": "깊이를 키우면 에너지가 옆띠로 퍼져 크기가 달라진다",
    "u07_quiz_fb": "피드백을 올리면 배음이 늘어 크기가 달라진다",
    "u08_quiz_stack": "알고리즘이 달라 반송파 수가 다르므로 크기가 다르다",
    "u09_quiz_bell": "비율을 바꾸면 에너지 분포가 바뀌어 크기가 달라진다",
    "u10_quiz_tine": "'땅' 변조기를 끄면 그만큼 크기가 달라진다",
    "u11_quiz_sub": "받침 소리를 끄면 그만큼 크기가 달라진다",
    "u12_quiz_swell": "엔벨로프가 달라 크기 곡선이 다르다",
    "u13_quiz_full": "오퍼레이터를 끄면 그만큼 크기가 달라진다",
    "u06_quiz_attack": "엔벨로프가 달라 크기 곡선이 다르다",
    "u06_quiz_hold": "엔벨로프가 달라 크기 곡선이 다르다",
    "u01_quiz_long": "길이가 다른 소리는 평균 크기가 다르다",
}
# 연속한 두 설명 쪽의 그림이 같아도 되는 쌍(이유)
SILENT_OK = {"u04_quiet": "연주 음이 없는 오퍼레이터(변조기)만 켠 시범: 소리가 안 나는 것이 약속이다"}
HARM_COLS = {"u03_try_add2": (2,), "u03_try_add3": (3,), "u03_try_add45": (4, 5)}      # 배음 단계에서 키운 배음의 배수
SAME_PIC_OK = {
    ("u09_ring", "u09_ring_why"): "같은 종소리의 엔벨로프를 보며 설명만 이어진다. 점은 소리를 따라 다르게 움직인다",
    ("u01_shake", "u01_sine"): "둘 다 같은 사인파의 물결을 보여 준다. 글이 가리키는 것(떨림 / 사인파라는 이름)만 다르다",
    ("u04_operator", "u04_settings"): "같은 A4 사인파를 보며 설명만 이어진다(오퍼레이터 → 설정값). 같은 소리면 물결도 같은 모양으로 멈춰 보인다",
    ("u01_sine", "u01_pitch"):"같은 A4 사인파를 보며 설명만 이어진다(이름 → 1초에 440번). 실기기의 물결은 같은 소리면 같은 모양으로 멈춰 보인다(시뮬레이터에서 조금 달랐던 것은 위상 차이일 뿐)",
}


def tagof(u, st):
    return f"{u['id']}_{st['id']}"


# ======================================================================== 스크립트 만들기 ===
def keysolve(st, shot):
    """건반 목표를 이루되, 첫 건반을 누르고 있는 동안 화면 사진을 찍는다"""
    L, first = [], True
    for g in st["goal"]:
        k = g["kind"]
        keys = [g["v"] - 53] if k == "key" else [0] if k == "any" else list(range(g["v"]))
        for n in keys:
            L += [f"key {n} down 100", "wait 260" if first else "wait 40"]
            if first:
                L.append(f"shot {shot}")
                first = False
            L += [f"key {n} up", "wait 60"]
    return L


def solve_turns(st, knobbed):
    """해 보기를 이루는 명령. 둘러보기의 노브는 한 칸이 아니라 열 칸(소리가 분명히 바뀌게)"""
    L = []
    for g in st["goal"]:
        if g["kind"] == "enc" and knobbed and g["v"] in (1, 3, 4, 5, 6):
            L += [f"turn {G.ENC_N[g['v']]} 10", "wait 40"]
        else:
            L += G.solve({"goal": [g]})
    return L


def build(units, lang):
    P = []                                   # plan: 단계마다 잴 것
    L = ["# 자동 생성(tools/experience.py): 단계마다 보고 듣는 것을 잰다 — 언어 " + lang, "listen", "wait 600",
         f"turn SELECT {G.LANG_INDEX[lang]}", "tap SEL", "wait 80", "tap SEL", "wait 80", "expect screen 2"]
    for ui, u in enumerate(units):
        L.append(f"#@unit {ui}")               # (실기기 시험이 덩어리로 끊는 표시: tools/device_run.py. 시뮬레이터는 주석으로 읽는다)
        if ui:
            L.append("turn SELECT 1")
        L += ["tap SEL", "wait 80", "expect screen 7", f"expect unit {ui}"]
        for si, st in enumerate(u["steps"]):
            tag = tagof(u, st)
            rec = {"tag": tag, "unit": u["id"], "step": st["id"], "type": st["type"], "visual": st["visual"], "preset": st["preset"],
                   "demo": st["demo"], "demo_ms": st["demo_ms"], "ab": bool(st["a"]), "goal": [g["kind"] for g in st["goal"]],
                   "answer": st["answer"], "hl": st["hl"], "files": {}}
            L += [f"#@step {ui} {si} {len(u['steps'])} {tag}", f"expect step {si}", "wait 150"]
            snd = bool(st["demo"] or st["a"])
            if st["type"] == "page":
                if snd:
                    ms = st["demo_ms"] + 700 if st["demo"] else 2700
                    L += [f"wav {tag}.wav", "tap PLAY"]
                    if st["a"]:
                        L += ["wait 450", f"shot {tag}_A.png", "wait 1200", f"shot {tag}_B.png", f"wait {ms - 1650}"]
                        rec["files"] = {"wav": f"{tag}.wav", "A": f"{tag}_A.png", "B": f"{tag}_B.png"}
                    else:
                        L += ["wait 350", f"shot {tag}_1.png", f"wait {ms - 350}"]
                        rec["files"] = {"wav": f"{tag}.wav", "1": f"{tag}_1.png"}
                    L.append("wavstop")
                else:
                    L += ["wait 200", f"shot {tag}_1.png"]
                    rec["files"] = {"1": f"{tag}_1.png"}
                rec["mode"] = "page_sound" if snd else "page_still"
                L.append("expect solved 1")
            elif st["type"] == "try":
                ui_only = all(g["kind"] in ("btn", "enc", "master") for g in st["goal"])
                knobbed = st["id"] in ("try_k1", "try_k234", "try_algo") and u["id"] == "u00"
                keyg = all(g["kind"] in ("key", "any", "keys") for g in st["goal"])
                if keyg:                                          # 건반 목표: 누르기 전엔 조용, 누르는 동안 소리·그림
                    L += [f"shot {tag}_before.png", f"wav {tag}_after.wav"] + keysolve(st, f"{tag}_after.png") + ["wait 300", "wavstop"]
                    rec["files"] = {"before_png": f"{tag}_before.png", "after_wav": f"{tag}_after.wav", "after_png": f"{tag}_after.png"}
                    rec["mode"] = "try_keys"
                elif ui_only and not knobbed:
                    L += ["wait 150", f"shot {tag}_before.png"] + solve_turns(st, False) + ["wait 150", f"shot {tag}_after.png"]
                    rec["files"] = {"before_png": f"{tag}_before.png", "after_png": f"{tag}_after.png"}
                    rec["mode"] = "try_ui"
                else:                                             # 값 목표(노브): 바꾸기 전·후에 같은 시범(PLAY)을 녹음
                    dm = max(st["demo_ms"], 1200) + 400 + (1500 if tag.endswith("_release") else 0)   # 놓을 때 값은 시범이 끝난 뒤 꼬리에서 들린다
                    L += [f"wav {tag}_before.wav", "tap PLAY", "wait 350", f"shot {tag}_before.png", f"wait {dm - 350}", "wavstop"]
                    L += solve_turns(st, knobbed)
                    L += ["wait 100", f"wav {tag}_after.wav", "tap PLAY", "wait 350", f"shot {tag}_after.png", f"wait {dm - 350}", "wavstop"]
                    rec["files"] = {"before_wav": f"{tag}_before.wav", "after_wav": f"{tag}_after.wav",
                                    "before_png": f"{tag}_before.png", "after_png": f"{tag}_after.png"}
                    rec["mode"] = "try_knob"
                L.append("expect solved 1")
            else:
                L += [f"wav {tag}.wav", "tap PLAY", "wait 450", f"shot {tag}_A.png", "wait 1200", f"shot {tag}_B.png", "wait 1300", "wavstop"]
                rec["files"] = {"wav": f"{tag}.wav", "A": f"{tag}_A.png", "B": f"{tag}_B.png"}
                rec["mode"] = "quiz"
                L += ["tap SEL" if st["answer"] == 1 else "turn SELECT 1", "wait 30"]
                if st["answer"] == 0:
                    L.append("tap SEL")
                L += ["wait 30", "expect wrong 1", "expect solved 0"]
                L += ["turn SELECT 1" if st["answer"] == 1 else "turn SELECT -1", "wait 30", "tap SEL", "wait 30", "expect solved 1"]
            L += ["tap SEL", "wait 40"]
            P.append(rec)
        L += [f"#@unitend {ui}", "expect screen 8", "tap HOME" if u.get("next") else "tap SEL", "wait 40", "expect screen 2"]    # (next 가 있으면 SEL 은 따라 하기를 연다)
    L += ["#@free"] + free_and_chal()
    return L, P


# (이름, 돌리는 명령, 미리 고를 음색 이동). 피드백은 피드백이 걸린 음색(fbsaw)에서, 알고리즘은 오퍼레이터를 모두 켠 음색(six)에서 잰다
FREE_PROBES = [("k1", ["turn K1 6"], 0), ("k2", ["turn K2 -15"], 0), ("k3", ["turn K3 7"], 0), ("k4", ["turn K4 5"], -3),
               ("algo", ["turn ALGO 3"], -2), ("preset", ["turn PRESET 2"], 0), ("octplus", ["tap OCT+"], 0)]


def probe(name, turn, shift=0):
    tag = f"free_{name}"
    pre, post = ([f"turn PRESET {shift}", "wait 60"], [f"turn PRESET {-shift}", "wait 60"]) if shift else ([], [])
    return (pre + [f"wav {tag}_before.wav", "key 14 down 100", "wait 300", f"shot {tag}_before.png", "wait 600", "key 14 up", "wait 500", "wavstop"] +
            list(turn) + ["wait 150", f"wav {tag}_after.wav", "key 14 down 100", "wait 300", f"shot {tag}_after.png", "wait 600", "key 14 up", "wait 500", "wavstop"] + post)


def free_and_chal():
    """자유 연주와 소리 맞히기: 노브마다 소리·그림이 바뀌는지(건반을 누른 채 전·후를 녹음)"""
    L = ["tap HOME", "wait 60", "turn SELECT -3", "wait 30", "turn SELECT 1", "wait 30", "tap SEL", "wait 100", "expect screen 3"]
    L += ["turn PRESET 7", "wait 60", "turn SELECT -1", "wait 30"]       # 여러 오퍼레이터가 있는 음색, OP1
    for name, turn, shift in FREE_PROBES:
        L += probe(name, turn, shift)
    L += ["turn PRESET -6", "wait 60"]                                      # 반송파가 OP1 하나뿐인 음색(pad)에서 엔벨로프를 잰다
    L += ["tap SEL", "wait 80"] + probe("env_r", ["turn K1 -30"])           # 엔벨로프 화면(SEL): R1..R4, L1..L4
    L += ["tap SEL", "wait 80"] + probe("env_l", ["turn K3 -40"])
    L += ["tap SEL", "wait 80", "turn PRESET -1", "wait 80", "key 14 down 100", "wait 600", "shot free_scope_on.png", "key 14 up", "wait 3000", "shot free_scope_off.png"]   # 소리 그림 쪽(물결+스펙트럼)
    L += ["tap HOME", "wait 80", "expect screen 1", "turn SELECT 3", "wait 30", "tap SEL", "wait 100", "expect screen 9"]   # 소리 맞히기
    for name, turn in [("ch_k1", ["turn K1 6"]), ("ch_k2", ["turn K2 -20"]), ("ch_k3", ["turn K3 4"])]:
        L += probe(name, turn)
    L += ["tap HOME", "wait 60"]
    return L


# ======================================================================== 소리 재기 ===
def load_wav(path):
    w = wave.open(str(path))
    n, r, sw, ch = w.getnframes(), w.getframerate(), w.getsampwidth(), w.getnchannels()
    raw = w.readframes(n)
    full = float(1 << (8 * sw - 1))
    x = [int.from_bytes(raw[i:i + sw], "little", signed=True) / full for i in range(0, len(raw) - sw * ch + 1, sw * ch)]
    return x, r


def rms_db(x, a, b):
    seg = x[a:b]
    if not seg:
        return -120.0
    return 10 * math.log10(max(sum(v * v for v in seg) / len(seg), 1e-12))


def env_curve(x, r, hop=0.02):
    n = int(r * hop)
    return [rms_db(x, i, i + n) for i in range(0, len(x) - n, n)]


def onset(x, r, thr_db=-45.0, after=0.0):
    n = int(r * 0.01)
    for i in range(int(after * r), len(x) - n, n):
        if rms_db(x, i, i + n) > thr_db:
            return i / r
    return None


def fft(a):
    n = len(a)
    if n == 1:
        return a
    ev, od = fft(a[0::2]), fft(a[1::2])
    t = [cmath.exp(-2j * math.pi * k / n) * od[k] for k in range(n // 2)]
    return [ev[k] + t[k] for k in range(n // 2)] + [ev[k] - t[k] for k in range(n // 2)]


def spectrum(x, r, t0, n=4096):
    a = int(t0 * r)
    seg = x[a:a + n]
    if len(seg) < n:
        seg = seg + [0.0] * (n - len(seg))
    w = [seg[i] * (0.5 - 0.5 * math.cos(2 * math.pi * i / n)) for i in range(n)]
    return [abs(v) for v in fft([complex(v) for v in w])[: n // 2]]


def centroid(x, r, t0, fmax=8000.0):
    X = spectrum(x, r, t0)
    n = len(X) * 2
    num = den = 0.0
    for k in range(1, min(int(fmax * n / r), len(X))):
        num += k * r / n * X[k]
        den += X[k]
    return num / den if den > 0 else 0.0


def lowband(x, r, t0):
    """150 Hz 아래 에너지 / 전체(0~8 kHz) 에너지"""
    X = spectrum(x, r, t0)
    n = len(X) * 2
    lo = sum(X[k] ** 2 for k in range(1, int(150 * n / r)))
    tot = sum(X[k] ** 2 for k in range(1, min(int(8000 * n / r), len(X)))) or 1e-12
    return lo / tot


def bands_db(x, r, t0):
    """1/3 옥타브 띠(100 Hz~6.4 kHz)별 크기(dB)"""
    X = spectrum(x, r, t0)
    n = len(X) * 2
    out = []
    for i in range(18):
        lo, hi = 100 * 2 ** (i / 3), 100 * 2 ** ((i + 1) / 3)
        e = sum(X[k] ** 2 for k in range(max(int(lo * n / r), 1), max(int(hi * n / r), 2)))
        out.append(10 * math.log10(max(e, 1e-9)))
    return out


def hiband(x, r, t0):
    """2 kHz 위 에너지 / 전체(0~8 kHz) 에너지"""
    X = spectrum(x, r, t0)
    n = len(X) * 2
    hi = sum(X[k] ** 2 for k in range(int(2000 * n / r), min(int(8000 * n / r), len(X))))
    tot = sum(X[k] ** 2 for k in range(1, min(int(8000 * n / r), len(X)))) or 1e-12
    return hi / tot


def f0(x, r, t0, dur=0.05):
    """자기상관으로 기본 주파수(Hz). 못 찾으면 0"""
    a = int(t0 * r)
    d = 2                                                        # 22 kHz 로 줄여 계산량을 반으로
    seg = x[a:a + int(dur * r) * 2:d]
    n = len(seg)
    if n < 400:
        return 0.0
    rr = r / d
    lo, hi = int(rr / 1500), int(rr / 70)
    e0 = sum(v * v for v in seg[: n - hi]) or 1e-12
    cs = [(lag, sum(seg[i] * seg[i + lag] for i in range(n - hi)) / e0) for lag in range(lo, hi)]
    best = max((c for _, c in cs), default=0.0)
    if best < 0.5:
        return 0.0
    bl = next(lag for lag, c in cs if c >= 0.95 * best)             # 가장 짧은 주기(배수 주기를 고르지 않게)
    return rr / bl


def st_diff(f1, f2):
    return 12 * math.log2(f1 / f2) if f1 > 0 and f2 > 0 else float("nan")


def seg_props(x, r, t0, t1):
    """소리 한 토막(t0..t1 초)의 성질. 토막 안에서 소리가 시작한 때를 기준으로 잰다(토막 앞이 조용해도 같은 결과)"""
    a, b = int(t0 * r), int(t1 * r)
    env = env_curve(x[a:b], r)
    pk = max(env) if env else -120.0
    above = [i for i, v in enumerate(env) if v > pk - 40.0]
    st = above[0] if above else 0
    length = (above[-1] - st + 1) * 0.02 if above else 0.0
    base = t0 + st * 0.02                                         # 이 토막에서 소리가 시작한 때(초)
    seg = env[st:]
    n = len(seg)
    early = sum(seg[2:7]) / max(len(seg[2:7]), 1) if n > 7 else pk
    late = sum(seg[-8:-2]) / max(len(seg[-8:-2]), 1) if n > 10 else early
    rise = next((i for i, v in enumerate(seg) if v > pk - 6.0), 0) * 0.02 + 0.01
    return {"rms_db": rms_db(x, int((base + 0.1) * r), int((base + 0.4) * r)), "peak_db": pk, "length": length, "rise": rise,
            "sustain_db": late - early, "env": env, "f0": f0(x, r, base + 0.1), "cent": centroid(x, r, base + 0.1),
            "cent_early": centroid(x, r, base + 0.02), "hi_early": hiband(x, r, base), "cent_late": centroid(x, r, base + max(length - 0.25, 0.1)),
            "sub": lowband(x, r, base + 0.1), "bands": bands_db(x, r, base + 0.2), "bands0": bands_db(x, r, base)}


def quiz_sides(x, r):
    t0 = onset(x, r)
    if t0 is None:
        return None, None, None
    return t0, seg_props(x, r, t0 + 0.01, t0 + 0.88), seg_props(x, r, t0 + 1.26, t0 + 2.14)


def prop_value(p, which):
    return {"pitch": lambda: p["f0"], "loud": lambda: p["rms_db"], "length": lambda: p["length"], "bright": lambda: p["cent"],
            "rise": lambda: p["rise"], "sustain": lambda: p["sustain_db"], "hi_early": lambda: p["hi_early"],
            "sub": lambda: p["sub"], "brighten": lambda: p["cent_late"] / max(p["cent_early"], 1.0)}[which]()


def compare(which, a, b):
    """a 가 b 보다 얼마나 '더' 가졌나: (차이, 단위, 기준). 비율 성질은 자연로그로 비교한다(차이 = ln(a/b), 기준 = ln(배수))"""
    va, vb = prop_value(a, which), prop_value(b, which)
    if which == "pitch":
        return st_diff(va, vb), "반음", T["pitch_st"]
    if which == "loud":
        return va - vb, "dB", T["loud_db"]
    if which == "sustain":
        return va - vb, "dB", T["sustain_db"]
    need = {"length": T["length_x"], "bright": T["bright_x"], "rise": T["rise_x"], "hi_early": T["hi_x"],
            "sub": T["sub_x"], "brighten": T["brighten_x"]}[which]
    if va <= 0 or vb <= 0:
        return float("nan"), "ln배", math.log(need)
    return math.log(va / vb), "ln배", math.log(need)


# ======================================================================== 그림 재기 ===
def png_metrics(path):
    from PIL import Image
    im = Image.open(path).convert("RGB")
    W, H = im.size
    px = im.load()
    cols = {"blue": (96, 170, 255), "ok": (96, 222, 144), "acc": (255, 176, 64)}
    cnt = {k: 0 for k in cols}
    trace = {}
    bars = [0] * 56
    for y in range(28, 112):
        for x in range(W):
            c = px[x, y]
            for k, v in cols.items():
                if abs(c[0] - v[0]) <= 10 and abs(c[1] - v[1]) <= 10 and abs(c[2] - v[2]) <= 10:      # (화면은 RGB565 라 값이 조금 어긋난다)
                    cnt[k] += 1
                    if k == "blue":
                        trace.setdefault(x, []).append(y)
                        if 8 <= x < 232:
                            bars[(x - 8) // 4] += 1
    hcols = [0] * 8                      # 배음 그림(1배~8배, 폭 28 점마다 18 점 폭의 막대): 칸마다 파란 점이 가장 많은 세로줄의 점 수 = 막대 높이
    for i in range(8):
        hcols[i] = max((len(trace.get(8 + i * 28 + 5 + dx, [])) for dx in range(18)), default=0)
    ys = [sum(v) / len(v) for x, v in sorted(trace.items()) if 8 <= x < 232]
    amp = (max(ys) - min(ys)) if ys else 0
    cyc = sum(1 for i in range(1, len(ys)) if ys[i - 1] > 70.0 and ys[i] <= 70.0)
    return {"blue": cnt["blue"], "ok": cnt["ok"], "acc": cnt["acc"], "amp": amp, "cycles": cyc,
            "peak_bar": max(range(56), key=lambda i: bars[i]) if any(bars) else -1, "peak_h": max(bars), "hcols": hcols}


def scope2_metrics(path):
    """자유 연주 소리 그림 쪽: 위 칸(y 32~66)의 파란 물결이 차지한 가로 칸 수·세로 줄 수, 아래 칸(y 68~110)의 스펙트럼 파란 점 수"""
    from PIL import Image
    im = Image.open(path).convert("RGB")
    px = im.load()
    blue = (96, 170, 255)
    near = lambda c: all(abs(c[i] - blue[i]) <= 10 for i in range(3))
    cols, rows, bars = set(), set(), 0
    for y in range(32, 67):
        for x in range(8, 232):
            if near(px[x, y]):
                cols.add(x)
                rows.add(y)
    for y in range(68, 111):
        for x in range(8, 232):
            bars += near(px[x, y])
    return {"wave_cols": len(cols), "wave_rows": len(rows), "bar_px": bars}


def band_diff(pa, pb, box=(0, 28, 240, 112)):
    from PIL import Image
    a, b = Image.open(pa).convert("RGB"), Image.open(pb).convert("RGB")
    ca, cb = a.crop(box).getdata(), b.crop(box).getdata()
    return sum(1 for p, q in zip(ca, cb) if p != q) / ((box[2] - box[0]) * (box[3] - box[1]))


# ======================================================================== 검사 ===
class Rep:
    def __init__(self):
        self.rows, self.fails = [], 0

    def add(self, tag, name, ok, detail):
        self.rows.append({"tag": tag, "check": name, "ok": bool(ok), "detail": detail})
        if not ok:
            self.fails += 1
            print(f"실패 {tag} · {name}: {detail}")


def _alive(vis, m):
    if vis == "wave":
        return m["amp"] >= T["wave_amp_px"]
    if vis == "spectrum":
        return m["peak_h"] >= 8
    if vis == "harmonics":
        return max(m["hcols"]) >= 8
    if vis == "envelope":
        return m["ok"] >= 15
    if vis == "algo":
        return m["ok"] >= 4
    return True


def _alive_detail(vis, m):
    return {"wave": f"물결 폭 {m['amp']:.0f} 점", "spectrum": f"막대 높이 {m['peak_h']} 점", "harmonics": f"배음 막대 높이 {m['hcols']}", "envelope": f"점 {m['ok']} 개",
            "algo": f"막대 {m['ok']} 점"}.get(vis, "(해당 없음)")


def sound_changed(b, a, tail=False):
    dl, dbr, dst = a["rms_db"] - b["rms_db"], a["cent"] / max(b["cent"], 1), st_diff(a["f0"], b["f0"])
    n = min(len(a["env"]), len(b["env"]))
    dd = [abs(a["env"][i] - b["env"][i]) for i in range(n)]
    denv = (max(dd, default=0.0) if tail else sum(dd) / max(n, 1))
    dband = max((abs(p - q) for k in ("bands", "bands0") for p, q in zip(a[k], b[k]) if max(p, q) > -20), default=0.0)   # 소리 시작 직후(0~90 ms)와 그 뒤 둘 다
    ok = (dband >= T["snd_change_band"] or abs(dl) >= T["snd_change_db"] or dbr >= T["snd_change_br"] or dbr <= 1 / T["snd_change_br"] or
          (dst == dst and abs(dst) >= T["snd_change_st"]) or denv >= T["snd_change_env"])
    return ok, f"크기 {dl:+.1f} dB, 밝기 x{dbr:.2f}, 높이 {dst:+.2f} 반음, 모양 {denv:.1f} dB, 띠 {dband:.1f} dB"


def check_all(out, md=None):
    out = Path(out)
    plan = json.loads((out / "plan.json").read_text(encoding="utf-8"))
    R = Rep()
    prev = None
    steps = json.loads((out / "steps.json").read_text(encoding="utf-8")) if (out / "steps.json").exists() else {}   # 실기기: tools/device_run.py 의 단계별 결과
    for rec in plan:
        tag, mode, f, vis = rec["tag"], rec["mode"], rec["files"], rec["visual"]
        if tag in steps:
            sr = steps[tag]
            R.add(tag, "기기에서 단계가 진행됐다(시작 상태·목표·다음으로 넘어감)", sr["status"].startswith("통과"),
                  sr["status"] + (" (시작 상태를 옮겨 복구)" if sr.get("recovered") else "") + ("; " + " / ".join(sr["notes"][-2:]) if sr["notes"] else ""))
            if sr["status"] == "어긋남":                 # 어긋난 단계의 파일은 다른 화면일 수 있어 재지 않는다
                prev = None
                continue
        pic = None
        if mode == "page_sound":
            x, r = load_wav(out / f["wav"])
            t0 = onset(x, r)
            if tag in SILENT_OK:
                R.add(tag, "(예외: " + SILENT_OK[tag] + ")", t0 is None, f"처음 소리 {t0}")
                prev = None
                continue
            R.add(tag, "시범 소리가 난다", t0 is not None, f"처음 소리 {t0}")
            if t0 is None:
                prev = None
                continue
            if rec["ab"]:
                a, b = seg_props(x, r, t0 + 0.01, t0 + 0.88), seg_props(x, r, t0 + 1.26, t0 + 2.14)
                ma, mb = png_metrics(out / f["A"]), png_metrics(out / f["B"])
                differ = (abs(a["rms_db"] - b["rms_db"]) >= 3 or abs(st_diff(a["f0"], b["f0"]) or 0) >= 1 or a["length"] * 1.5 < b["length"] or
                          b["length"] * 1.5 < a["length"] or abs(a["cent"] / max(b["cent"], 1) - 1) > 0.1)
                R.add(tag, "A·B 소리가 서로 다르다", differ,
                      f"크기 {a['rms_db']:.1f}/{b['rms_db']:.1f} dB, 높이 {a['f0']:.0f}/{b['f0']:.0f} Hz, 길이 {a['length']:.2f}/{b['length']:.2f} s")
                dpic = band_diff(out / f["A"], out / f["B"])
                R.add(tag, "그림이 A→B 소리를 따라 바뀐다", dpic > T["pic_diff"], f"바뀐 점 {dpic:.3f}")
                if tag == "u01_loud":
                    R.add(tag, "큰 소리의 물결 폭 ≥ 작은 소리의 1.8배", mb["amp"] >= 1.8 * max(ma["amp"], 1) and ma["amp"] >= 2, f"물결 폭 {ma['amp']:.0f}→{mb['amp']:.0f} 점")
                pic = [out / f["A"], out / f["B"]]
            else:
                p1 = png_metrics(out / f["1"])
                pic = out / f["1"]
                R.add(tag, "시범 음에 그림이 움직인다(소리가 날 때)", _alive(vis, p1), _alive_detail(vis, p1))
                if vis == "wave" and rec["preset"] == "sine":
                    fz = f0(x, r, t0 + 0.2)
                    exp = fz * 0.012
                    R.add(tag, "물결 수 = 높이 x 12 ms", abs(p1["cycles"] - exp) <= T["wave_cycles_tol"], f"그림 {p1['cycles']} / 기대 {exp:.1f} (측정 {fz:.0f} Hz)")
                if vis == "spectrum" and rec["preset"] == "sine":
                    fz = f0(x, r, t0 + 0.2)
                    R.add(tag, "스펙트럼의 가장 높은 막대 = 소리 높이", abs(p1["peak_bar"] - fz / 98.4) <= 1.6, f"막대 {p1['peak_bar']} / 기대 {fz / 98.4:.1f} (측정 {fz:.0f} Hz)")
                if vis == "harmonics" and rec["preset"] == "sine":
                    hc = p1["hcols"]
                    R.add(tag, "배음 그림: 사인파는 1배 막대 하나뿐", hc[0] >= 8 and max(hc[1:]) <= 4, f"막대 높이(1배~8배) {hc}")
        elif mode == "page_still":
            pic = out / f["1"]
            if vis == "panel":
                m = png_metrics(pic)
                R.add(tag, "기기 그림에 표시가 있다", m["acc"] >= (0 if not rec["hl"] else 15), f"주황 점 {m['acc']}")
        elif mode == "try_keys":
            x, r = load_wav(out / f["after_wav"])
            t0 = onset(x, r)
            R.add(tag, "건반을 누르면 소리가 난다", t0 is not None, f"처음 소리 {t0}")
            pb, pa = png_metrics(out / f["before_png"]), png_metrics(out / f["after_png"])
            if vis in ("wave", "spectrum", "harmonics"):
                R.add(tag, "누르기 전엔 조용한 그림, 누르는 동안 움직이는 그림", not _alive(vis, pb) and _alive(vis, pa),
                      f"전 {_alive_detail(vis, pb)} / 후 {_alive_detail(vis, pa)}")
        elif mode == "try_ui":
            m = png_metrics(out / f["before_png"])
            R.add(tag, "기기 그림에 표시가 있다", m["acc"] >= 15, f"주황 점 {m['acc']}")
            pic = out / f["before_png"]
        elif mode == "try_knob":
            xb, r = load_wav(out / f["before_wav"])
            xa, _ = load_wav(out / f["after_wav"])
            tb, ta = onset(xb, r), onset(xa, r)
            R.add(tag, "해 보기 시범(PLAY)에서 소리가 난다", tb is not None and ta is not None, f"전 {tb} 후 {ta}")
            if tb is not None and ta is not None:
                sb, sa = seg_props(xb, r, tb + 0.01, tb + 1.0), seg_props(xa, r, ta + 0.01, ta + 1.0)
                # 놓을 때(release) 단계만 크기 곡선을 2.5 초로 넓히고 가장 크게 벌어진 곳으로 잰다: 그 값은 시범이 끝난 꼬리에서만 들린다
                rel = tag.endswith("_release")
                if rel:
                    for s, xx, t in ((sb, xb, tb), (sa, xa, ta)):
                        s["env"] = env_curve(xx[int((t + 0.01) * r):int((t + 2.5) * r)], r)
                ok, det = sound_changed(sb, sa, rel)
                R.add(tag, "값을 바꾸면 소리가 바뀐다", ok, det)
            pb = png_metrics(out / f["before_png"])
            dpic = band_diff(out / f["before_png"], out / f["after_png"])
            if vis not in ("none", "keys", "panel"):
                R.add(tag, "값을 바꾸면 그림이 바뀐다", dpic > T["pic_diff"], f"바뀐 점 {dpic:.3f}")
                R.add(tag, "시범 음에 그림이 움직인다", _alive(vis, pb), _alive_detail(vis, pb))
            if vis == "panel":
                R.add(tag, "기기 그림에 표시가 있다", pb["acc"] >= 15, f"주황 점 {pb['acc']}")
            if tag in HARM_COLS:                 # 키운 배음이 자기 자리(N배) 막대로 따로 솟고, 막대 사이에 틈이 있다(배음이 왼쪽 끝에 몰려 안 보이던 결함)
                pa = png_metrics(out / f["after_png"])
                want = HARM_COLS[tag]
                hc = pa["hcols"]
                R.add(tag, "키운 배음이 자기 배수 자리에 따로 솟는다", all(hc[c - 1] >= 8 for c in want) and hc[0] >= 8, f"막대 높이(1배~8배) {hc}, 기대 {want}배")
        elif mode == "quiz":
            x, r = load_wav(out / f["wav"])
            t0, a, b = quiz_sides(x, r)
            R.add(tag, "퀴즈: 두 소리가 난다", t0 is not None and b is not None and a["peak_db"] > T["silence_db"] and b["peak_db"] > T["silence_db"],
                  f"A {a and round(a['peak_db'], 1)} B {b and round(b['peak_db'], 1)} dB")
            if t0 is None or a is None or b is None:
                prev = None
                continue
            prop, more, label = QUIZ_PROP[tag]
            ans, oth = (a, b) if rec["answer"] == 0 else (b, a)
            d, unit, need = compare(prop, ans, oth)
            sign = 1 if more == "more" else -1
            R.add(tag, f"묻는 성질({label}): 정답 쪽이 {'더' if more == 'more' else '덜'} 가진다", d == d and sign * d >= need - 1e-9,
                  f"정답−반대 = {d:+.2f} {unit} (기준 {need:.2f} 이상, 부호 {'+' if sign > 0 else '-'})")
            if prop != "loud":
                dl = a["rms_db"] - b["rms_db"]
                if tag in SAME_EXEMPT:
                    R.add(tag, "묻지 않은 크기(예외: " + SAME_EXEMPT[tag] + ")", True, f"A {a['rms_db']:.1f} / B {b['rms_db']:.1f} dB (참고)")
                else:
                    R.add(tag, "묻지 않은 크기는 ±4 dB 안", abs(dl) <= T["same_loud_db"], f"A {a['rms_db']:.1f} / B {b['rms_db']:.1f} dB")
            dq = band_diff(out / f["A"], out / f["B"])
            R.add(tag, "퀴즈 카드가 지금 나는 소리를 따라 켜진다", dq > 0.002, f"바뀐 점 {dq:.4f}")
        # ---- 연속한 설명 쪽의 그림이 같지 않은가 ----
        if mode in ("page_sound", "page_still") and pic is not None:
            if prev and prev[1] == rec["unit"]:
                pics = pic if isinstance(pic, list) else [pic]
                d = max(band_diff(p, q) for p in (prev[0] if isinstance(prev[0], list) else [prev[0]]) for q in pics)   # 한 쪽에 그림이 둘(A·B)이면 어느 둘이든 달라지면 된다
                ok_pair = (prev[2], tag) in SAME_PIC_OK
                R.add(tag, "앞 쪽과 그림이 같지 않다", d > T["pic_diff"] or ok_pair,
                      f"바뀐 점 {d:.3f}" + (f" (예외: {SAME_PIC_OK[(prev[2], tag)]})" if ok_pair and d <= T["pic_diff"] else ""))
            prev = (pic, rec["unit"], tag)
        else:
            prev = None
    # ---- 자유 연주·소리 맞히기 ----
    for name in [n for n, _, _ in FREE_PROBES] + ["env_r", "env_l", "ch_k1", "ch_k2", "ch_k3"]:
        tag = f"free_{name}"
        if not (out / f"{tag}_before.wav").exists():
            R.add(tag, "측정 파일이 있다", False, "스크립트가 만든 파일이 없다")
            continue
        xb, r = load_wav(out / f"{tag}_before.wav")
        xa, _ = load_wav(out / f"{tag}_after.wav")
        ok, det = sound_changed(seg_props(xb, r, 0.0, 0.6), seg_props(xa, r, 0.0, 0.6))
        R.add(tag, "노브를 돌리면 소리가 바뀐다", ok, det)
        if name != "octplus" and not name.startswith("ch_"):
            dp = band_diff(out / f"{tag}_before.png", out / f"{tag}_after.png", (0, 0, 240, 240))       # 자유 연주는 값 줄도 그림이다
            R.add(tag, "노브를 돌리면 화면(값 줄·그림)이 바뀐다", dp > T["free_pic_diff"], f"바뀐 점 {dp:.4f}")
    on, off = scope2_metrics(out / "free_scope_on.png"), scope2_metrics(out / "free_scope_off.png")
    R.add("free_scope", "소리 그림 쪽: 소리가 날 때 물결·스펙트럼이 움직인다", on["wave_cols"] >= 150 and on["bar_px"] >= 40,
          f"물결 가로 {on['wave_cols']} 칸, 막대 {on['bar_px']} 점")
    R.add("free_scope", "소리가 끝나면 평평한 선·빈 스펙트럼", off["bar_px"] <= 5 and off["wave_rows"] <= 2, f"막대 {off['bar_px']} 점, 물결 높이 {off['wave_rows']} 줄")
    (out / "report.json").write_text(json.dumps(R.rows, ensure_ascii=False, indent=1), encoding="utf-8")
    print(f"체감 시험: 검사 {len(R.rows)}개, 실패 {R.fails}개")
    if md:
        write_md(out, R, md)
    return R.fails


def steps_md(out):
    p = out / "steps.json"
    if not p.exists():
        return ["(steps.json 없음)"]
    st = json.loads(p.read_text(encoding="utf-8"))
    cnt = {}
    for r in st.values():
        cnt[r["status"]] = cnt.get(r["status"], 0) + 1
    L = ["덩어리 " + str(len(st)) + "개: " + ", ".join(f"{k} {v}" for k, v in sorted(cnt.items())),
         f"시작 상태를 옮겨 복구한 단계: {sum(1 for r in st.values() if r.get('recovered'))}개"]
    bad = [r for r in st.values() if not r["status"].startswith("통과")]
    retried = [r for r in st.values() if r["status"] == "통과(재시도)"]
    if bad or retried:
        L += ["", "| 덩어리 | 결과 | 메모 |", "|---|---|---|"] + [f"| {r['tag']} | {r['status']} | {' / '.join(r['notes'][-3:])} |" for r in bad + retried]
    return L


def perf_md(out):
    p = out / "perf.json"
    if not p.exists():
        return ["(perf.json 없음)"]
    d = json.loads(p.read_text(encoding="utf-8"))
    L = ["| 상황 | CPU % (평균/최대) | 끊김(xrun) | 띠 그리기 평균/최대 µs | 화면 보내기(blit) 평균/최대 µs | 띠 횟수/초 | 거울 프레임/초 | 띠가 바뀐 쌍 | 띠 변화량 평균 |",
         "|---|---|---|---|---|---|---|---|---|"]
    for k, r in d.items():
        c = r.get("cpu_samples") or [0]
        L.append(f"| {k} | {sum(c) / len(c):.1f} / {max(c)} | {r['xrun']} | {r['band_avg']} / {r['band_max']} | {r['blit_avg']} / {r['blit_max']} | {r['band_per_s']} | "
                 f"{r.get('mirror_frames_per_s', '-')} | {r.get('band_changed_pairs', '-')}/{r.get('band_pairs', '-')} | {r.get('band_change_mean', '-')} |")
    return L


def write_md(out, R, path):
    """실기기 결과 보고서(docs/device-report.md): 단계마다 통과/실패·잰 값, 그림 파일 위치, 기기 부하 줄"""
    stats = out / "device_stats.txt"
    L = ["# 실기기 체감 시험 보고서", "",
         "<!-- 자동 생성: `./verify.sh --device` (tools/device_run.py + tools/experience.py check --md). 직접 고치지 않는다 -->",
         f"검사 {len(R.rows)}개, 실패 {R.fails}개. 그림 파일(PNG)과 녹음(WAV)은 `{out}` 에 있다.", "",
         "## 기기 읽기(`fm1_remote log`: 오디오 부하·끊김·그리는 시간)", "", "```", stats.read_text(encoding="utf-8").strip() if stats.exists() else "(없음)", "```", "",
         "## 단계 진행(기기에서 읽은 상태)", ""] + steps_md(out) + ["", "## 실기기 수치(`--perf`)", ""] + perf_md(out) + ["", "## 실패", ""]
    bad = [r for r in R.rows if not r["ok"]]
    L += ["| 단계 | 검사 | 잰 값 |", "|---|---|---|"] + [f"| {r['tag']} | {r['check']} | {r['detail']} |" for r in bad] if bad else ["없음"]
    L += ["", "## 단계별 결과", "", "| 단계 | 검사 | 결과 | 잰 값 |", "|---|---|---|---|"]
    L += [f"| {r['tag']} | {r['check']} | {'통과' if r['ok'] else '**실패**'} | {r['detail']} |" for r in R.rows]
    Path(path).write_text("\n".join(L) + "\n", encoding="utf-8")
    print(f"보고서 {path}")


# ======================================================================== 표(문서) ===
def make_doc(units):
    rows = []
    for u in units:
        for st in u["steps"]:
            tag = tagof(u, st)
            vis = st["visual"]
            if st["type"] == "quiz":
                prop, more, label = QUIZ_PROP[tag]
                need = {"pitch": f"≥ {T['pitch_st']:g} 반음", "loud": f"≥ {T['loud_db']:g} dB", "length": f"≥ {T['length_x']:g} 배",
                        "bright": f"≥ {T['bright_x']:g} 배", "rise": f"≥ {T['rise_x']:g} 배", "sustain": f"≥ {T['sustain_db']:g} dB",
                        "hi_early": f"≥ {T['hi_x']:g} 배", "sub": f"≥ {T['sub_x']:g} 배", "brighten": f"≥ {T['brighten_x']:g} 배"}[prop]
                if prop == "loud":
                    same = "-"
                elif tag in SAME_EXEMPT:
                    same = "(크기 예외: " + SAME_EXEMPT[tag] + ")"
                else:
                    same = "크기 ±4 dB"
                rows.append((tag, "퀴즈", f"두 소리가 {label}만 분명히 다르다", "두 소리를 녹음해 정답 쪽과 반대 쪽의 성질을 잰다",
                             f"정답 쪽이 {'더' if more == 'more' else '덜'} 가짐 {need}; 나머지 성질 비슷함 {same}; 카드가 소리를 따라 켜짐"))
            elif st["type"] == "try":
                kinds = {g["kind"] for g in st["goal"]}
                if kinds <= {"key", "any", "keys"}:
                    rows.append((tag, "해 보기", "건반을 누르는 동안 소리가 나고 그림이 움직인다", "누르기 전·중의 화면 사진과 녹음",
                                 f"소리 있음; 그림: 전 조용, 중 움직임({vis})"))
                elif kinds <= {"btn", "enc", "master"} and st["id"] not in ("try_k1", "try_k234", "try_algo"):
                    rows.append((tag, "해 보기", "표시한 부품을 누르거나 돌리면 목표가 이뤄진다", "기기 그림에서 주황으로 칠한 점을 센다",
                                 "주황 점 ≥ 15; 누르거나 돌리면 solved=1(시험 스크립트가 확인)"))
                else:
                    rows.append((tag, "해 보기", "값을 바꾸면 소리와 그림이 문장대로 바뀐다", "바꾸기 전·후에 같은 시범(PLAY)을 녹음하고 화면 사진을 찍는다",
                                 f"소리: 크기 ±{T['snd_change_db']:g} dB / 밝기 x{T['snd_change_br']:g} / 높이 {T['snd_change_st']:g} 반음 / 모양 {T['snd_change_env']:g} dB / 띠 {T['snd_change_band']:g} dB 중 하나 이상; "
                                 f"그림 띠가 {T['pic_diff'] * 100:.1f} % 이상 바뀜"))
            else:
                if tag in SILENT_OK:
                    rows.append((tag, "설명", "소리가 나지 않는다는 것을 보여 준다", "PLAY 로 녹음", "소리 없음(" + SILENT_OK[tag] + ")"))
                elif st["demo"] or st["a"]:
                    what = "A→B 시범(두 번)" if st["a"] else "시범 음"
                    crit = f"소리 있음; 그림이 소리를 따라 움직임({vis})"
                    if st["a"]:
                        crit += "; A 와 B 의 소리·그림이 서로 다름"
                    if tag == "u01_loud":
                        crit += "; 큰 소리의 물결 폭 ≥ 작은 소리의 1.8 배"
                    if vis == "wave" and st["preset"] == "sine":
                        crit += f"; 물결 수 = 높이 x 12 ms (±{T['wave_cycles_tol']:g})"
                    if vis == "spectrum" and st["preset"] == "sine":
                        crit += "; 가장 높은 막대 = 소리 높이"
                    if vis == "harmonics" and st["preset"] == "sine":
                        crit += "; 1배 막대 하나뿐"
                    rows.append((tag, "설명", f"{what}을 들려주고 그림이 그것을 보여 준다", "PLAY 로 시범을 녹음하고 소리가 나는 동안 화면 사진을 찍는다",
                                 crit + "; 앞 쪽과 그림이 같지 않음"))
                else:
                    rows.append((tag, "설명", "그림이 글이 가리키는 것을 보여 준다", "화면 사진",
                                 "앞 쪽과 그림이 같지 않음" + ("; 기기 그림에 주황 표시" if vis == "panel" and st["hl"] else "")))
    out = ["# 단계별 체감 시험표", "",
           "<!-- 자동 생성: tools/experience.py doc. 직접 고치지 말고 기준은 tools/experience.py 의 THRESH·QUIZ_PROP 에서 바꾼다 -->",
           "학습자가 단계마다 보고 듣는 것을 **직접 재서** 확인한다(시뮬레이터 `./verify.sh`, 실기기 `./verify.sh --device`). 같은 스크립트를 두 곳에서 쓴다.", "",
           "## 기준값과 이유", "", "| 이름 | 값 | 이유 |", "|---|---|---|"]
    for k, (v, why) in THRESH.items():
        out.append(f"| {k} | {v} | {why} |")
    out += ["", "## 공통 검사", "",
            "- 해 보기: PLAY 는 그 단원 설명 쪽과 같은 음으로 지금 소리를 들려준다. 건반 목표가 아닌 해 보기는 값을 바꾸기 전·후에 같은 시범을 녹음해 잰다.",
            "- 자유 연주 노브 시험은 노브마다 알맞은 음색에서 잰다: " + ", ".join(f"{n}({'음색 이동 ' + str(sh) if sh else '현재 음색'})" for n, _, sh in FREE_PROBES) + ".",
            "- 그림은 **실제 출력 소리**에서 떠 그린다(고정 시간 창 12 ms). 소리가 없으면 평평한 선이고, 소리가 나면 움직인다.",
            "- 자유 연주의 소리 그림 쪽(SEL 을 세 번): 소리가 날 때 위 칸의 물결이 가로로 넓게 그려지고 아래 칸에 스펙트럼 막대가 서며, 끝나면 평평한 선·빈 칸이 된다(`free_scope`).",
            "- 자유 연주·소리 맞히기: 노브마다 건반을 누른 채 전·후를 녹음해 소리가 바뀌는지 잰다(`free_*`, `free_ch_*` 항목).",
            "- 설명 쪽끼리 연속한 두 쪽의 그림은 같지 않아야 한다(예외: " + "; ".join(f"{a}→{b}: {w}" for (a, b), w in SAME_PIC_OK.items()) + ").",
            "- 아래 안내 줄에 이름이 나온 버튼은 모두 실제로 쓰이는 버튼이어야 하고, 쓰지 않는 버튼을 누르면 안내가 뜬다(`tools/check_footers.py` 가 시험 스크립트 `m9_buttons.txt` 를 만든다).", 
            "- 상단 줄(D51, 시뮬레이터 `m13_status_{ko,en,ja}.txt` + 단위 시험 `power_test`·`text_test`): 오른쪽 위 배터리 %는 주입한 원시값(여러 값·충전 상태)에 따라 5 % 단위로 나오고(충전 번개·USB 플러그·못 읽음 `--%`), 15 % 이하는 빨강, 5 % 이하는 저장 권유가 5 초 뜬다. MASTER 를 문턱(약 2 %) 넘게 돌리면 \"볼륨 N%\" 팝업이 뜨고(값은 손잡이 끝에서 정확히 0·100), 마지막 움직임 1.2 초 뒤 사라진다. 작은 흔들림에는 안 뜬다. 세 언어 모두 글자가 칸을 넘치지 않는다. 실기기는 아직 못 했다(`docs/device-report.md` 8절의 순서).", "",
            "## 단계별 표", "", "| 단계 | 종류 | 약속 | 측정 | 기준 |", "|---|---|---|---|---|"]
    for r in rows:
        out.append("| " + " | ".join(c.replace("|", "/") for c in r) + " |")
    return "\n".join(out) + "\n"


def main():
    cmd = sys.argv[1] if len(sys.argv) > 1 else ""
    units = json.loads((ROOT / "app/gen/lessons.json").read_text(encoding="utf-8"))
    if cmd == "gen":
        out = Path(sys.argv[2])
        lang = sys.argv[3] if len(sys.argv) > 3 else "ko"
        out.mkdir(parents=True, exist_ok=True)
        L, P = build(units, lang)
        (out / f"exp_{lang}.txt").write_text("\n".join(L) + "\n", encoding="utf-8")
        (out / "plan.json").write_text(json.dumps(P, ensure_ascii=False, indent=1), encoding="utf-8")
        print(f"experience: 단계 {len(P)}개 -> {out}/exp_{lang}.txt")
    elif cmd == "check":
        md = sys.argv[sys.argv.index("--md") + 1] if "--md" in sys.argv else None
        sys.exit(1 if check_all(sys.argv[2], md) else 0)
    elif cmd == "doc":
        text = make_doc(units)
        if "--check" in sys.argv:
            if not DOC.exists() or DOC.read_text(encoding="utf-8") != text:
                print("docs/experience-checks.md 가 오래됐다: python tools/experience.py doc")
                sys.exit(1)
            print("체감 시험표: 최신")
        else:
            DOC.write_text(text, encoding="utf-8")
            print(f"{DOC} ({text.count(chr(10))}줄)")
    else:
        print(__doc__)
        sys.exit(2)


if __name__ == "__main__":
    main()
