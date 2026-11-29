"""One short GPIO-DMA run (EXTRA ends with norearm=1: channel 0 then channel 1, each A+B, then stop) and its level timeline
in 2 ms steps from 40 ms before the first loud part. usage: GS=y2_gstreamN EXTRA='0 131040 0 0 0 0 1' python gsonce.py <label> [PHASE]"""
import os
import sys
import time
import wave

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from gslive import FS, Recorder, ssh  # noqa: E402

SP = os.environ.get("GS_SP", os.path.join(os.path.dirname(os.path.abspath(__file__)), "out"))
GSN = os.environ.get("GS", "y2_gstream14")


def main():
    label = sys.argv[1]
    phase = sys.argv[2] if len(sys.argv) > 2 else "-1"
    rec = Recorder()
    rec.start()
    time.sleep(1.0)
    try:
        out = ssh(f"GS={GSN} SRCLEN=33766 EXTRA='{os.environ.get('EXTRA', '')}' VOL=165 N=33766 PHASE={phase} sh /tmp/gs-setup.sh")
        print(out.strip().splitlines()[0][:100] if out.strip() else out)
        time.sleep(1.5)
        print(ssh(f"echo stat > /sys/kernel/debug/{GSN}/cmd; head -2 /sys/kernel/debug/{GSN}/out"))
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
    k = FS // 500
    n = len(x) // k * k
    db = 20 * np.log10(np.sqrt(np.mean(x[:n].reshape(-1, k) ** 2, 1)) + 1e-9)
    fl = np.median(db)
    idx = np.where(db > fl + 20)[0]
    idx = idx[idx > 500]
    print(f"floor {fl:.0f} dB; loud 2 ms blocks: {len(idx)}")
    if len(idx):
        i0 = max(0, idx[0] - 20)
        for i in range(i0, i0 + 180, 30):
            print(f"{(i - i0) * 2:4d}ms " + " ".join(f"{v:4.0f}" for v in db[i : i + 30]))


if __name__ == "__main__":
    main()
