"""Fold the tone's phase on the DMA run period: shows the timing step at each handover. usage: python gsfold.py <wav> <t0> [dur=1.8]"""
import sys, wave
import numpy as np
w = wave.open(sys.argv[1]); fs = w.getframerate(); x = np.frombuffer(w.readframes(w.getnframes()), "<i2").astype(float) / 32768
t0 = float(sys.argv[2]); dur = float(sys.argv[3]) if len(sys.argv) > 3 else 1.8
seg = x[int(t0 * fs): int((t0 + dur) * fs)]; n = len(seg); t = np.arange(n) / fs
S = np.abs(np.fft.rfft(seg * np.hanning(n))); f = np.fft.rfftfreq(n, 1 / fs)
f0 = f[np.argmax(np.where((f > 900) & (f < 1100), S, 0))]
z = seg * np.exp(-2j * np.pi * f0 * t)
k = 48
z = np.convolve(np.convolve(z, np.ones(k) / k, "same"), np.ones(k) / k, "same")
ph = np.unwrap(np.angle(z))
# high-pass: remove a 120 ms moving average
m = int(0.12 * fs); ph_hp = ph - np.convolve(ph, np.ones(m) / m, "same")
ph_hp = ph_hp[m:-m]; tt = t[m:-m]
best = None
for P in np.arange(0.0503, 0.0508, 0.00001):
    ph_ = (tt % P) / P
    b = np.floor(ph_ * 50).astype(int)
    prof = np.array([ph_hp[b == i].mean() if (b == i).any() else 0 for i in range(50)])
    a = prof.max() - prof.min()
    if best is None or a > best[0]: best = (a, P, prof)
a, P, prof = best
print(f"f0 {f0:.2f}  best period {P * 1000:.3f} ms  folded phase p2p {1000 * a:.1f} mrad; raw hp rms {1000 * ph_hp.std():.1f} mrad")
print("folded profile (mrad, 1 ms bins):", " ".join(f"{1000 * v:.0f}" for v in prof))
