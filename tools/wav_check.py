# SPDX-License-Identifier: MPL-2.0
"""시뮬레이터가 남긴 WAV 를 재서 연주 보조·그루브박스 기능을 확인한다(numpy 필요: .venv/bin/python).
  wav_check.py play DIR      tests/sim/m11_play.txt 가 남긴 파일: 옮기기·음계 고정·세기 곡선·화음·홀드·아르페지오
  wav_check.py groove DIR    tests/sim/m12_groove.txt 가 남긴 파일: 박자 오차·스윙·뮤트/솔로·예제 14개
  wav_check.py levels DIR    tests/sim/m16_levels.txt 가 남긴 파일: MASTER 끝 예제 14곡 깨짐·세기, 화음 얹기
  wav_check.py gtut DIR      gtut_<언어>.txt 가 남긴 파일: 따라 하기 단계마다 소리가 문장대로 바뀌는지(킥만 → 스네어 → 하이햇 → 베이스)
각 항목은 "ok/실패 이름: 잰 값" 한 줄로 찍고, 하나라도 실패하면 종료 코드 1."""
import sys
import wave
from pathlib import Path

import numpy as np

FAILS = []


def check(name, ok, detail):
    print(f"{'ok' if ok else '실패'} {name}: {detail}")
    if not ok:
        FAILS.append(name)


def load(path):
    with wave.open(str(path), "rb") as w:
        ch, sw, rate, n = w.getnchannels(), w.getsampwidth(), w.getframerate(), w.getnframes()
        raw = w.readframes(n)
    if sw == 3:
        b = np.frombuffer(raw, dtype=np.uint8).reshape(-1, 3).astype(np.int32)
        v = b[:, 0] | (b[:, 1] << 8) | (b[:, 2] << 16)
        v = np.where(v >= 1 << 23, v - (1 << 24), v).astype(np.float64) / (1 << 23)
    elif sw == 2:
        v = np.frombuffer(raw, dtype="<i2").astype(np.float64) / 32768
    else:
        raise SystemExit(f"{path}: {sw * 8}비트는 지원하지 않는다")
    return v.reshape(-1, ch).mean(axis=1), rate


def spectrum(x, rate, t0, t1):
    seg = x[int(t0 * rate):int(t1 * rate)]
    n = 1 << int(np.ceil(np.log2(max(len(seg), 1024)) + 2))
    s = np.abs(np.fft.rfft(seg * np.hanning(len(seg)), n))
    return np.fft.rfftfreq(n, 1 / rate), s


def dom_freq(x, rate, t0, t1):
    f, s = spectrum(x, rate, t0, t1)
    i = int(np.argmax(s))
    if 0 < i < len(s) - 1:                                   # 포물선 보간
        a, b, c = np.log(s[i - 1] + 1e-12), np.log(s[i] + 1e-12), np.log(s[i + 1] + 1e-12)
        d = 0.5 * (a - c) / (a - 2 * b + c)
        return float((i + d) * (f[1] - f[0]))
    return float(f[i])


def peaks(x, rate, t0, t1, floor_db=-26):
    """봉우리(국소 최대) 주파수들: 가장 센 것보다 floor_db 이상인 것"""
    f, s = spectrum(x, rate, t0, t1)
    m = s.max()
    out = []
    for i in range(2, len(s) - 2):
        if s[i] > s[i - 1] and s[i] >= s[i + 1] and s[i] > s[i - 2] and s[i] >= s[i + 2] and 20 * np.log10(s[i] / m) > floor_db:
            a, b, c = np.log(s[i - 1] + 1e-12), np.log(s[i] + 1e-12), np.log(s[i + 1] + 1e-12)
            out.append(float((i + 0.5 * (a - c) / (a - 2 * b + c)) * (f[1] - f[0])))
    return out


def env(x, rate, win=0.002):
    n = int(win * rate)
    k = len(x) // n
    return np.sqrt((x[:k * n].reshape(k, n) ** 2).mean(axis=1)), n / rate       # (창 길이는 표본 수로 정수라 실제 길이로 돌려준다)


def onsets(x, rate, hi=0.25, lo=0.06, win=0.002):
    """시작점(초): 포락선이 최대의 lo 아래에 있다가 hi 위로 올라가는 자리. 앞쪽 가장자리를 찾아 되짚는다"""
    e, w = env(x, rate, win)
    mx = e.max()
    out, armed = [], True
    for i, v in enumerate(e):
        if armed and v > hi * mx:
            j = i
            while j > 0 and e[j - 1] > 0.5 * lo * mx:
                j -= 1
            out.append(j * w)
            armed = False
        elif v < lo * mx:
            armed = True
    return out


def rms_db(x, rate, t0, t1):
    seg = x[int(t0 * rate):int(t1 * rate)]
    return 20 * np.log10(np.sqrt((seg ** 2).mean()) + 1e-9)


def near(a, b, pct):
    return abs(a - b) / b * 100 <= pct


def midi_hz(n):
    return 440.0 * 2 ** ((n - 69) / 12)


def check_play(d):
    x, r = load(d / "trans.wav")
    f = dom_freq(x, r, 0.2, 0.8)
    check("옮기기 +7", near(f, midi_hz(76), 0.3), f"{f:.1f} Hz (기대 {midi_hz(76):.1f})")
    x, r = load(d / "scale.wav")
    f = dom_freq(x, r, 0.2, 0.8)
    check("음계 고정: C# 은 C 로", near(f, midi_hz(60), 0.3), f"{f:.1f} Hz (기대 {midi_hz(60):.1f})")
    lo, r = load(d / "vn_lo.wav"); hi, _ = load(d / "vn_hi.wav")
    ratio_n = np.abs(hi).max() / max(np.abs(lo).max(), 1e-9)
    check("세기 곡선 보통: 세게 누르면 훨씬 크다", ratio_n > 1.8, f"세게/약하게 = {ratio_n:.2f}")
    lo, _ = load(d / "vf_lo.wav"); hi, _ = load(d / "vf_hi.wav")
    ratio_f = np.abs(hi).max() / max(np.abs(lo).max(), 1e-9)
    check("세기 곡선 고정: 세기가 같다", 0.92 <= ratio_f <= 1.08, f"세게/약하게 = {ratio_f:.3f}")
    hd, _ = load(d / "vh_hi.wav"); sf, _ = load(d / "vs_hi.wav")
    check("세기 곡선 세게/부드럽게: 같은 세기로 눌러도 부드럽게가 더 크다", np.abs(sf).max() > 1.4 * np.abs(hd).max(),
          f"부드럽게 {np.abs(sf).max():.3f} / 세게 {np.abs(hd).max():.3f}")
    x, r = load(d / "chord.wav")
    p = peaks(x, r, 0.3, 1.0)
    want = [midi_hz(69), midi_hz(73), midi_hz(76)]
    got = [min(p, key=lambda q: abs(q - w)) if p else 0 for w in want]
    check("한 손가락 화음(장3화음): 세 음이 모두 있다", all(near(g, w, 0.5) for g, w in zip(got, want)),
          "봉우리 " + ", ".join(f"{q:.0f}" for q in p[:6]) + " Hz (기대 440, 554, 659)")
    x, r = load(d / "hold_on.wav")
    on_db = rms_db(x, r, 0.4, 0.9)
    x2, r = load(d / "hold_off.wav")
    off_db = rms_db(x2, r, 0.5, 1.0)
    check("홀드: 건반을 뗀 뒤에도 소리가 이어진다", on_db > -45 and on_db - off_db > 25, f"뗀 뒤 {on_db:.1f} dB, 홀드를 푼 뒤 {off_db:.1f} dB")
    b, r = load(d / "ub_before.wav"); a, _ = load(d / "ub_after.wav")
    fa, sa = spectrum(a, r, 0.1, 0.6); _, sb = spectrum(b, r, 0.1, 0.6)
    cos = float((sa * sb).sum() / (np.linalg.norm(sa) * np.linalg.norm(sb)))
    drms = abs(rms_db(a, r, 0.1, 0.6) - rms_db(b, r, 0.1, 0.6))
    check("사용자 칸 저장: 저장한 음색이 저장 전과 같은 소리", cos > 0.995 and drms < 0.5 and rms_db(a, r, 0.1, 0.6) > -50, f"스펙트럼 유사도 {cos:.4f}, 크기 차이 {drms:.2f} dB")
    # 아르페지오
    notes = [65, 69, 72]                                   # F4 A4 C5
    base = [midi_hz(n) for n in notes]
    for name, seq_f, period in (("up", [0, 1, 2, 0, 1, 2], 0.125), ("down", [2, 1, 0, 2, 1, 0], 0.125),
                                ("updown", [0, 1, 2, 1, 0, 1], 0.125), ("fast", [0, 1, 2, 0, 1, 2], 1 / 16)):
        x, r = load(d / f"arp_{name}.wav")
        on = onsets(x, r)
        gaps = np.diff(on[1:]) if len(on) > 2 else np.array([0.0])
        gm = float(np.median(gaps))
        fr = [dom_freq(x, r, t + 0.012, t + min(0.05, period * 0.55)) for t in on[:6]]
        idx = [int(np.argmin([abs(q - b) for b in base])) for q in fr]
        ok_seq = all(near(q, base[i], 1.5) for q, i in zip(fr, idx))
        # 음 순서: 시작 위치는 상관없이 순환 순서가 맞아야 한다
        cyc = seq_f
        starts = [s for s in range(len(cyc) - 3) if cyc[s:s + len(idx[:4])] == idx[:4]] if len(idx) >= 4 else []
        check(f"아르페지오 {name}: 간격 {period * 1000:.1f} ms", abs(gm - period) <= 0.004 and len(on) >= 8, f"시작점 {len(on)}개, 중앙 간격 {gm * 1000:.1f} ms")
        check(f"아르페지오 {name}: 음 순서", ok_seq and bool(starts), "순서 " + str(idx[:6]) + " 주파수 " + ", ".join(f"{q:.0f}" for q in fr))
    x, r = load(d / "arp_rand.wav")
    on = onsets(x, r)
    fr = [dom_freq(x, r, t + 0.012, t + 0.06) for t in on[:16]]
    idx = [int(np.argmin([abs(q - b) for b in base])) for q in fr]
    asc = all(idx[i + 1] == (idx[i] + 1) % 3 for i in range(len(idx) - 1))
    check("아르페지오 무작위: 세 음이 다 나오고 오르는 순서가 아니다", len(set(idx)) == 3 and not asc, f"순서 {idx}")
    x, r = load(d / "arp_oct2.wav")
    on = onsets(x, r)
    fr = [dom_freq(x, r, t + 0.012, t + 0.06) for t in on[:8]]
    want = [midi_hz(n) for n in (65, 69, 72, 77, 81, 84)]
    got_hi = [q for q in fr if q > midi_hz(75)]
    check("아르페지오 범위 2옥타브: 한 옥타브 위 음이 나온다", bool(got_hi) and all(min(abs(q - w) / w for w in want) < 0.015 for q in fr),
          "주파수 " + ", ".join(f"{q:.0f}" for q in fr))


def check_groove(d):
    S = 60.0 / 120 / 4
    x, r = load(d / "g_timing.wav")
    on = onsets(x, r, hi=0.2, lo=0.05, win=0.001)
    t0 = on[0]
    errs = [abs((t - t0) - i * S) * 1000 for i, t in enumerate(on[:24])]
    check("그루브박스 박자: 120 BPM 16분음표", len(on) >= 24 and max(errs) <= 2.0, f"시작점 {len(on)}개, 최대 오차 {max(errs):.2f} ms")
    x, r = load(d / "g_swing.wav")
    on = onsets(x, r, hi=0.2, lo=0.05, win=0.001)
    ratios = [(on[k + 1] - on[k]) / (on[k + 2] - on[k]) * 100 for k in range(0, min(len(on) - 2, 12), 2)]
    check("그루브박스 스윙 66%", len(on) >= 12 and all(abs(q - 66) <= 2 for q in ratios), "쌍 비율 " + ", ".join(f"{q:.1f}" for q in ratios[:6]))
    for name in ("g_all", "g_mute_bass", "g_solo_drum"):
        pass
    a, r = load(d / "g_all.wav")
    m, _ = load(d / "g_mute_bass.wav")
    s, _ = load(d / "g_solo_drum.wav")
    def band(x, lo_hz, hi_hz):
        f, sp = spectrum(x, r, 0.5, 3.0)
        return float(np.sqrt((sp[(f >= lo_hz) & (f < hi_hz)] ** 2).sum()))
    ab, mb = band(a, 30, 120), band(m, 30, 120)
    check("뮤트: 베이스를 끄면 저음 에너지가 크게 준다", mb < 0.5 * ab, f"저음 {ab:.0f} → {mb:.0f}")
    sb = band(s, 30, 120)
    check("솔로: 드럼만 남기면 베이스 음 에너지가 거의 없다", sb < 0.5 * ab and rms_db(s, r, 0.5, 3.0) > -50, f"저음 {sb:.0f}, 전체 {rms_db(s, r, 0.5, 3.0):.1f} dB")
    x, r = load(d / "g_ext.wav")
    on = onsets(x, r, hi=0.2, lo=0.05, win=0.001)
    gaps = np.diff(on) * 1000
    mean = (on[-1] - on[0]) * 1000 / (len(on) - 1)
    check("MIDI 클록 받기: 6틱(126 ms)마다 한 칸(평균 오차 0.5 ms, 한 칸씩은 블록 하나 2.9 ms 안)", len(on) >= 14 and abs(mean - 126) <= 0.5 and float(np.abs(gaps - 126).max()) <= 3.0,
          f"시작점 {len(on)}개, 평균 간격 {mean:.2f} ms, 최대 벗어남 {float(np.abs(gaps - 126).max()):.1f} ms")
    for i in range(1, 15):
        p = d / f"ex{i:02d}.wav"
        x, r = load(p)
        pk = float(np.abs(x).max())
        db = rms_db(x, r, 0.5, 3.5)
        on = onsets(x, r, hi=0.3, lo=0.08)
        check(f"예제 {i:02d} 소리", 0.05 < pk < 0.98 and db > -42 and len(on) >= 6, f"최대 {pk:.2f}, RMS {db:.1f} dB, 시작점 {len(on)}개")


def gap_stats(x, rate):
    """100 ms 안의 겹친 검출을 합친 시작점 사이의 간격(ms) 중앙값과 시작점 수"""
    on = []
    for t in onsets(x, rate, hi=0.12, lo=0.03, win=0.002):
        if not on or t - on[-1] > 0.1:
            on.append(t)
    return (float(np.median(np.diff(on))) * 1000 if len(on) > 1 else 0.0), len(on)


def check_gtut(d):
    S = 60.0 / 110 / 4 * 1000                                  # 110 BPM 의 16분음표(ms)
    band = {}
    for name, step, per in (("gt_kick", "킥 2개(1박·3박)", 8 * S), ("gt_snare", "스네어 추가(2박·4박마다)", 4 * S), ("gt_hat", "하이햇 추가(박 사이마다)", 2 * S)):
        x, r = load(d / f"{name}.wav")
        gap, n = gap_stats(x, r)
        f, sp = spectrum(x, r, 0.2, 4.2)
        band[name] = (float(np.sqrt((sp[(f >= 50) & (f < 90)] ** 2).sum())), float(np.sqrt((sp[(f >= 5000) & (f < 12000)] ** 2).sum())))
        check(f"따라 하기 소리 {step}: 시작점 간격 {per:.0f} ms", n >= 4 and abs(gap - per) / per <= 0.04 and rms_db(x, r, 0.2, 4.2) > -50, f"중앙값 {gap:.0f} ms, 시작점 {n}개, RMS {rms_db(x, r, 0.2, 4.2):.1f} dB")
    x, r = load(d / "gt_bass.wav")
    f, sp = spectrum(x, r, 0.2, 4.2)
    band["gt_bass"] = (float(np.sqrt((sp[(f >= 50) & (f < 90)] ** 2).sum())), float(np.sqrt((sp[(f >= 5000) & (f < 12000)] ** 2).sum())))
    check("따라 하기 소리: 스네어를 더하면 고음(5 kHz 이상)이 4배 이상", band["gt_snare"][1] >= 4 * band["gt_kick"][1], f"{band['gt_kick'][1]:.0f} → {band['gt_snare'][1]:.0f}")
    check("따라 하기 소리: 하이햇을 더하면 고음이 1.5배 이상", band["gt_hat"][1] >= 1.5 * band["gt_snare"][1], f"{band['gt_snare'][1]:.0f} → {band['gt_hat'][1]:.0f}")
    check("따라 하기 소리: 베이스를 더하면 저음(50~90 Hz)이 10 % 이상", band["gt_bass"][0] >= 1.10 * band["gt_hat"][0], f"{band['gt_hat'][0]:.0f} → {band['gt_bass'][0]:.0f}")


def limiter_err(x):
    """부드러운 한도기(0.8 부터, app/audio.c)가 깎은 만큼의 에너지 / 전체 에너지(dB). 한도기 식을 거꾸로 풀어 깎이기 전 값을 되짚는다"""
    y = np.clip(np.abs(x), 0, 1)
    m = y > 0.8
    pre = 0.8 + (1 - np.sqrt(np.clip(1 - (y[m] - 0.8) / 0.2, 0, 1))) * 0.4
    return float(10 * np.log10(((pre - y[m]) ** 2).sum() / (x ** 2).sum() + 1e-12))


def check_levels(d):
    """M4(D57): MASTER 끝(4096)에서 예제 14곡이 깨지지 않고 서로 ±3 dB 안이며, 예제 위에 건반 화음을 얹어도 한도기가 소리를 찌그러뜨리지 않는다"""
    db, pk = [], []
    for i in range(1, 15):
        x, r = load(d / f"ex{i:02d}.wav")
        db.append(rms_db(x, r, 0.5, 3.5))
        pk.append(float(np.abs(x).max()))
        e = limiter_err(x)
        check(f"예제 {i:02d} 깨지지 않음(MASTER 끝)", pk[-1] < 0.98 and e < -50, f"최대 {pk[-1]:.3f}, 한도기가 깎은 몫 {e:.0f} dB, RMS {db[-1]:.1f} dB")
    med = float(np.median(db))
    check("예제 14곡의 세기가 서로 ±3 dB 안", max(abs(v - med) for v in db) <= 3.0, f"중앙값 {med:.1f} dB, 벗어남 {min(db) - med:+.1f} ~ {max(db) - med:+.1f} dB")
    check("예제 14곡의 세기(MASTER 끝, RMS 중앙값) -17.5 dB 이상", med >= -17.5, f"{med:.1f} dB")
    for n in (1, 7, 14):
        x, r = load(d / f"ch{n:02d}c.wav")
        e = limiter_err(x)
        check(f"예제 {n:02d} 위에 코드 트랙 건반 3개(세기 127): 한도기로 찌그러지지 않음", float(np.abs(x).max()) < 0.98 and e < -50, f"최대 {float(np.abs(x).max()):.3f}, 한도기가 깎은 몫 {e:.0f} dB")


if __name__ == "__main__":
    kind, d = sys.argv[1], Path(sys.argv[2])
    {"play": check_play, "groove": check_groove, "gtut": check_gtut, "levels": check_levels}[kind](d)
    if FAILS:
        print(f"실패 {len(FAILS)}개: {', '.join(FAILS)}")
        sys.exit(1)
    print("모두 통과")
