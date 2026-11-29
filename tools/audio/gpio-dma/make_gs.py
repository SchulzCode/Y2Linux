"""Test PCM for y2_gstream: raw stereo S32_LE, 24-bit audio in bits 31..8. Three sections of N frames each (N = the
stream's frame rate, so one section lasts about 1 s); the tones complete 1000 and 1500 whole periods per section, so
every section loops seamlessly and sounds at 1000 / 1500 Hz when the LRCK equals N.

  frames  0..N-1    S0: L 1000 Hz at -6 dBFS (24-bit), R 1500 Hz at -40 dBFS
  frames  N..2N-1   S1: L 1000 Hz with amplitude 16384 counts of 2^23 (bits 15..0 only: -54.2 dBFS, 48.2 dB below S0),
                        R as S0
  frames 2N..3N-1   S2: L silent, R as S0
The R tone keeps channel B from the DAC's per-channel auto-mute.

usage: python make_gs.py <out.raw> [N, default 44100]
"""
import sys

import numpy as np

N = int(sys.argv[2]) if len(sys.argv) > 2 else 44100
n = np.arange(N)
full = (1 << 23) - 1
right = np.rint(np.sin(2 * np.pi * 1500 * n / N) * full * 10 ** (-40 / 20)).astype(np.int64)
s0 = np.rint(np.sin(2 * np.pi * 1000 * n / N) * full * 10 ** (-6 / 20)).astype(np.int64)
s1 = np.rint(np.sin(2 * np.pi * 1000 * n / N) * 16384).astype(np.int64)
s2 = np.zeros(N, np.int64)
x = np.concatenate([np.stack([left, right], axis=1) for left in (s0, s1, s2)])
assert np.abs(x).max() < 1 << 23
(x << 8).astype("<i4").tofile(sys.argv[1])
print(f"{sys.argv[1]}: {len(x)} frames, sections of {N}")
