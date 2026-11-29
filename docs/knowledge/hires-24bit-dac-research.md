# 24-bit playback on the CS43131 through GPIO-DMA (research, 2026-11-26 to 2026-11-29)

<!-- knowledge-base-scope: retained-research-/-scoped-evidence -->
> **Research record.** Dated measurements from one unit; the branch `hires-24bit` holds the experimental path
> (`kernel/audio/y2-hires.c`, PCM `hw:Y2Audio,3`, and Reborn's opt-in setting).

Status: the 24-bit PCM plays stereo 24-bit at 44.1 and 48 kHz with the low bits reaching the DAC (measured with a
microphone). Its pops at high output levels came from the RGU watchdog. The fix, which stops the watchdog while the stream
plays, is built and host-tested, and was emulated on the player with a lab module. It has not run on a flashed kernel yet,
and nothing here is proposed upstream.

## Why the AFE path stops at 16 bits

- The AFE reads DL1/DL2 as 16 bits per channel, every interconnect output is rounded to 16 bits, and the serializer
  (`AFE_I2S_CON3`) sends 16 payload bits followed by 16 zero bits per slot. No memif-to-serializer bypass exists
  (`docs/validation/Y2-HIGHRES-AUDIO-COMPLETION.md`, session 3).
- The I2S rate generators run from the 26 MHz crystal. `clk_audio_sel` (syspll1_d16) does not change them, and rate
  codes 0xB to 0xE (88.2 to 192 kHz) are stored but the serializer does not start with them (probed on the player). So the
  serializer tops out at 48 kHz frames, 1.536 Mbit/s of payload.
- What 16-bit input costs (CS43131 datasheet DS1155F2, HPOUT, 32 ohm, our Low level):

| | 24/32-bit input | 16-bit input |
| --- | --- | --- |
| Dynamic range, A-weighted | 125 dB | 97 dB |
| THD+N at -20 dB | -92 dB | -74 dB |
| THD+N at -60 dB | -62 dB | -34 dB |

  Volume in the DAC (#157/#207) already recovers most of this at everyday listening levels (simulated: within 1.5 dB of
  the DAC's floor at -30 dB). The 16-bit limit remains for quiet detail next to loud peaks.

Routes tried on the player and closed:

- **Display pipeline (DPI) driving the DAC pins.** The DAC decodes it, but the DPI drives the pads low in every vertical
  blanking: a clock gap 46 times a second (4.6 with 640-pixel lines), audible as noise.
- **Two 16-bit serializer words per sample with split clocks** (LRCK from the I2S input block, locked with
  `phase_shift_fix`). Stereo 24-bit decodes bit-exactly, but only at 32 kHz, a worse trade than 16 bits at 48 kHz.
- **96 kHz on the I2S out.** The rate codes do not start (see above).

## The GPIO-DMA stream

The DAC pins (GPIO43 BCLK, GPIO44 LRCK, GPIO46 DATA) can be plain GPIO outputs. Two generic AP_DMA channels (G_DMA0/1)
write 16-bit words to the fixed address `GPIO_DOUT2` (0x10005420), and the words form an I2S waveform built in software.

- **Two writes per BCLK cell** (BCLK low, then high, with LRCK and DATA held), so a stereo 24-bit frame (48 BCLK) is 96
  writes. A few extra "BCLK high" hold writes per frame set the rate: 96 + 12 + 4/16 writes give 48.000 kHz, and
  96 + 21 + 13/16 give 44.1 kHz. The CS43131 is a slave and follows our LRCK, so the rate is whatever the stream makes it.
- **The write rate is bus latency, not DMA settings:** 26 MHz / 5 = 5.196 M writes/s with the top bus DCM off
  (`TOP_DCMCTL` bit 0 cleared while streaming), and 3.24 M/s with it on, which is enough only for 33.8 kHz. Burst size,
  write width, the DCM debounce and idle-bypass bits, and the AP_DMA bandwidth limiter all leave it unchanged.
- **The stream uses 81-89 % of that path** (44.1/48 kHz). Every other access to the always-on bus takes a write slot,
  and a long access stalls the stream.
- **Each channel plays buffer A, jumps to buffer B and stops** (2 x 131072 writes = 50.4 ms). A SCHED_FIFO thread sleeps
  until 350 us before the expected end, then polls `EN` every 10 us and starts the other channel. Polling back to back
  slowed the stream and made the DAC mute for 40 ms. The thread then refills and re-arms the finished channel.
- **The buffers are cached pages** mapped for streaming DMA. When the CPU wrote them uncached, the DMA's reads were
  slowed and the stream was noisy.
- **A table-driven generator** (one 32-byte copy per byte of the frame) gives the same words as the per-bit one
  (`tests/test_hires_gen.py`) for 4.4 % of one core instead of 30 %.
- **Power:** about 17 mA over the AFE path (from battery voltage steps; no current meter).

Measured with the Mac microphone against the AFE path (same session, speaker route):
- tone level within 0.5 dB at -6 to -36 dBFS;
- harmonics and noise bands equal;
- 300 s at 48 kHz with no late restart.

A tone placed only in bits 15..0 of the 24-bit sample comes back at the level expected (+2.8 dB at DAC volume 255), so the
low bits reach the DAC.

**Wi-Fi.** With the top bus DCM off, running Wi-Fi stalls the stream and then resets the player within a few streams (warm
reset, no recorded cause). Bluetooth is harmless. The exact collision is not understood (the Wi-Fi MCU is its own master on
the fabric). So Reborn holds Wi-Fi off while a 24-bit song plays:
- it waits for the radio core's Wi-Fi function bit to clear, plus 300 ms, before the stream opens;
- the interface goes away about 20 ms after the request, but the function only about 210 ms after it, and a stream started
  in between froze the player.

## The pops: every RGU watchdog access stalls the stream

At Master 190 and above the stream popped 3-4 times a minute, with music and with a plain tone; at Master 150 it was clean.
A recorded tone showed each pop as an amplitude drop to about 10 % for 4-7 ms: the DAC mutes and re-locks after a stall in
its clocks.

Lab modules (the production kernel has no ftrace) timed each stall in the stream against what every CPU was doing:
- a 4 kHz hard-IRQ hrtimer read the running channel's read pointer against the learned write rate;
- per CPU, it sampled the interrupted PC and how late the timer came.

| Run (Wi-Fi off) | Stalls of 100 us or more | Spacing |
| --- | --- | --- |
| `aplay` to `hw:Y2Audio,3`, Reborn stopped, 90 s | 5, 131-154 us | exactly 15 500 ms |
| same with Reborn's UI running, 90 s | 6, 123-156 us | exactly 15 500 ms |
| Reborn playing 24/48 and 24/44.1 FLAC, 120 s | 8, 126-154 us | exactly 15 500 ms |
| userspace pinger on `/dev/watchdog` (`watchdog -t 10`), 60 s | 6, 125-152 us | exactly 10 000 ms |
| RGU register read injected every 2 s, 26 s | one per read, 125-153 us | at the read |
| watchdog kick injected every 2 s, 30 s | one per kick, 280-304 us | at the kick |
| RGU stopped and the core's pings held off (emulated fix), 180 s | 1 (the core's last armed ping) | - |

- **Every RGU access, read or write, holds the always-on bus for 125-150 us**, about 4-5 cycles of its 32 kHz clock. A
  `GPIO_DIN` read takes 466 ns. Clearing any DCM group leaves the time unchanged: the cost comes from the block itself.
- **The kernel pings the RGU every 15.5 s.** Patch 0037 runs it at its 31 s maximum, and the watchdog core feeds it at half
  of that. Each ping stalls the stream for 130-155 us and the DAC mutes, which gives 3-4 pops a minute. In every stall, the
  CPU running `watchdogd` came late by 40-140 us.
- **Nothing else stalls the stream for longer than about 25 us.** The channel hand-overs take 5-20 us and the DAC rides
  through them.
- A magic close of `/dev/watchdog` does not stop the RGU on Y2 (patch 0037 keeps it counting), so that is not a way to test
  without it.

**Fix (on the branch):**
- `y2-hires.c` calls `y2_pm_watchdog_quiet(true)` before the pads leave the AFE, and `(false)` after they are back.
- The watchdog driver (patch 0037) then:
  - stops the RGU;
  - drops every ping, start and timeout change until the stream ends;
  - refuses the suspend backstop;
  - leaves a paused RGU alone across suspend and resume.
- `tests/test_watchdog_keepalive.py` runs the patched functions and the real watchdog core against an RGU model. It covers:
  - an hour of stream with no RGU access;
  - the normal feed and a freeze reset afterwards;
  - an opener during the stream;
  - the backstop;
  - sleep on both sides of the stream's end.
- Cost: a hard freeze during 24-bit playback needs a power-button reset instead of the watchdog's warm reset. Wi-Fi, where
  the earlier freezes came from, is already held off then.

## Open

- The fixed kernel on the player, a listening test at Master 190-220, and a run of some hours.
- The stream runs about +170 ppm fast: the hold writes assume 5.196 M writes/s exactly. The driver measures each run, so
  it could trim them.
- 96 kHz through GPIO-DMA would need at least 6.1 M writes/s (16-bit) or 9.2 M (24-bit) against the 5.2 M measured. It is
  open only if a faster clock for the always-on bus path turns up.
- The lab modules and the microphone scripts used here are not in the repository.
