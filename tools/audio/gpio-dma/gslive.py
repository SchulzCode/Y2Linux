"""GPIO-DMA stream into the CS43131, live session (Mac side, Mac microphone, speaker route).

1. gs-setup.sh on the player: aplay keeps the DAC powered, tw.sh sets 48-BCLK 24-bit frames, y2_gstream streams S0
   (L 1000 Hz at -6 dBFS 24-bit) through GPIO43/44/46 with the stock bus DCM.
2. Phase sweep (data delay against LRCK, in BCLK cells): the aligned phase gives a clean tone (best tone/broadband).
3. At that phase (as T6 "volcomp"; the DAC volume acts after its 24-bit input):
     R0  S0, vol V                    reference X
     Q1  S1 (tone in bits 15..0), V   expected X - 48.2 dB (may be at the room floor)
     Q1v S1, vol 255 (+45 dB)         expected X - 3.2 dB
     Q2  S1, V, CH1 16 bits at BCLK 8 expected X (the low 16 bits read as a 16-bit word)
     Q3v S1, 24 at 0 again, vol 255   expected X - 3.2 dB
     Q4  S0, V                        expected X
   S0 is never played at vol 255.
4. gs-stop.sh puts everything back. The pitch of R0 gives the real LRCK.

usage: python gslive.py <label> [N frames per second, default 33766] [VOL, default 165]
"""
import os
import subprocess
import sys
import threading
import time
import wave

import numpy as np
import sounddevice as sd

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "two-word"))
from analyze import db, welch  # noqa: E402

KEY = os.path.expanduser("~/.ssh/y2linux_ed25519")
SSH = ["ssh", "-o", "ConnectTimeout=8", "-o", "ServerAliveInterval=4", "-o", "ServerAliveCountMax=4", "-i", KEY,
       "root@10.42.0.1"]
FS = 48000
LOG = []
GS = "/sys/kernel/debug/y2_gstream4"


def log(msg):
    line = f"{time.time():.3f} {msg}"
    LOG.append(line)
    print(line, flush=True)


class Recorder:
    def __init__(self):
        self.blocks, self.flags = [], []
        self.lock = threading.Lock()
        self.stream = sd.InputStream(samplerate=FS, channels=1, dtype="int16", callback=self.cb, latency="high")

    def cb(self, indata, frames, t, status):
        if status:
            self.flags.append(str(status))
        with self.lock:
            self.blocks.append(indata[:, 0].copy())

    def start(self):
        self.stream.start()
        self.t0 = time.time()

    def stop(self):
        self.stream.stop()
        self.stream.close()

    def array(self):
        with self.lock:
            x = np.concatenate(self.blocks) if self.blocks else np.zeros(0, np.int16)
        return x.astype(float) / 32768

    def now(self):
        return time.time() - self.t0


def ssh(cmd, timeout=60):
    r = subprocess.run(SSH + [cmd], capture_output=True, text=True, timeout=timeout)
    out = (r.stdout + r.stderr).strip()
    log(f"ssh {cmd!r}: {out[-700:]}")
    return out


def level(x, a, b):
    seg = x[int(a * FS) : int(b * FS)]
    f, p = welch(seg, FS, FS // 4)
    pk = f[np.argmax(np.where((f > 900) & (f < 1100), p, 0))]
    return db(p[(f > 990) & (f < 1010)].sum()), db(p[(f > 100) & (f < 8000)].sum()), pk


def pitch(x, a, b):
    seg = x[int(a * FS) : int(b * FS)]
    n = len(seg)
    sp = np.abs(np.fft.rfft(seg * np.hanning(n), 8 * n))
    f = np.fft.rfftfreq(8 * n, 1 / FS)
    m = (f > 900) & (f < 1100)
    return f[m][np.argmax(sp[m])]


def section(rec, name, cmd, settle, hold, desc, marks):
    if cmd:
        ssh(cmd)
    a = rec.now() + settle
    time.sleep(settle + hold)
    marks.append((name, a, a + hold, desc))
    ssh("sh /tmp/tw.sh st")


def main():
    label = sys.argv[1]
    n = int(sys.argv[2]) if len(sys.argv) > 2 else 33766
    vol = sys.argv[3] if len(sys.argv) > 3 else "165"
    rec = Recorder()
    rec.start()
    time.sleep(1.0)
    marks = []
    try:
        out = ssh(f"VOL={vol} N={n} PHASE=0 sh /tmp/gs-setup.sh")
        if "started:" not in out:
            log("stream did not start")
            return
        sweep = {}
        for ph in (0, 1, -1, 2):
            section(rec, f"P{ph:+d}", f"echo 'phase {ph}' > {GS}/cmd", 0.6, 2.0, f"S0 phase {ph}", marks)
            x = rec.array()
            sweep[ph] = level(x, marks[-1][1], marks[-1][2])
            log(f"phase {ph:+d}: tone {sweep[ph][0]:.1f} dB broad {sweep[ph][1]:.1f} dB peak {sweep[ph][2]:.1f} Hz")
        best = max(sweep, key=lambda p: sweep[p][0] - sweep[p][1] + 0.3 * sweep[p][0])
        log(f"best phase {best:+d}")
        a16 = "sh /tmp/tw.sh asp 2 48 24 0x08 8 0x05 8 0x0d - >/dev/null"
        a24 = "sh /tmp/tw.sh asp 1 48 24 0x08 0 0x06 0 0x0e - >/dev/null"
        v_lo = f"amixer -c Y2Audio cset numid=2 {vol},{vol} >/dev/null"
        v_hi = "amixer -c Y2Audio cset numid=2 255,255 >/dev/null"
        s0 = f"echo 'src 0 {n}' > {GS}/cmd"
        s1 = f"echo 'src {n} {n}' > {GS}/cmd"
        plan = [
            ("R0", f"echo 'phase {best}' > {GS}/cmd; {s0}", 0.8, 3.0, f"S0, 24 at 0, vol {vol}: reference X"),
            ("Q1", s1, 0.8, 3.0, f"S1, 24 at 0, vol {vol}: expect X - 48.2"),
            ("Q1v", v_hi, 0.6, 3.0, "S1, 24 at 0, vol 255 (+45 dB): expect X - 3.2"),
            ("Q2", f"{v_lo}; {a16}", 0.8, 3.0, f"S1, 16 at 8, vol {vol}: expect X"),
            ("Q3v", f"{a24}; {v_hi}", 0.8, 3.0, "S1, 24 at 0, vol 255: expect X - 3.2"),
            ("Q4", f"{v_lo}; {s0}", 0.8, 3.0, f"S0, 24 at 0, vol {vol}: expect X"),
        ]
        for name, cmd, settle, hold, desc in plan:
            section(rec, name, cmd, settle, hold, desc, marks)
        ssh(f"echo stat > {GS}/cmd; head -2 {GS}/out")
    finally:
        ssh("sh /tmp/gs-stop.sh", timeout=90)
        time.sleep(0.5)
        rec.stop()
    x = rec.array()
    res = {}
    print("\nsect  tone dB  broad  tone-broad  peak Hz  expectation")
    for name, a, b, desc in marks:
        tone, broad, pk = level(x, a, b)
        res[name] = tone
        print(f"{name:4s} {tone:8.1f} {broad:6.1f} {tone - broad:10.1f} {pk:8.1f}   {desc}")
    if "R0" in res and "Q4" in res:
        ref = (res["R0"] + res["Q4"]) / 2
        print(f"\nX = {ref:.1f} dB; " + ", ".join(f"{k} - X = {v - ref:.1f}" for k, v in res.items()
                                             if k in ("Q1", "Q1v", "Q2", "Q3v")))
        r0 = [m for m in marks if m[0] == "R0"][0]
        fp = pitch(x, r0[1], r0[2])
        print(f"R0 pitch {fp:.2f} Hz (mic clock uncorrected) -> LRCK about {n * fp / 1000:.0f} Hz")
    print(f"recorder overflow flags: {rec.flags[:5] or 'none'}")
    os.makedirs(os.path.join(HERE, "results"), exist_ok=True)
    sp = os.path.join(os.environ.get("GS_SP", os.path.join(HERE, "out")), "rec"); os.makedirs(sp, exist_ok=True)
    os.makedirs(sp, exist_ok=True)
    with wave.open(os.path.join(sp, f"{label}.wav"), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(FS)
        w.writeframes((np.clip(x, -1, 1 - 1 / 32768) * 32768).astype(np.int16).tobytes())
    with open(os.path.join(HERE, "results", f"{label}-log.txt"), "w") as f:
        f.write("\n".join(LOG) + "\n")


if __name__ == "__main__":
    main()
