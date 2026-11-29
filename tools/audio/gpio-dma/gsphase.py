"""Phase of the 1 kHz tone vs time from a recording (lock-in), to see the timing steps at the DMA handovers.
usage: python gsphase.py <wav> <t0> [dur s] [f0]"""
import sys, wave
import numpy as np
w = wave.open(sys.argv[1]); fs = w.getframerate(); x = np.frombuffer(w.readframes(w.getnframes()), "<i2").astype(float) / 32768
t0 = float(sys.argv[2]); dur = float(sys.argv[3]) if len(sys.argv) > 3 else 3.0
seg = x[int(t0 * fs): int((t0 + dur) * fs)]
# find the tone frequency
n = len(seg); S = np.abs(np.fft.rfft(seg * np.hanning(n))); f = np.fft.rfftfreq(n, 1 / fs)
f0 = float(sys.argv[4]) if len(sys.argv) > 4 else f[np.argmax(np.where((f > 900) & (f < 1100), S, 0))]
t = np.arange(n) / fs
z = seg * np.exp(-2j * np.pi * f0 * t)
k = 96  # 2 ms boxcar twice (nulls at 500 Hz multiples; the 2 kHz image is rejected)
z = np.convolve(np.convolve(z, np.ones(k) / k, "same"), np.ones(k) / k, "same")
ph = np.unwrap(np.angle(z))
c = np.polyfit(t, ph, 1); r = ph - np.polyval(c, t)
r = r[k * 2: -k * 2]; tt = t[k * 2: -k * 2]
print(f"f0 {f0:.2f} Hz, residual phase (after linear drift): rms {1000 * r.std():.1f} mrad, p2p {1000 * (r.max() - r.min()):.0f} mrad")
d = np.diff(r[:: 48])  # per 1 ms
big = np.where(abs(d) > 4 * d.std())[0]
print("1 ms phase steps > 4 sigma at (ms):", big[:30], " sizes mrad:", np.round(1000 * d[big][:30], 0))
for i in range(0, 120, 20):
    print(f"{i:4d} " + " ".join(f"{1000 * v:5.0f}" for v in r[i * 48: (i + 20) * 48: 48]))
