"""Analyse a gs-power.sh log (state t_ms uV idle_jiffies per sample).

usage: python3 -I gs-power-analyze.py pw.log [R_ohm]

Segments are runs of the same state label. For every S (stream on) segment the voltage and the idle-jiffy rate are compared with
the mean of the Z (stream off) segments around it, after the first SETTLE seconds of each segment. The supply current step is
dV / R, R = the battery resistance (default 0.175 ohm, from the charge-toggle calibration in docs/dac-full-potential.md; the
C segments of the same log give R again for an assumed 470 mA charge current, +-10%). CPU: /proc/stat idle jiffies (HZ = 100,
four cores) -> percent of one core.
"""
import statistics
import sys

SETTLE = 5.0
HZ = 100


def load(path):
    """BusyBox date has no %N: the time field is "<seconds>%N". Seconds are only good to 1 s, so the sample times are rebuilt as
    index * (mean spacing over the whole log), which is accurate to a fraction of a percent."""
    raw = []
    for line in open(path):
        p = line.split()
        if len(p) == 4 and p[1][:10].isdigit() and p[2].isdigit() and p[3].isdigit():
            raw.append((p[0], int(p[1][:10]), int(p[2]), int(p[3])))
    dt = (raw[-1][1] - raw[0][1]) / (len(raw) - 1)
    print(f"{len(raw)} samples, mean spacing {dt:.3f} s")
    return [(st, i * dt, uv, idle) for i, (st, _, uv, idle) in enumerate(raw)]


def segments(rows):
    segs, cur = [], None
    for st, t, uv, idle in rows:
        if cur is None or cur["st"] != st:
            cur = {"st": st, "t0": t, "pts": []}
            segs.append(cur)
        cur["pts"].append((t, uv, idle))
    return segs


def stats(seg):
    pts = [p for p in seg["pts"] if p[0] - seg["t0"] >= SETTLE]
    if len(pts) < 5:
        return None
    mv = statistics.mean(p[1] for p in pts)
    dt = pts[-1][0] - pts[0][0]
    idle_rate = (pts[-1][2] - pts[0][2]) / dt if dt > 0 else 0.0
    return mv, idle_rate, statistics.pstdev(p[1] for p in pts)


def main():
    rows = load(sys.argv[1])
    r_ohm = float(sys.argv[2]) if len(sys.argv) > 2 else 0.175
    segs = segments(rows)
    zs = {i: stats(s) for i, s in enumerate(segs) if s["st"] == "Z"}
    steps, cpus = [], []
    for i, s in enumerate(segs):
        if s["st"] != "S":
            continue
        st = stats(s)
        nb = [zs[j] for j in (i - 1, i + 1) if j in zs and zs[j]]
        if not st or not nb:
            continue
        v0 = statistics.mean(n[0] for n in nb)
        i0 = statistics.mean(n[1] for n in nb)
        dv = (st[0] - v0) / 1e3  # mV
        dcpu = (i0 - st[1]) / HZ * 100  # idle jiffies lost = percent of one core
        steps.append(dv)
        cpus.append(dcpu)
        print(f"S#{len(steps)}: step {dv:+.2f} mV  -> {-dv / r_ohm:5.1f} mA   extra CPU {dcpu:5.1f}% of one core")
    if steps:
        m = statistics.mean(steps)
        sd = statistics.pstdev(steps) if len(steps) > 1 else 0.0
        print(f"stream on vs off: {m:+.2f} mV (sd {sd:.2f}, n={len(steps)}) -> {-m / r_ohm:.1f} mA at R={r_ohm} ohm; "
              f"extra CPU {statistics.mean(cpus):.1f}% of one core")
    cs = [stats(s) for s in segs if s["st"] == "C"]
    cz = [stats(s) for s in segs if s["st"] == "Z"]
    if cs and cz and cs[0] and cz[-1]:
        dv = (statistics.mean(c[0] for c in cs if c) - statistics.mean(z[0] for z in cz if z)) / 1e3
        print(f"charge toggle: {dv:+.1f} mV for ~470 mA -> R about {abs(dv) / 470:.3f} ohm (the +-10% charge-current uncertainty applies)")


main()
