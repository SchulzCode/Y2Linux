"""Click count of the 24-bit PCM vs the AFE path: same 1 kHz tone, Mac microphone, speaker route.
usage: python clicks.py <vol> [seconds]"""
import os, sys, time
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from gslive import FS, Recorder, ssh, log

vol = sys.argv[1] if len(sys.argv) > 1 else "190"
dur = int(sys.argv[2]) if len(sys.argv) > 2 else 30

def clicks(x, a, b):
    seg = x[int(a * FS): int(b * FS)]
    n = 96  # 2 ms blocks
    m = len(seg) // n
    blocks = seg[: m * n].reshape(m, n) * np.hanning(n)
    sp = np.abs(np.fft.rfft(blocks, axis=1)) ** 2
    f = np.fft.rfftfreq(n, 1 / FS)
    hf = sp[:, (f > 4000) & (f < 20000)].sum(axis=1)
    med = np.median(hf)
    thr = med * 30
    hit = hf > thr
    # merge adjacent blocks
    events = int(np.sum(hit & ~np.concatenate([[False], hit[:-1]])))
    return events, 10 * np.log10(med + 1e-20), 10 * np.log10(hf.max() / (med + 1e-20))

prep = ("f(){ sed -n 's/.*functions=\\(0x[0-9a-f]*\\).*/\\1/p' /sys/devices/platform/18070000.connectivity/status; }; "
        "y2-radiod ctl wifi off-runtime; while [ \"$(f)\" != \"0x1\" ]; do usleep 20000; done; sleep 1; echo wifi-down")
ssh(prep)
if os.environ.get("BLANK"): ssh("echo 4 > /sys/class/graphics/fb0/blank; cat /sys/class/graphics/fb0/blank; echo 4 > /sys/class/backlight/y2-backlight/bl_power")
if os.environ.get("STOPREB"): ssh("/etc/init.d/S90reborn stop; sleep 1; echo reborn-stopped")
ssh("echo vol0=$(amixer -c Y2Audio cget numid=2 | sed -n 's/.*: values=//p') spk0=$(amixer -c Y2Audio cget numid=14 | sed -n 's/.*: values=//p') > /tmp/cl.state; "
    f"amixer -c Y2Audio cset numid=2 {vol},{vol} >/dev/null; amixer -c Y2Audio cset numid=14 on >/dev/null")
rec = Recorder(); rec.start(); time.sleep(1.0)
marks = []
try:
    t = rec.now() + 1.0; time.sleep(4.0); marks.append(("room", t, t + 3.0))
    for name, dev, fmt, f in (("hires24", 3, "S24_LE", "tone24-48000.s24le"), ("afe16", 0, "S16_LE", "tone16-48000.s16le"),
                              ("hires24", 3, "S24_LE", "tone24-48000.s24le"), ("afe16", 0, "S16_LE", "tone16-48000.s16le")):
        print('pre ', name, ssh("for r in 0 1 2 3 4; do i2ctransfer -f -y 1 w3@0x30 0x0f 0x00 $r r1; done | tr '\\n' ' '"))
        reps = max(1, dur // 10)
        extra = "--period-size=1024 --buffer-size=4096" if dev == 3 else ""
        ssh(f"setsid sh -c '(for i in $(seq {reps}); do cat /tmp/{f}; done) | aplay -q -D hw:Y2Audio,{dev} -f {fmt} -r 48000 -c 2 -t raw {extra}' </dev/null >/tmp/cl.log 2>&1 &")
        a = rec.now() + 2.0
        time.sleep(dur + 2)
        marks.append((name, a, a + dur - 4))
        print('post', name, ssh("for r in 0 1 2 3 4; do i2ctransfer -f -y 1 w3@0x30 0x0f 0x00 $r r1; done | tr '\\n' ' '"))
        time.sleep(3.0)
finally:
    ssh(". /tmp/cl.state; amixer -c Y2Audio cset numid=2 $vol0 >/dev/null; amixer -c Y2Audio cset numid=14 $spk0 >/dev/null; "
        "cat /sys/devices/platform/*audio-hires/state | cut -c1-120; y2-radiod ctl wifi on-runtime")
    if os.environ.get("BLANK"): ssh("echo 0 > /sys/class/graphics/fb0/blank; echo 0 > /sys/class/backlight/y2-backlight/bl_power")
    if os.environ.get("STOPREB"): ssh("/etc/init.d/S90reborn start; echo reborn-started")
    time.sleep(0.5); rec.stop()
x = rec.array()
print("\npath      clicks  hf_floor_dB  worst_over_floor_dB")
for name, a, b in marks:
    e, fl, w = clicks(x, a, b)
    print(f"{name:8s} {e:6d} {fl:12.1f} {w:10.1f}")
np.save(os.path.join(os.path.dirname(os.path.abspath(__file__)), "rec", "clicks.npy"), x)
