"""A/B of the GPIO-DMA stream against the normal AFE path, same session, Mac microphone, speaker route.

  A: y2_gstream, S0 (L 1000 Hz -6 dBFS 24-bit, R 1500 Hz -40 dBFS) at the aligned phase, DAC 24-bit 48-BCLK frames
  B: aplay through the AFE (driver's own DAC setup), 48 kHz S16, the same tones, same DAC volume
Bands (dB relative to the 1 kHz tone): harmonics 2-5 kHz, non-tone noise 200-900 Hz, 1.1-3 kHz, 3-8 kHz (harmonic bins
excluded), and the band 1000 +- 8..20 Hz where the 12.4 Hz restarts of the DMA stream would put sidebands.

usage: [GS=y2_gstreamN] [SRCLEN=frames] [TGEN=1] [EXTRA='norefill buf_words'] python gsquality.py <label> [N] [VOL] [PHASE]
"""
import os
import subprocess
import sys
import time
import wave

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from gslive import FS, LOG, Recorder, log, ssh  # noqa: E402

GSN = os.environ.get("GS", "y2_gstream4")
SRCLEN = os.environ.get("SRCLEN", "")
EXTRA = os.environ.get("EXTRA", "")
SP = os.environ.get("GS_SP", os.path.join(os.path.dirname(os.path.abspath(__file__)), "out"))
os.makedirs(os.path.join(SP, "rec"), exist_ok=True)
TGEN = os.environ.get("TGEN", "")


def bands(x, a, b):
    seg = x[int(a * FS) : int(b * FS)]
    n = 1 << int(np.floor(np.log2(len(seg))))
    seg = seg[:n]
    p = np.abs(np.fft.rfft(seg * np.hanning(n))) ** 2
    f = np.fft.rfftfreq(n, 1 / FS)
    pk = f[np.argmax(np.where((f > 900) & (f < 1100), p, 0))]
    tone = p[np.abs(f - pk) < 3].sum()
    # envelope of the tone in 1 ms steps: fraction of time more than 6 dB below the median (dropouts)
    tt = np.arange(len(seg)) / FS
    k = FS // 1000
    env = np.abs(np.convolve(seg * np.exp(-2j * np.pi * pk * tt), np.ones(k) / k, "valid"))[::k]
    e = 20 * np.log10(env + 1e-9)
    harm = np.zeros_like(f, bool)
    for k in range(1, 9):
        harm |= np.abs(f - k * pk) < 6
    out = {"tone_db": 10 * np.log10(tone), "pitch": pk}
    out["harm2-5"] = 10 * np.log10(sum(p[np.abs(f - k * pk) < 6].sum() for k in range(2, 6)) / tone)
    for lo, hi in ((200, 900), (1100, 3000), (3000, 8000)):
        m = (f > lo) & (f < hi) & ~harm
        out[f"{lo}-{hi}"] = 10 * np.log10(p[m].sum() / tone)
    sb = (np.abs(f - pk) > 8) & (np.abs(f - pk) < 20)
    out["sidebands"] = 10 * np.log10(p[sb].sum() / tone)
    out["dropout%"] = 100 * np.mean(e < np.median(e) - 6)
    return out


def main():
    label = sys.argv[1]
    n = int(sys.argv[2]) if len(sys.argv) > 2 else 33766
    vol = sys.argv[3] if len(sys.argv) > 3 else "165"
    phase = sys.argv[4] if len(sys.argv) > 4 else "-1"
    t = np.arange(FS * 8)
    ref = np.stack([np.sin(2 * np.pi * 1000 * t / FS) * 10 ** (-6 / 20),
                    np.sin(2 * np.pi * 1500 * t / FS) * 10 ** (-40 / 20)], axis=1)
    (np.rint(ref * 32767).astype("<i2")).tofile(os.path.join(SP, "afe-ref.raw"))
    subprocess.run(["scp", "-q", "-i", os.path.expanduser("~/.ssh/y2linux_ed25519"), os.path.join(SP, "afe-ref.raw"),
                    "root@10.42.0.1:/tmp/"], check=True)
    rec = Recorder()
    rec.start()
    time.sleep(1.0)
    marks = []
    try:
        out = ssh(f"DCM={os.environ.get('DCM', '7')} WCYC={os.environ.get('WCYC', '8')} TGEN={TGEN} GS={GSN} SRCLEN={SRCLEN} EXTRA='{EXTRA}' VOL={vol} N={n} PHASE={phase} sh /tmp/gs-setup.sh")
        if "started:" not in out:
            return
        a = rec.now() + 1.0
        time.sleep(7.0)
        marks.append(("A", a, a + 5.5))
        ssh(f"echo stat > /sys/kernel/debug/{GSN}/cmd; head -1 /sys/kernel/debug/{GSN}/out; sh /tmp/tw.sh st")
    finally:
        ssh(f"GS={GSN} sh /tmp/gs-stop.sh", timeout=90)
    try:
        ssh(f"amixer -c Y2Audio cset numid=2 {vol},{vol} >/dev/null; amixer -c Y2Audio cset numid=14 on >/dev/null; "
            "setsid sh -c 'aplay -q -D hw:Y2Audio,0 -f S16_LE -r 48000 -c 2 -t raw /tmp/afe-ref.raw' "
            "</dev/null >/dev/null 2>&1 &")
        a = rec.now() + 1.2
        time.sleep(7.2)
        marks.append(("B", a, a + 5.5))
    finally:
        ssh(". /tmp/gs.state; sleep 1; amixer -c Y2Audio cset numid=2 $vol0 >/dev/null; "
            "amixer -c Y2Audio cset numid=14 $spk0 >/dev/null; pidof aplay || echo aplay-ended")
        time.sleep(0.5)
        rec.stop()
    x = rec.array()
    keys = ["tone_db", "pitch", "harm2-5", "200-900", "1100-3000", "3000-8000", "sidebands", "dropout%"]
    print("\npath " + " ".join(f"{k:>10s}" for k in keys))
    for name, a, b in marks:
        r = bands(x, a, b)
        print(f"{name:4s} " + " ".join(f"{r[k]:10.2f}" for k in keys))
        log(f"{name} " + " ".join(f"{k}={r[k]:.2f}" for k in keys))
    print("A = GPIO-DMA 24-bit 48-BCLK stream; B = AFE 48 kHz S16 (driver setup)")
    with wave.open(os.path.join(SP, "rec", f"{label}.wav"), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(FS)
        w.writeframes((np.clip(x, -1, 1 - 1 / 32768) * 32768).astype(np.int16).tobytes())
    with open(os.path.join(HERE, "results", f"{label}-log.txt"), "w") as f:
        f.write("\n".join(LOG + [f"MARK {m[0]} {m[1]:.3f} {m[2]:.3f}" for m in marks]) + "\n")


if __name__ == "__main__":
    main()
