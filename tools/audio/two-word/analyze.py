"""Mic analysis for the two-word tests: aligns the device's MARK lines to the recording with the SYNC (or T2START) tone
onset, then reports per section the 1 kHz tone level (Welch, 0.5 s segments, +-8 Hz), the local floor beside it
(1.1-1.4 kHz and 0.6-0.9 kHz), the strongest peak 300-3000 Hz, and the broadband level. Mic and room limited:
compare sections with each other, not as absolute numbers.

usage: python analyze.py <recording.wav> <device log>
"""
import re
import sys
import wave

import numpy as np


def load(path):
    w = wave.open(path, "rb")
    sr = w.getframerate()
    x = np.frombuffer(w.readframes(w.getnframes()), dtype=np.int16).astype(float) / 32768
    if w.getnchannels() > 1:
        x = x.reshape(-1, w.getnchannels()).mean(axis=1)
    return x, sr


def welch(seg, sr, n):
    win = np.hanning(n)
    ps = [np.abs(np.fft.rfft(seg[s : s + n] * win)) ** 2 for s in range(0, len(seg) - n + 1, n // 2)]
    return np.fft.rfftfreq(n, 1 / sr), np.mean(ps, axis=0)


def db(v):
    return 10 * np.log10(v + 1e-20)


def section_stats(x, sr, t0, t1):
    seg = x[int(t0 * sr) : int(t1 * sr)]
    n = sr // 2
    if len(seg) < n:
        return None
    f, p = welch(seg, sr, n)
    tone = p[(f > 992) & (f < 1008)].sum()
    side = np.concatenate([p[(f > 1100) & (f < 1400)], p[(f > 600) & (f < 900)]])
    floor = side.mean() * ((f > 992) & (f < 1008)).sum()
    sel = (f > 300) & (f < 3000)
    k = np.argmax(np.where(sel, p, 0))
    broad = p[(f > 100) & (f < 8000)].sum()
    return db(tone), db(floor), f[k], db(p[k]), db(broad)


def onset(x, sr, after):
    n = sr // 10
    f = np.fft.rfftfreq(n, 1 / sr)
    band = (f > 950) & (f < 1050)
    lv = []
    for s in range(0, len(x) - n, n):
        lv.append(db((np.abs(np.fft.rfft(x[s : s + n] * np.hanning(n))) ** 2)[band].sum()))
    lv = np.array(lv)
    start = int(after * 10)
    floor = np.median(lv[: max(start, 20)])
    for i in range(start, len(lv)):
        if lv[i] > floor + 25:
            return i / 10, floor
    return None, floor


def main():
    x, sr = load(sys.argv[1])
    marks = []
    for line in open(sys.argv[2]):
        m = re.match(r"MARK (\S+) (\S+)(.*)", line)
        if m:
            marks.append((float(m.group(1)), m.group(2), m.group(3).strip()))
    groups, cur = [], []
    for mk in marks:
        if mk[1] in ("SYNC", "T2START") and cur:
            groups.append(cur)
            cur = []
        cur.append(mk)
    groups.append(cur)
    search_from = 0.0
    for g in groups:
        t_on, fl = onset(x, sr, search_from)
        if t_on is None:
            print("no onset found for", g[0][1])
            continue
        off = t_on - g[0][0]
        print(f"== group {g[0][1]}: onset {t_on:.1f} s in the recording (100 ms band floor {fl:.1f} dB)")
        print(f"{'sect':<8}{'rec t':>8}{'tone dB':>9}{'floor':>8}{'tone-fl':>9}{'peak Hz':>9}{'peak dB':>9}{'broad':>8}  label")
        rows = {}
        for (t, name, label), nxt in zip(g, g[1:] + [None]):
            # the run scripts reconfigure the DAC about 0.8 s before the next MARK: stop the window 1.1 s before it
            a = t + off + 0.4
            b = (nxt[0] + off - 1.1) if nxt else a + 3
            st = section_stats(x, sr, a, b)
            if st is None:
                continue
            rows[name] = st
            print(f"{name:<8}{a:8.1f}{st[0]:9.1f}{st[1]:8.1f}{st[0] - st[1]:9.1f}{st[2]:9.1f}{st[3]:9.1f}{st[4]:8.1f}  {label}")
        for hi, lo in (("C", "D"), ("E", "F")):
            if hi in rows and lo in rows:
                print(f"step {hi}-{lo} (expected 48.2 dB if the second word lands as the low bits): {rows[hi][0] - rows[lo][0]:.1f} dB")
        search_from = (g[-1][0] + off) + 1


if __name__ == "__main__":
    main()
