"""Which half of a G_DMA double-buffer run reaches the DAC? Buffer A (LEN1, before the jump) carries L = 989.5 Hz,
buffer B (LEN2, after the jump to JUMP_ADDR) carries L = 1484.2 Hz (40 and 60 whole cycles per 1365-frame buffer at
33766 Hz frames). norefill, buf_words 131040 (1365 x 96-word frames). Prints each tone's on/off pattern in 1 ms steps.

usage: GS=y2_gstream5 python gshalf.py <label> [extra start args, default '1 131040']
"""
import os
import subprocess
import sys
import time

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from gslive import FS, LOG, Recorder, ssh  # noqa: E402

SP = os.environ.get("GS_SP", os.path.join(os.path.dirname(os.path.abspath(__file__)), "out"))
GSN = os.environ.get("GS", "y2_gstream5")


def envelope(seg, f0):
    t = np.arange(len(seg)) / FS
    # boxcar of 4.04 ms: nulls every 247.4 Hz, so the other tone (494.7 Hz away) is rejected; output every 1 ms
    k = int(round(FS / 247.37 * 2))  # 8.08 ms: nulls every 123.7 Hz (the tones are 494.7 Hz apart)
    env = np.abs(np.convolve(seg * np.exp(-2j * np.pi * f0 * t), np.ones(k) / k, "valid"))[:: FS // 1000]
    return 20 * np.log10(env + 1e-9)


def main():
    label = sys.argv[1]
    extra = sys.argv[2] if len(sys.argv) > 2 else "1 131040"
    fpb = int(extra.split()[1]) // 96  # frames per buffer
    ka, kb = round(fpb * 989.5 / 33775), round(fpb * 1484.2 / 33775)
    n = np.arange(fpb)
    full = (1 << 23) - 1
    right = np.rint(np.sin(2 * np.pi * kb * n / fpb) * full * 0.01).astype(np.int64)
    a = np.rint(np.sin(2 * np.pi * ka * n / fpb) * full * 0.5).astype(np.int64)
    b = np.rint(np.sin(2 * np.pi * kb * n / fpb) * full * 0.5).astype(np.int64)
    x = np.concatenate([np.stack([a, right], 1), np.stack([b, right], 1)])
    (x << 8).astype("<i4").tofile(os.path.join(SP, "gshalf.raw"))
    subprocess.run(["scp", "-q", "-i", os.path.expanduser("~/.ssh/y2linux_ed25519"), os.path.join(SP, "gshalf.raw"),
                    "root@10.42.0.1:/tmp/"], check=True)
    ssh(f"G=/sys/kernel/debug/{GSN}; echo pcmclear > $G/cmd; cat /tmp/gshalf.raw > $G/pcm; echo show > $G/cmd; "
        "grep pcm $G/out")
    rec = Recorder()
    rec.start()
    time.sleep(1.0)
    try:
        out = ssh(f"GS={GSN} RST={os.environ.get('RST', '1')} SRCLEN={2 * fpb} EXTRA='{extra}' VOL=165 N=33766 PHASE=-1 sh /tmp/gs-setup.sh")
        if "started:" not in out:
            return
        t0 = rec.now() + 1.0
        time.sleep(5.0)
        t1 = rec.now()
    finally:
        ssh(f"GS={GSN} sh /tmp/gs-stop.sh", timeout=90)
        time.sleep(0.3)
        rec.stop()
    x = rec.array()
    import wave

    with wave.open(os.path.join(SP, "rec", f"{label}.wav"), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(FS)
        w.writeframes((np.clip(x, -1, 1 - 1 / 32768) * 32768).astype(np.int16).tobytes())
    LOG.append(f"MARK S {t0:.3f} {t1:.3f}")
    seg = x[int(t0 * FS) : int(t1 * FS)]
    fs_frames = 33766 * (1 + 0.00027)  # measured LRCK about 33775 Hz in gs-live2
    for name, f0 in ((f"A {ka * fs_frames / fpb:.1f} Hz", ka * fs_frames / fpb), (f"B {kb * fs_frames / fpb:.1f} Hz", kb * fs_frames / fpb)):
        e = envelope(seg, f0)
        med = np.median(e)
        on = e > np.percentile(e, 90) - 10
        ch = np.where(np.diff(on.astype(int)) != 0)[0]
        print(f"{name}: median {med:.1f} dB, p95 {np.percentile(e, 95):.1f} dB, on fraction {100 * on.mean():.0f}%, "
              f"segments ms: {' '.join(str(v) for v in np.diff(ch)[:16])}")
        LOG.append(f"{name} on {100 * on.mean():.0f}% segs {np.diff(ch)[:16].tolist()}")
    with open(os.path.join(HERE, "results", f"{label}-log.txt"), "w") as f:
        f.write("\n".join(LOG) + "\n")


if __name__ == "__main__":
    main()
