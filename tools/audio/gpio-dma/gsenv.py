"""Envelope timeline of a GPIO-DMA stream (1 kHz tone S0 from the module's pcm): level in 2 ms steps over 0.6 s, plus the
dominant period of the level pattern. usage: GS=y2_gstream9 EXTRA='0 65472 0 0' python gsenv.py <label> [PHASE]"""
import os
import sys
import time
import wave

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from gslive import FS, Recorder, ssh  # noqa: E402

SP = os.environ.get("GS_SP", os.path.join(os.path.dirname(os.path.abspath(__file__)), "out"))
GSN = os.environ.get("GS", "y2_gstream9")


def main():
    label = sys.argv[1]
    phase = sys.argv[2] if len(sys.argv) > 2 else "-1"
    rec = Recorder()
    rec.start()
    time.sleep(1.0)
    try:
        out = ssh(f"GS={GSN} BUSY={os.environ.get('BUSY', '0')} SRCLEN=33766 EXTRA='{os.environ.get('EXTRA', '')}' VOL=165 N=33766 PHASE={phase} sh /tmp/gs-setup.sh")
        if "started:" not in out:
            print(out)
            return
        t0 = rec.now() + 1.0
        time.sleep(4.0)
        t1 = rec.now()
        print(ssh(f"echo stat > /sys/kernel/debug/{GSN}/cmd; head -3 /sys/kernel/debug/{GSN}/out"))
    finally:
        ssh(f"GS={GSN} sh /tmp/gs-stop.sh", timeout=90)
        time.sleep(0.3)
        rec.stop()
    x = rec.array()
    with wave.open(os.path.join(SP, "rec", f"{label}.wav"), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(FS)
        w.writeframes((np.clip(x, -1, 1 - 1 / 32768) * 32768).astype(np.int16).tobytes())
    seg = x[int(t0 * FS) : int(t1 * FS)]
    k = FS // 500
    r = np.sqrt(np.mean(seg[: len(seg) // k * k].reshape(-1, k) ** 2, 1))
    db = 20 * np.log10(r + 1e-9)
    lo = db > np.percentile(db, 95) - 10
    print(f"loud fraction {100 * lo.mean():.0f}%")
    e = lo.astype(float) - lo.mean()
    ac = np.correlate(e, e, "full")[len(e) - 1 :]
    ac /= ac[0]
    pk = [i for i in range(5, 150) if ac[i] > ac[i - 1] and ac[i] >= ac[i + 1] and ac[i] > 0.2]
    print("autocorrelation peaks (ms):", [(i * 2, round(ac[i], 2)) for i in pk[:6]])
    for i in range(100, 100 + 4 * 40, 40):
        print("".join("#" if v else "." for v in lo[i : i + 40]))


if __name__ == "__main__":
    main()
