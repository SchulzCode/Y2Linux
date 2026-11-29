"""Which of the four buffers (ch0 A, ch0 B, ch1 A, ch1 B) reaches the DAC? Each holds one tone (whole cycles per
buffer): 30/40/50/60 cycles per fpb frames. norefill. Prints per tone the fraction of 4 ms blocks where it dominates
and a time line (letters a b c d = ch0A ch0B ch1A ch1B, . = none).

usage: GS=y2_gstreamN python gsquad.py <label> [buf_words, default 131040] [extra after buf_words]
"""
import os
import subprocess
import sys
import time
import wave

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from gslive import FS, LOG, Recorder, ssh  # noqa: E402

SP = os.environ.get("GS_SP", os.path.join(os.path.dirname(os.path.abspath(__file__)), "out"))
GSN = os.environ.get("GS", "y2_gstream8")
LRCK = 33775.0


def main():
    label = sys.argv[1]
    bw = int(sys.argv[2]) if len(sys.argv) > 2 else 131040
    more = sys.argv[3] if len(sys.argv) > 3 else ""
    fpb = bw // 96
    ks = [round(fpb * f / LRCK) for f in (742, 989, 1237, 1484)]
    n = np.arange(fpb)
    full = (1 << 23) - 1
    right = np.rint(np.sin(2 * np.pi * ks[3] * n / fpb) * full * 0.01).astype(np.int64)
    parts = [np.stack([np.rint(np.sin(2 * np.pi * k * n / fpb) * full * 0.5).astype(np.int64), right], 1) for k in ks]
    (np.concatenate(parts) << 8).astype("<i4").tofile(os.path.join(SP, "gsquad.raw"))
    subprocess.run(["scp", "-q", "-i", os.path.expanduser("~/.ssh/y2linux_ed25519"), os.path.join(SP, "gsquad.raw"),
                    "root@10.42.0.1:/tmp/"], check=True)
    ssh(f"G=/sys/kernel/debug/{GSN}; echo pcmclear > $G/cmd; cat /tmp/gsquad.raw > $G/pcm")
    rec = Recorder()
    rec.start()
    time.sleep(1.0)
    try:
        out = ssh(f"GS={GSN} SRCLEN={4 * fpb} EXTRA='1 {bw} {more}' VOL=165 N=33766 PHASE=-1 sh /tmp/gs-setup.sh")
        if "started:" not in out:
            return
        t0 = rec.now() + 1.0
        time.sleep(4.0)
        t1 = rec.now()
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
    seg = x[int(0.8 * FS) :] if os.environ.get("ONCE") else x[int(t0 * FS) : int(t1 * FS)]
    blk = FS // 250
    freqs = [k * LRCK / fpb for k in ks]
    lv = []
    for f0 in freqs:
        t = np.arange(len(seg)) / FS
        z = seg * np.exp(-2j * np.pi * f0 * t)
        lv.append(np.array([20 * np.log10(abs(z[i : i + blk].mean()) + 1e-9) for i in range(0, len(z) - blk, blk)]))
    lv = np.array(lv)
    top = lv.max(0)
    floor = np.percentile(top, 10)
    line = "".join("abcd"[int(np.argmax(lv[:, i]))] if top[i] > floor + 15 else "." for i in range(lv.shape[1]))
    for i, f0 in enumerate(freqs):
        print(f"{'abcd'[i]} ({['ch0 A', 'ch0 B', 'ch1 A', 'ch1 B'][i]}, {f0:.0f} Hz): dominant in "
              f"{100 * np.mean([c == 'abcd'[i] for c in line]):.0f}% of 4 ms blocks")
    if os.environ.get("ONCE"):
        first = next((i for i, c in enumerate(line) if c != "."), 0)
        line = line[max(0, first - 5) : first + 70]
    print("time line, 4 ms per letter:")
    for i in range(0, min(len(line), 250), 125):
        print(line[i : i + 125])
    LOG.append(line)
    with open(os.path.join(HERE, "results", f"{label}-log.txt"), "w") as f:
        f.write("\n".join(LOG) + "\n")


if __name__ == "__main__":
    main()
