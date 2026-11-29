"""Record the default Mac input (MacBook Pro Microphone) for a fixed time, gap-free, to a 48 kHz mono WAV.
ffmpeg's avfoundation input loses about 17 % of this microphone's samples (10 s requested -> 8.34 s delivered), which
breaks time alignment; PortAudio via sounddevice delivers every sample and reports overflows.

usage: python record.py <out.wav> <seconds>
"""
import sys
import time
import wave

import numpy as np
import sounddevice as sd

FS = 48000


def main():
    path, secs = sys.argv[1], float(sys.argv[2])
    buf, flags = [], []

    def cb(indata, frames, t, status):
        if status:
            flags.append(str(status))
        buf.append(indata.copy())

    with sd.InputStream(samplerate=FS, channels=1, dtype="int16", callback=cb, latency="high"):
        time.sleep(secs)
    x = np.concatenate(buf)
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(FS)
        w.writeframes(x.tobytes())
    print(f"recorded {len(x) / FS:.2f} s, peak {np.abs(x).max()}, overflow flags {flags[:5] or 'none'}", file=sys.stderr)


if __name__ == "__main__":
    main()
