"""A/B of the product 24-bit PCM (hw:Y2Audio,3, y2-hires) against the AFE path (hw:Y2Audio,0), same session, Mac microphone,
speaker route. Same tones in both: L 1000 Hz -6 dBFS, R 1500 Hz -40 dBFS, 8 s. Order A B A B (A = 24-bit PCM, B = AFE S16).

A wrong data phase shows as a level step against B (one bit off = 6 dB). Bands as in gsquality.py (dB re the 1 kHz tone).

usage: python hires-quality.py <label> [rate 48000|44100] [VOL, default 165] [rounds, default 2]
(run with the venv that has numpy + sounddevice; the player must be reachable at 10.42.0.1)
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
from gsquality import bands  # noqa: E402

SP = os.environ.get("GS_SP", os.path.join(os.path.dirname(os.path.abspath(__file__)), "out"))
KEYS = ["tone_db", "pitch", "harm2-5", "200-900", "1100-3000", "3000-8000", "sidebands", "dropout%"]


def make(rate):
    t = np.arange(rate * 8)
    ref = np.stack([np.sin(2 * np.pi * 1000 * t / rate) * 10 ** (-6 / 20),
                    np.sin(2 * np.pi * 1500 * t / rate) * 10 ** (-40 / 20)], axis=1)
    os.makedirs(os.path.join(SP, "rec"), exist_ok=True)
    (np.rint(ref * 32767).astype("<i2")).tofile(os.path.join(SP, f"hq16-{rate}.raw"))
    (np.rint(ref * (2 ** 23 - 1)).astype("<i4")).tofile(os.path.join(SP, f"hq24-{rate}.raw"))  # S24_LE: 24 bits in the low bytes
    for n in (16, 24):
        subprocess.run(["scp", "-q", "-i", os.path.expanduser("~/.ssh/y2linux_ed25519"), os.path.join(SP, f"hq{n}-{rate}.raw"),
                        "root@10.42.0.1:/tmp/"], check=True)


def main():
    label = sys.argv[1]
    rate = int(sys.argv[2]) if len(sys.argv) > 2 else 48000
    vol = sys.argv[3] if len(sys.argv) > 3 else "165"
    rounds = int(sys.argv[4]) if len(sys.argv) > 4 else 2
    make(rate)
    ssh("echo vol0=$(amixer -c Y2Audio cget numid=2 | sed -n 's/.*: values=//p') spk0=$(amixer -c Y2Audio cget numid=14 | sed -n 's/.*: values=//p') > /tmp/hq.state; "
        f"amixer -c Y2Audio cset numid=2 {vol},{vol} >/dev/null; amixer -c Y2Audio cset numid=14 on >/dev/null")
    rec = Recorder()
    rec.start()
    time.sleep(1.0)
    marks = []
    try:
        for r in range(rounds):
            for name, dev, fmt, f in (("A", 3, "S24_LE", f"hq24-{rate}.raw"), ("B", 0, "S16_LE", f"hq16-{rate}.raw")):
                ssh(f"setsid sh -c 'aplay -q -D hw:Y2Audio,{dev} -f {fmt} -r {rate} -c 2 -t raw /tmp/{f}' </dev/null >/tmp/aplay-{name}.log 2>&1 &")
                a = rec.now() + 1.5
                time.sleep(7.0)
                marks.append((name, a, a + 5.0))
                time.sleep(2.5)
        out = ssh("cat /tmp/aplay-A.log /tmp/aplay-B.log; cat /sys/devices/platform/*audio-hires/state")
    finally:
        ssh(". /tmp/hq.state; amixer -c Y2Audio cset numid=2 $vol0 >/dev/null; amixer -c Y2Audio cset numid=14 $spk0 >/dev/null")
        time.sleep(0.5)
        rec.stop()
    x = rec.array()
    print("\npath " + " ".join(f"{k:>10s}" for k in KEYS))
    for name, a, b in marks:
        res = bands(x, a, b)
        print(f"{name:4s} " + " ".join(f"{res[k]:10.2f}" for k in KEYS))
        log(f"{name} " + " ".join(f"{k}={res[k]:.2f}" for k in KEYS))
    print(f"A = 24-bit PCM (hw:Y2Audio,3), B = AFE S16 (hw:Y2Audio,0), {rate} Hz")
    with wave.open(os.path.join(SP, "rec", f"{label}.wav"), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(FS)
        w.writeframes((np.clip(x, -1, 1 - 1 / 32768) * 32768).astype(np.int16).tobytes())
    os.makedirs(os.path.join(HERE, "results"), exist_ok=True)
    with open(os.path.join(HERE, "results", f"{label}-log.txt"), "w") as f:
        f.write("\n".join(LOG + [f"MARK {m[0]} {m[1]:.3f} {m[2]:.3f}" for m in marks]) + "\n")


if __name__ == "__main__":
    main()
