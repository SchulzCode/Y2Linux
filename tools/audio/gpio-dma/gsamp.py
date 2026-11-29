"""Level and harmonics of the GPIO-DMA stream at several amplitudes (L 1000 Hz at -6/-12/-24/-36 dBFS; R 1500 Hz -40 dBFS),
switching the source section live every 2.5 s. usage: GS=y2_gstreamN EXTRA='...' python gsamp.py <label> [VOL] [PHASE]"""
import os, subprocess, sys, time, wave
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
from gslive import FS, Recorder, ssh  # noqa: E402
SP = os.environ.get("GS_SP", os.path.join(os.path.dirname(os.path.abspath(__file__)), "out"))
GSN = os.environ.get("GS", "y2_gstream17"); N = 33766
AMPS = [-6, -12, -24, -36]
def main():
    label = sys.argv[1]; vol = sys.argv[2] if len(sys.argv) > 2 else "165"; phase = sys.argv[3] if len(sys.argv) > 3 else "-1"
    t = np.arange(N); full = (1 << 23) - 1
    r = np.rint(np.sin(2 * np.pi * 1500 * t / N) * full * 10 ** (-40 / 20)).astype(np.int64)
    secs = [np.stack([np.rint(np.sin(2 * np.pi * 1000 * t / N) * full * 10 ** (a / 20)).astype(np.int64), r], 1) for a in AMPS]
    (np.concatenate(secs) << 8).astype("<i4").tofile(os.path.join(SP, "gsamp.raw"))
    subprocess.run(["scp", "-q", "-i", os.path.expanduser("~/.ssh/y2linux_ed25519"), os.path.join(SP, "gsamp.raw"), "root@10.42.0.1:/tmp/"], check=True)
    ssh(f"G=/sys/kernel/debug/{GSN}; echo pcmclear > $G/cmd; cat /tmp/gsamp.raw > $G/pcm")
    rec = Recorder(); rec.start(); time.sleep(1.0); marks = []
    try:
        out = ssh(f"GS={GSN} SRCLEN={N} EXTRA='{os.environ.get('EXTRA','')}' VOL={vol} N={N} PHASE={phase} sh /tmp/gs-setup.sh")
        if "started:" not in out: print(out); return
        t0 = rec.now() + 0.5
        for i, a in enumerate(AMPS):
            ssh(f"echo 'src {i * N} {N}' > /sys/kernel/debug/{GSN}/cmd")
            time.sleep(2.0)
            marks.append((a, rec.now() - 1.2, rec.now() - 0.2))
    finally:
        ssh(f"GS={GSN} sh /tmp/gs-stop.sh", timeout=90); time.sleep(0.3)
    ssh(". /tmp/gs.state; sleep 1")
    ta = np.arange(2 * 48000)
    ref = np.concatenate([np.stack([np.sin(2 * np.pi * 1000 * ta / 48000) * 10 ** (a / 20), np.sin(2 * np.pi * 1500 * ta / 48000) * 10 ** (-40 / 20)], 1) for a in AMPS])
    (np.rint(ref * 32767).astype("<i2")).tofile(os.path.join(SP, "afe-amp.raw"))
    subprocess.run(["scp", "-q", "-i", os.path.expanduser("~/.ssh/y2linux_ed25519"), os.path.join(SP, "afe-amp.raw"), "root@10.42.0.1:/tmp/"], check=True)
    ssh(f"amixer -c Y2Audio cset numid=2 {vol},{vol} >/dev/null; amixer -c Y2Audio cset numid=14 on >/dev/null; setsid sh -c 'aplay -q -D hw:Y2Audio,0 -f S16_LE -r 48000 -c 2 -t raw /tmp/afe-amp.raw' </dev/null >/dev/null 2>&1 &")
    ta0 = rec.now() + 0.7
    time.sleep(9.5)
    ssh(". /tmp/gs.state; amixer -c Y2Audio cset numid=2 $vol0 >/dev/null; amixer -c Y2Audio cset numid=14 $spk0 >/dev/null")
    rec.stop()
    x = rec.array()
    amarks = [(a, ta0 + 2.0 * i + 0.5, ta0 + 2.0 * i + 1.7) for i, a in enumerate(AMPS)]
    with wave.open(os.path.join(SP, "rec", f"{label}.wav"), "wb") as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(FS); w.writeframes((np.clip(x, -1, 1 - 1/32768) * 32768).astype(np.int16).tobytes())
    for name, mk in (("GPIO-DMA", marks), ("AFE 16-bit", amarks)):
        print(name)
        table(x, mk)


def table(x, marks):
    print("amp dBFS  tone dB  rel to -6   H2    H3    H5   (dB re tone)  floor(200-900,3-8k)")
    base = None
    for a, s, e in marks:
        seg = x[int(s * FS):int(e * FS)]; n = 1 << int(np.log2(len(seg))); seg = seg[:n]
        p = np.abs(np.fft.rfft(seg * np.hanning(n))) ** 2; f = np.fft.rfftfreq(n, 1 / FS)
        pk = f[np.argmax(np.where((f > 900) & (f < 1100), p, 0))]
        pw = lambda c: p[np.abs(f - c) < 4].sum()
        tone = 10 * np.log10(pw(pk)); base = tone if base is None else base
        h = lambda k: 10 * np.log10(pw(k * pk) / pw(pk) + 1e-15)
        m = lambda lo, hi: 10 * np.log10(p[(f > lo) & (f < hi)].sum() / pw(pk))
        print(f"{a:6d}  {tone:7.1f}  {tone - base:7.1f}  {h(2):6.1f} {h(3):6.1f} {h(5):6.1f}   {m(200,900):6.1f} {m(3000,8000):6.1f}")
if __name__ == "__main__": main()
