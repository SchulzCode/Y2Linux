# Using the CS43131's range through the 16-bit MT6582 pipe (research, 2026-11-26)

<!-- knowledge-base-scope: retained-research-/-scoped-evidence -->
> **Research record.** Dated measurements from one unit; the branch `hires-24bit` holds the shelved 24-bit path.

Status: research, with measurements on the player added later in the page (the GPIO-DMA sections at the end; the 24-bit
stream is shelved, see the last section). Early figures marked "simulated" or "expected" still need
the host simulation (step 2) or a device test.

## What is closed

The Y2Linux record (`Y2Linux/docs/validation/Y2-HIGHRES-AUDIO-COMPLETION.md`, session 3) shows by measurement that the
MT6582 AFE reads DL1/DL2 as 16 bits per channel, every interconnect output is rounded to 16 bits, and the second I2S
serializer sends the 16 bits followed by 16 zero bits in a 32-bit slot. No memif-to-serializer bypass exists.

The CS43131 datasheet (DS1155F2) does not open a second way in:

- ASP, slave mode: SCLK up to 24.58 MHz; LRCK period (`xSP_LCPR`), channel location (1-SCLK steps) and channel size
  (8 to 32 bits) are programmable; TDM up to 4 channels (Tables 4-6, 4-7; sections 4.9.5 to 4.9.8).
- A 32-bit word made of two adjacent 16-bit SoC words needs the SoC LRCK period to be twice the word pair. With WLEN=16
  the SoC LRCK period is 32 BCLK, so that gives one **mono** 32-bit word per frame. With WLEN=32 every 16-bit payload is
  followed by 16 zero bits. No stereo 24-bit framing exists on this wiring.
  **Corrected 2026-11-28** (section "Two 16-bit words per sample"): with the DAC's LRCK taken from the I2S input block on
  GPIO44 (mode 3, master, phase_shift_fix), stereo 24-bit framing exists and decodes, but only at 32 kHz.
- DSD and DoP need 176.4 kHz PCM frames or a 2.8224 MHz clock (section 4.10, Table 4-10), and XSP/DSD use their own pins
  (SDIN2/SCLK2/LRCK2). The SoC sends at most 48 kHz frames (1.536 Mbit/s of payload at WLEN=16) and only GPIO43/44/46 are
  known to reach the DAC.

## What 16-bit input costs (datasheet, HPOUT, 32 ohm, OUT_FS 01 = our Low level)

| | 24/32-bit input | 16-bit input |
| --- | --- | --- |
| Dynamic range, A-weighted | 125 dB | 97 dB |
| THD+N at 0 dB | -110 dB | -94 dB |
| THD+N at -20 dB | -92 dB | -74 dB |
| THD+N at -60 dB | -62 dB | -34 dB |

The 16-bit rows include one LSB of triangular dither (footnote 2 of the table). Idle channel noise of the analog stage is
0.55 uV A-weighted at any digital volume. At OUT_FS 11 (our High) the 24-bit dynamic range is 130 dB.

## The way around the consequence

The digital volume (0 to -127 dB, 0.5 dB steps, "nondecimating", soft ramp about 1 dB/ms with `PCM_SZC` = 2) acts inside the
DAC, after the 16-bit input. So a boost before the 16-bit conversion followed by the same attenuation in the DAC leaves the
loudness unchanged and lowers the 16-bit quantization noise by the size of the boost, relative to the music.

1. **Volume in the DAC** (issue #157, branch `wired-dac-volume-and-dither`): already makes the attenuation of everyday
   listening volumes act after the 16-bit stage.
2. **Gain-ranging**: boost quiet passages by G (lookahead, 0.5 dB steps, capped) and attenuate the DAC by volume + G, the
   Master write scheduled for when the block plays (`AudioSink::delay()`), raising the DAC level only after the software
   gain has fallen. Expected ceiling: the DAC's own 125 dB (about 20.4 bits) in quiet passages.
3. **Noise-shaped requantization**: moves the 16-bit noise out of the 2 to 5 kHz region. Expected: roughly 6 to 12 dB lower
   A-weighted noise at 44.1/48 kHz.
4. **96 kHz probe** (rate codes 0xB to 0xE on the I2S out): no bits, but room for stronger shaping if it works. Result: it does
   not work, see below.

What this cannot do: a loud passage keeps THD+N of about -94 dB (the 16-bit limit, masked by the music), and a quiet detail
sounding together with a loud peak keeps the 16-bit floor. There is no bit-perfect 24-bit path.

## Simulation result (2026-11-27, `scripts/dac-range-sim/`, output `run-2026-11-27.txt`; simulated, not measured)

Model: 16-bit TPDF-dithered pipe, ideal DAC attenuator, white analog floor at -125 dBFS A-weighted (datasheet, Low level).
A-weighted error relative to the ideal output:

| Case | vs today (software volume) |
| --- | --- |
| DAC volume (#157), volume -30 dB | error -123.5 dB instead of -98.7 dB: **25 dB better**, 1.5 dB above the DAC's own floor |
| Noise shaping, designed against A-weighting | 1.4 dB at volume 0, nothing at volume -30 (floor-limited). My first estimate of 6 to 12 dB was wrong |
| Noise shaping against the hearing threshold | 17.6 dB lower in the threshold-weighted sense, but 16 dB more total noise power and +10.7 dB A-weighted |
| Gain-ranging, DAC change exactly in step, volume 0 | 16 to 26 dB better on steady quiet material, 7 dB on a fade |
| Gain-ranging, volume -30 | at most 1.5 dB better (already at the floor from the DAC volume alone) |
| Gain-ranging, DAC change 5 ms late | **worse than not ranging** for signals above about -45 dBFS (error -76 dB vs -99 dB at -30 dBFS) |

Why late is so bad: a 0.5 dB step is a 6 percent gain error, and the mismatch lasts as long as the I2C write is off. That is
an error proportional to the music, far above a 16-bit noise floor that sits 66 dB below it. To stay under the floor the
alignment would have to be within about 10 microseconds, which an I2C write from userspace cannot give. It only pays where
the music is already below about -65 dBFS, where the error is small in absolute terms.

Consequence: the DAC volume (#157) is the part that matters. The theoretical "20 bits" needs sample-accurate gain steps and
only applies at maximum volume. Gain-ranging is demoted to an optional extra for very quiet passages; do not build it before
the 96 kHz probe and a decision.

## 96 kHz probe result (2026-11-27, measured on the player)

Setup: player on kernel 6.18.56-y2linux-1.0.0-beta.9.3.39, PCM closed, headphone switch off, no headphones plugged in. The
`afe-lab` module with two local changes: rate codes up to 0xE accepted, and the I2S rate code set apart from the memif rate
code (source and raw log in `scripts/afe-96k-probe/`). It was built against the 9.3.35 kernel tree with the release string set
to 9.3.39 (the only kernel change between the two is `CONFIG_LOCALVERSION`; `CONFIG_MODVERSIONS=n`). The GPIO44 (LRCK) and
GPIO43 (BCLK) pads were sampled for 30 ms; every run restored all registers (`restore_ok=1`).

| `AFE_I2S_CON3[11:8]` | `AFE_DAC_CON1` memif code | BCLK edges | LRCK |
| --- | --- | --- | --- |
| 0x0 (8 kHz) | 0x0 | yes | 8.0 kHz |
| 0x9 (44.1 kHz) | 0x9 | yes | 44.1 kHz |
| 0xA (48 kHz) | 0xA | yes | 48.0 kHz |
| 0xA | 0xB or 0xC | yes | 48.0 kHz, but the DL1 monitor stays 0: no samples are fetched |
| 0xB, 0xC, 0xD, 0xE | 0xA | **none** | **none** |
| 0xB to 0xE | 0xB to 0xE (same code) | none | none |

The code fields store the value (read back as 0x0b0b to 0x0e0b), so the registers accept it. The serializer does not start with
0xB to 0xE, and the memif stops fetching with 0xB/0xC. The MT6582 has no 88.2/96/176.4/192 kHz mode on either block. Combined
with the 16-bit width, the output tops out at 48 kHz frames. Native 88.2/96 kHz playback and stronger oversampled noise shaping
are therefore not available; the app keeps resampling those files to 44.1/48 kHz.

Not tested: a different clock source for the I2S out (the code is just a divider choice in the BSP), and the first I2S out
(`AFE_I2S_CON`, pads for the on-board codec, not the DAC). Both need new source evidence first.

## Other ways to 96 kHz (2026-11-27; spec read, nothing measured beyond the probe above)

Source: MediaTek MT6582 Functional Specification v0.91 (sha256 7cf9294f..., the pinned file in Y2Linux
`docs/validation/evidence/highres-audio-completion/sources.json`), read in full as text.

**Option 1, a hidden enable in the AFE: no.** All three I2S output rate fields (`AFE_I2S_CON1[11:8]`, `CON3[11:8]`, memif
`DAC_CON1`) list 8, 11.025, 12, 16, 22.05, 24, 32, 44.1 and 48 kHz and nothing above; the features list says the same. The
top registers `AUDIO_TOP_CON0..3` hold only power-down gates (`PDN_I2S`, `PDN_AFE`, `pdn_dac`, ...), AHB/APB settings and an
`I2S_SOFT_RST`; none touches the frame rate. The probe above found that the unlisted codes start no clock at all. A blind bit
scan of undocumented bits was not done: no principled candidate, and writes into the audio block are not free.

**Option 2, another SoC block on the DAC's pads.** The three pads have these functions (spec, GPIO mode registers):

| Pad | Mode 1 | Mode 2 | I2S out mode |
| --- | --- | --- | --- |
| GPIO43 (BCLK) | PCM_CLK0 | DPI_D0 | 4 I2SOUT_BCK |
| GPIO44 (LRCK) | PCM_SYNC | DPI_D1 | 4 I2SOUT_LRCK |
| GPIO46 (DATA) | PCM_TX | DPI_D3 | 3 I2SOUT_DATA_OUT |

- **PCM interface:** the AFE PCM block runs 8/16 kHz frames (`PCM_MODE` selects the sampling rate), a Bluetooth/modem voice
  path. No path to hi-res audio.
- **SPI:** none of the three pads has an SPI function.
- **DPI (display parallel interface, 1400D000):** the only candidate. It scans a framebuffer out on a 12-bit bus in dual-edge
  mode (first edge `{R[7:0], G[7:4]}`, second edge `{G[3:0], B[7:0]}`), so D0/D1/D3 are G4/G5/G7 then B0/B1/B3 of each pixel.
  A framebuffer holding a pre-built I2S bit stream (BCLK = DPI clock, LRCK, DATA at any word length) would make the DAC see
  **true 24/32-bit I2S at 44.1 to 192 kHz**, bypassing the AFE and its 16-bit limit. Facts that decide whether it is worth it:
  1. The MT6582 has a **single display pipeline** (OVL, COLOR, BLS, then `DISP_OUT_SEL` bit 0 picks DSI or DPI0; the spec says
     "Supports single display output"). The Y2's screen is on DSI, so the DPI route could only run with the screen off
     (dark playback) and the pipeline handed back, with a gap in the audio, when the screen wakes.
  2. It needs a DPI driver (the tree only has a `DDP_COMPONENT_DPI0` stub in the DRM patch), the DPI PLL (`AD_DPICLK`,
     `hf_fdpi0_ck` mux), the MMSYS gate, a pad mux change on three pads, and a framebuffer ring refilled by the CPU.
  3. Memory traffic: one pixel per BCLK, about 25 MB/s at 96 kHz/32-bit slots, continuously, plus the PLL: the opposite of the
     power plan for dark playback.
  4. Blanking: between lines the data pins go idle; I2S framing would have to survive BCLK gaps. Unproven for the CS43131 ASP.
  5. The DAC's clock is asynchronous to any SoC clock here (its own crystal); the DPI clock would not be an exact 64 x fs.

Assessment: possible on paper, not built. Gain is real 24-bit input and native 88.2/96/192 kHz, but only with the screen
off, at a power cost, after a new display-block driver. The simulation says the DAC-side volume already gets within 1.5 dB of
the DAC's floor at everyday volumes, so the audible gain is small for the work.

## DPI probe result (2026-11-27, measured on the player)

Probe: `scripts/dpi-probe/y2_dpi_probe.c` (one-shot, snapshot/restore, no unload). It ungates the DPI clocks, muxes GPIO43/44/46
to mode 2 (DPI_D0/D1/D3), programs a 480x360 frame with 8/16/16 and 2/4/4 porches, turns on the DPI internal user-colour
pattern, reads `DPI_STATUS` (line counter) and samples the three pads. It does not touch `DISP_OUT_SEL`, so the screen keeps its
pipeline. All restores read back clean (`restore_ok=1` in every run).

| Condition | Result |
| --- | --- |
| Screen off (display PLL off) | pad mux and clock gates take effect, `OUTEN=1`, but the engine never starts: `busy=0`, line counter 0, pads low |
| Screen on | engine runs: `busy=1`, line counter advances about 40.5 kHz, three pads toggle |
| Pattern G4+B0 set (0x001001) | only GPIO43 follows: 89.5% high, gated at the line rate |
| Pattern G5+B1 set (0x002002) | only GPIO44 follows |
| Pattern G7+B3 set (0x008008) | only GPIO46 follows |
| G4 alone / B0 alone | GPIO43 toggles at the pixel clock, 50% duty: first and second edge carry the two halves |

The 89.5% duty matches the programmed timing (480 of 520 pixels per line, 360 of 372 lines). From the line rate and the
520-pixel line: **pixel clock about 21 MHz** with the display running.

So the pad path exists: with D0 = G4/B0, D1 = G5/B1 and D3 = G7/B3 of each pixel, a framebuffer can put arbitrary bits on the
DAC's BCLK, LRCK and DATA pads. What is still unproven, in order:
1. **Clock with the screen off.** The engine needs a clock that was not running. Likely the display PLL (the clock table lists
   `AD_DPICLK` as a hopping PLL output next to the MIPI PLL, "Display"); a driver would have to power it itself (MIPI TX
   PLL sequence, spec Table 48-1) and then undo it.
2. **Clock rate.** About 21 MHz now; BCLK for 24/32-bit audio is 64 x fs (2.8 to 12.3 MHz). With N pixels per bit period the
   clock must divide to the exact rate, or the PLL (an SDM, fractional) must be set for it, or the audio resampled to the
   rate the clock gives.
3. **Real data.** The pattern generator cannot carry audio: the pipeline (OVL, RDMA, then `DISP_OUT_SEL` to DPI0) must scan a
   buffer holding the bitstream, with DSI parked. Not tried.
4. **The DAC.** Whether the CS43131 accepts an I2S stream with gaps at the line blanking and an asynchronous clock. The only
   proof is a test tone heard from the DAC.

## DPI probe 2: own PLL with the screen off (2026-11-27, measured)

`scripts/dpi-probe/y2_dpi_probe2.c`, result in `probe2-result-2026-11-27.txt`. With the screen off and the MIPI PLL off, it ran
the kernel's own cold PLL bring-up (`phy-mt6582.c`, without releasing the DSI pad tie-low), then the same DPI pattern run, then
retuned the PLL feedback word live, then took the PLL down again. Refuses to run if the PLL is already on.

| Step | Feedback word (PCW) | DPI line rate | Pixel clock (x 520 px/line) |
| --- | --- | --- | --- |
| Stock | 52.0 (0x34000000) | 40.47 kHz | 21.0 MHz |
| Retuned live | 60.495 (0x3c7ea932) | 47.08 kHz | 24.5 MHz |

The ratio of the two line rates (1.163) equals the ratio of the words (60.495/52 = 1.163), so **pixel clock = 26 MHz x PCW / 64**,
fractional word included (7-bit integer + 24-bit fraction). Both runs: `outen=1 busy=1`, pads toggling, `restore_ok=1`, no
register left different, screen still off, player fine afterwards.

Consequences:
- The DPI clock runs from a PLL that a driver can own with the screen off: unproven point 1 is closed.
- The rate is tunable to any value: unproven point 2 is closed. Only two pixel clocks are needed. 24.576 MHz serves 48 kHz (8
  pixels per BCLK), 96 kHz (4) and 192 kHz (2); 22.5792 MHz (PCW 55.58) serves 44.1, 88.2 and 176.4 kHz the same way. Both are
  inside the range the retune just proved (VCO 1.35 to 1.57 GHz).
- Memory traffic is one 16-bit pixel per 2 half-clocks at 24.6 Mpixel/s, about 49 MB/s, constant.
- Still unproven: the display pipeline feeding a bitstream (OVL/RDMA to DPI0 with DSI parked), and the DAC accepting a stream
  with a short pause at each line's blanking. Both need a real stream and a test tone heard on the DAC.

## DPI probe 3: feeding the pads from the display pipeline (2026-11-27, NOT working yet)

Modules: `scripts/dpi-probe/y2_dpi_pipe9.c` (final of nine variants), `y2_mm_dump.c`; golden register dump of the kernel's own
screen-on path: `golden-display-registers-screen-on.txt`; last results: `pipe9-results-2026-11-27.txt`. All runs with the screen off,
PLL up as in probe 2, every register restored (`restore_ok=1` throughout), no hang.

Established:
- Programming lands: RDMA (memory mode: ARGB8888, size, address, pitch), COLOR bypass (same CFG_MAIN 0x2080 as the kernel), mutex
  MOD/SOF, `DISP_OUT_SEL` = DPI0 all read back correctly. The RDMA fills its FIFO from the buffer (`FIFO_LOG` 0x3ff).
- The kernel keeps the BLS clock gated and uses OVL layer 0 -> RDMA (direct link) -> COLOR; the mutex holds OVL|COLOR|RDMA.
  Replaying that with my buffer (OVL layer 0 on, `RDMA_CTRL` 0xc0, GMC thresholds, OVL reset pulse while disabled) was also tried.
- With the DPI's own pattern generator the three pads work (probe 1/2). With pipeline data the pads show leftover/underflow
  behaviour, independent of the fill (GPIO44 never goes high, even for white). The DPI checksum changed from 0 to small multiples
  of 0x100, the value a black frame gives.

**Root cause found (2026-11-27, later the same day): the DPI never delivers a frame-start (SOF) to the display mutex.**

The kernel's working state and my cold start have identical configuration registers: a full-range diff of MMSYS, OVL, RDMA, COLOR,
DPI, mutex, SMI larb0/common (only status/statistics differ), the same clock gates, DCM, power-domain bits (SPM `DIS_PWR_CON`
0x0d, status bit 3) and PLL. What differs is dynamic: with the DSI as frame source the mutex reports a register-update event after
a commit (status bit 0, `30000001`); with the DPI as frame source it never does (`30000000`), whatever I tried: SOF source value 2
or 0xa (edge select), `DPI_OUTPUT_SETTING` sync polarities, BG frame on/off, `DISP_OUT_SEL` 0 or 1, DPI running at full timing in
a warm system (`y2_sof_probe3.c`, `sof-test-results-2026-11-27.txt`). Single (software) mode works, and so does the DSI. With no
SOF the shadow registers of OVL/RDMA/COLOR are never committed and no frame starts, which is every symptom seen: FIFOs full, no
RDMA frame flags, OVL status unchanged, pad data that does not follow the buffer.

Correction to the earlier "replay on the live pipeline works" result (the stripes seen after switching the frame source to the
DPI): in those runs I had already pointed the OVL at my buffer through the kernel's own mutex handshake while the DSI was the
frame source, so the pipeline was running my frames before anything of mine was replayed. It then free-ran after the switch. What
those runs do show: the data path (OVL layer 0, ARGB8888, RDMA, COLOR bypass, `DISP_OUT_SEL` = DPI0) delivers my buffer bit-exactly
to GPIO43/44/46 (27/31-sample half-lines on BCLK, the top-half frame on LRCK, 60-pixel stripes on DATA), and the DPI can pace the
stream on its own; only the frame start and the register commit need another source.

Consequences:
1. Hi-fi mode cannot let the DPI timing master the pipeline. Candidate workaround: software frame start, single-shot mutex mode
   (it commits registers and starts a frame, tested), triggered once per video frame from the DPI's vertical blank (the pipeline
   then waits for the DPI's first active line, so the pixel phase stays aligned, if the trigger lands in the blanking window).
   Not built or tested. It costs one wakeup per frame (about 30 Hz).
2. Or the DSI as frame source (it works), with its video timing matched to the DPI's frame. They would run from the same PLL but
   different dividers, so frames would slip against each other. Not tested.
3. Whatever the frame start, the stream has gaps: at least the three-line vertical blanking per frame (about 190 us in the 44.1 kHz
   test) and 1.6 us per line, and the DAC's tolerance of them is still unmeasured. A first listening/DAC-error-flag test with the
   cold-start fixed was not possible yet: the DAC's I2C address is claimed by the kernel driver (`i2ctransfer -f` is needed to
   read `0xF0001`, the ASP early/late/no-LRCK flags).
4. The DAC is configured by the kernel for 16-bit samples and a 32-clock frame at 44.1 kHz (`ASP_SPSIZE`, `ASP_LCPR` = 0x1f). 24-bit
   needs these registers reprogrammed (datasheet example: `ASP_SPSIZE` 24 bits, `ASP_LCPR` 0x2f/0x3f).

Other results of this session: the display power domain is powered down at screen-off (SPM `DIS_PWR_CON` 0xff12, status bit 3 clear)
and a runtime-PM reference on the OVL device brings it fully up; the DPI pixel clock is 26 MHz x PCW / 64 and tunable (probe 2);
a software key press (evdev write of KEY_POWER to `/dev/input/event1`, 16-byte event layout) wakes and sleeps the screen.

## Software frame start works: the DAC accepts a stream from the display pipeline (2026-11-27, measured)

The DPI does not deliver a frame start, but software can: with the display mutex in single-shot mode, one trigger per video frame
(mutex off/on plus the commit handshake, fired when the DPI line counter reaches line 1 of its vertical blanking) commits the shadow
registers and starts the frame. Result in a true cold start (screen off, own power-up, own PLL):
- every trigger hits its line (busy-poll on `DPI_STATUS.V_COUNTER`, interrupts off for the last ~1 ms before the line), and the mutex
  reports a register-update event for each; blanking can be as small as 1 pixel horizontally and 1+1+1 lines vertically, and the
  trigger line 0, 1 or 2 all work;
- the stripe test frame appears bit-exactly on the three pads (`scripts/dpi-probe/y2_dpi_softd.c`);
- limits found: line width up to 640 pixels (720 and wider fail), frame height up to 960 lines (1020 fails; maybe a buffer-size limit
  near 2.5 MB), memory buffer at most 4 MB contiguous (`dma_alloc_coherent`);
- the DAC check: Interrupt Status 2 (`i2ctransfer -f -y 1 w3@0x30 0x0f 0x00 0x01 r1@0x30`: ASP LRCK error/early/late/no-LRCK) reads 0x00 while
  the stream plays, for silence and for a 1010 Hz tone, over 40 s (`tone-final-result-2026-11-27.txt`). The DAC takes the 22 ms video
  frames with their 3-pixel line gaps and 3-line (about 70 us) frame gaps.

What the stream has to look like (found by getting the flags wrong first): the kernel sets the DAC for 16-bit samples in 32-bit
slots, so 64 BCLK per frame and 32 per LRCK phase (`ASP_LCPR` 0x1f counts clocks per phase). A 16-clock phase raised all the flags
(early, late, no-LRCK, error), whatever the edge alignment. One audio frame per video line (512 pixels at 22.5792 MHz, 8 pixels per
BCLK cell) keeps every line boundary where LRCK is already low; a boundary while LRCK is high glitches it low for 3 pixels.
`scripts/dpi-probe/make_i2s_stream.py` builds the frame; `tone-final.sh` plays it.

Not yet checked: whether the tone is audible and clean (only the DAC's own error flags were read; no analog measurement is possible
here), whether the 22 ms frame gaps are audible, 24-bit words (needs the DAC's ASP size and period registers reprogrammed) and higher
rates, the CPU cost of the busy-wait trigger (about 5 percent of one core at 45 frames per second), and the power cost.

More robust options for the final design (not built): trigger from the DPI vsync interrupt (or an hrtimer in hard-interrupt context)
instead of busy-waiting; find why the DPI sends no frame start (a missing enable bit is possible); a proper DRM DPI driver would
need the same software start.

## Plan and state

Approved plan: `~/.claude/plans/research-hard-the-dac-shimmying-tarjan-of-ebe6a0ed-e053-4ab3-9aa2-1a2b68d2b07e.md`. No
analog recording equipment is available, so benefits are host-simulated plus listening. Nothing goes upstream without the
draft being shown first.

## Display-pipeline stream: the DAC stays silent (measured with the Mac microphone, 2026-11-27)

Listening by ear was unreliable, so the tests now record with the Mac microphone and measure the 1 kHz band and the
broadband level per window (reference tone ≈ 47 dB in band; room floor ≈ −12 dB).

- Normal playback tone: clearly measured. Display-pipeline sine (clean start, clocks owned by the DPI before the stream
  starts): silent (−9 … −14 dB), ASP status flags clean.
- Pad ownership: taking over GPIO44 (LRCK) or GPIO43 (BCLK) alone, or holding any single pad low, while the AFE plays a
  tone: only the expected effects; the DAC does read GPIO46 as data (DATA-only noise is audible over AFE clocks).
- Sweeps with random payload (BCLK phase 0–7 × LRCK delay 0–7, 64 variants) and sine (16 phase/shift variants): silent
  except isolated bursts (nq01, nq02, nq77, tq0 at 30–41 dB broadband) that did not repeat as a sustained tone: they look
  like pops, not decoded audio. A 6 s run of the best candidate (BCLK rising at pixel 0, LRCK/DATA one pixel later,
  MSB at BCLK 1) gave only short bursts, no 1 kHz tone.
- Still open: the DAC does not decode a stream whose BCLK/LRCK come from the DPI, although the flags are clean. Untested:
  pixel-clock offsets (0x37ec95eb, 0x37684304), gapless clocks between software-started frames (frames_ms 30 vs ≈22 ms
  frame leaves gaps), pad drive strength and slew.
- Also ruled out (2026-11-27, Mac mic): software frame period 22–30 ms (clock gaps between frames), and pixel clocks that
  make LRCK exactly 44.1 kHz for the 515-pixel lines (22.65–22.72 MHz): all silent. Mic clips were deleted afterwards.
- Pad drive strength (2026-11-27): GPIO43/44/46 are pads PCM_CLK/PCM_SYNC/PCM_TX, drive field `pcm_conf` at 0x10005B10
  bits 11:8 (0 = 4 mA, 1 = 8, 2 = 12, 3 = 16 mA; spec "DRV_MODE1"), reset value 0. Raised via the lab module
  `scripts/dpi-probe/y2_gpio_rw.c` (GPIO block only, read/modify-write) to 1, 2 and 3 with the `tq0` stream and with
  `nq77`/`w64t`: still silent (1 kHz band −12 … −0 dB, no tone), value restored to 0 afterwards. Drive strength is not
  the cause. Left: edge timing the DPI cannot shape (no slew control in the spec), or the DAC needing something the DPI
  stream lacks that the AFE provides (e.g. a continuous, gap-free BCLK; the 3 blanking pixels per line stretch one BCLK
  period per audio frame; a wider frame with blanking multiple of 8 pixels would remove that, untested).
- Method and scripts: `scripts/dpi-probe/mic-tests/` (recrun.sh records 32+ s with the Mac mic, analyzers print
  tone/noise/quiet per window); every table above came from those runs.

## It works: the DAC decodes the display-pipeline stream (2026-11-27, Mac mic)

The line-length test with 8 px blanking produced the first audible, measured tone from the DPI-generated I2S.

- Geometry: hsize 512, `hpw=2 hfp=3 hbp=3` (8 px blanking, line = 520 px = 65 BCLK cells of 8 px), vsize 960, blanking
  pads low; the 65th cell has no BCLK pulse, so the clock stays on a regular 8 px grid with one pulse omitted.
  Pixel clock for LRCK = 44.1 kHz at 520 px/line: 22.932 MHz, `pcw=3872d0e5`. Stream `g1` (line starts with the R phase,
  gap after the L phase) and `g2` (line starts with the L phase) both play; builder `mic-tests/make_gap_streams.py`.
- Result: 1 kHz band 57 dB (g1) and 52 dB (g2) against 47 dB for the normal reference tone; harmonics −39 … −59 dB below
  the fundamental in g1. Peak at 1004 Hz (mic reads the 2 kHz reference 0.1–0.2% high), expected 1010.6 Hz: the actual
  LRCK is about 0.7% below the 44.1 kHz the PLL word promises, so the real pixel clock is a bit lower than 26 MHz × PCW/64
  suggests (not yet calibrated). The same streams at pcw 37945ea6 (22.579 MHz, LRCK about 43.4 kHz) stay silent: the
  DAC needs LRCK within about 1% of 44.1 kHz. g2 at that clock: silent.
- What mattered earlier: the 515 px lines (3 px blanking) stretched one BCLK period per audio frame and put the nominal
  LRCK at 43.85 kHz; neither the 22.711 MHz fix nor drive strength helped alone. With the 8 px (1 cell) blanking the
  LRCK/BCLK relation is clean. Which of the two (cell-aligned gap vs rate) is decisive is not separated yet.
- Open: calibrate the pixel clock to exactly 44.1 kHz (measure LRCK with the pad sampler), sustained run (minutes), 24-bit
  path (DAC regs for 24/32-bit slots need a 32-BCLK-per-channel payload, which the DPI buffer can now carry), other
  rates (48/88.2/96 kHz), robust frame trigger without gaps, power cost, integration (screen off, hi-res files only).

## Clock calibration and a 5-minute run (2026-11-27)

- **The DAC accepts LRCK only in a narrow window.** Sweeping the PLL word (g1 stream, 520 px lines) around `pcw=3872d0e5`
  (factor 1.000): plays at 0.998, 0.999, 1.000, 1.001, 1.002; silent at 0.996, 0.997, 1.003, 1.004, 1.006 and below. The
  window is about ±0.25% and `3872d0e5` is in its middle, so it stays the calibrated value. Moving the clock +0.6% to make
  the nominal LRCK exactly 44.1 kHz (`38ca3e51`) gives silence.
- **Pitch tracks LRCK**: mic-corrected 1002–1005 Hz instead of 1010.6 Hz, i.e. the stream plays at about 43.8 kHz (0.6–0.7%
  below 44.1 kHz) and follows the pixel clock inside the window (+0.28% over the window). So the DAC does not resample: audio
  has to be resampled to the actual LRCK, or the window has to move (DAC clock/sample-rate registers, not yet tried:
  the window centre being 43.8 kHz instead of 44.1 kHz suggests the DAC's own reference or ratio differs from what we
  assume).
- **5-minute run** (`mic-tests/long5c-run.sh`, soft=13750 frames at 21.8 ms): 13750/13750 frame triggers hit line 1, 301 s of
  wall clock, sound present the whole time (the Mac recording itself lost about 30 s of audio, so the mic only covers
  272 s: level steady within 1 dB, no dropout in the recorded part, pitch 1001.7–1002.7 Hz). Independent check: DAC status
  register 0xF0001 (read-clear every 20 s) reads 0x68 = ASP_ERROR + ASP_LATE + ASP_NOLRCK in 12 of 15 polls, so the DAC
  does see clock irregularities during playback. Likely cause: the clocks stop and restart at each software-started video
  frame (every 21.8 ms, 45.8 Hz) and the 65th-cell gap. It still plays, but this is not a clean stream.
- **Quality** (same recording, same volume, spectrum relative to the tone, mic-limited): non-tone power 200–900 Hz −18.5 dB
  (AFE path −20.5), 1.1–3 kHz −13.1 dB (−20.9), 3–8 kHz −22.6 dB (−34.5): the display-pipeline output carries roughly 8–12 dB
  more noise between 1 and 8 kHz. Sidebands at the 45.8 Hz frame rate were not separable from the mic noise.
- Next: avoid the per-frame restarts (continuous DPI running: needs SOF or a repeating hardware trigger; or a longer frame so
  the gaps are rarer), clear the flags, then 24-bit slots.

## Continuous clocks: what was tried (2026-11-27)

Goal: stop restarting the display pipeline every video frame (46 per second at 960 lines), which pauses BCLK/LRCK for the
vertical blanking and is the suspected source of the DAC flags (0xF0001 = 0x68: LRCK error/late/no-LRCK) and the extra noise.

- **Hardware SOF from the DPI does not work.** Mutex SOF source 2 (DPI) with SOF timing bit set (`sof=10`: SOF at the rising
  edge of vsync) and clear (`sof=2`), crossed with DPI output polarity/mask settings (VSYNC_POL, HSYNC_POL, DE_POL, VS_MASK):
  RDMA never reports frame start/end, the DPI FIFO underflows. The DPI itself runs: DPI_INTSTA = 0x7 (vsync, VDE falling edge
  and underflow all seen), its line counter advances. Only the signal to the mutex/pipeline is dead (module
  `y2_dpi_softf.c`, new params `os=` DPI_OUTPUT_SETTING and `dcon=` DPI_CON).
- **Restart rate matters a lot.** Same stream cut to 480 and 240 lines per video frame (92 and 183 restarts per second):
  completely silent, while 960 lines (46 per second) plays. A 1920-line frame (3.9 MB) does not run (the 960-line height limit
  is real), so halving the restart rate is not possible this way.
- **Vertical blanking length does not change the flags** (3, 2 or 1 blank lines all read 0x68 during playback).
- **PCM_AMUTE (0x90003 bit 3) is not involved** (it only mutes after 8192 static samples).
- The DAC runs from its crystal (22.5792 MHz, MCLK_SRC_SEL crystal) and not from SCLK, so the accepted-LRCK window (±0.25%
  around 43.8 kHz) is something else in its ASP/rate logic: not understood yet.
- Environment note: after about 16:00 the Mac mic hears the player about 25 dB quieter than before (input volume 72 now);
  fixed level thresholds in the scripts missed the tone, relative thresholds work.

Where this stands: a stream with restarts at 46 Hz plays but is not clean. Fully continuous clocks need the pipeline to start
frames by itself, which the DPI/mutex path does not do on this chip as configured. Remaining options: find what blocks the
SOF event (undocumented gate, or DSI as SOF source with its own timing), or move BCLK/LRCK to a continuous source and use the
display pipeline for DATA only (needs a synchronous relation between two PLLs, which we do not have).

## DSI as the mutex start-of-frame source (2026-11-27)

Goal: get continuous frames without a software restart per frame by letting the DSI block (video mode, its own line and frame timing)
supply the mutex SOF (`DISP_MUTEX0_SOF` = 1). Lab modules `y2_dpi_softg` .. `y2_dpi_softq` (scripts/dpi-probe), read-only dump module
`y2_dsi_dump3`, run script `mic-tests/dsi-run.sh`. All runs with the screen off, silent (no speaker, no mic).

What works:
- The DSI block can be driven from the lab module and runs video frames on its own. With the firmware's own configuration (2 lanes,
  sync-pulse mode, 480x360, `VSA/VBP/VFP = 8/60/60`, `HSA/HBP/HFP_WC = 0x14/0x227/0x230`, `PS_WC 0x5a0`, `HSTX_CKLP_WC 0x5a0`,
  `VM_CMD_CON 0x21`, PHY TIMCON0..4 `0e060303 120f040c 0e100000 00061202 00023000`, clock lane HS via `PHY_LCCON = 1`, MIPI TX lane
  words `0x821/0x401/0x101`) the DSI state-debug registers (+0x148..0x16c) read as in the running firmware, and a fast sample of
  `DSI_STATE_DBG7/8` shows lines of 29.1 us and a frame period of 14.194 ms (488 lines, 70.45 Hz at the lab PLL word 0x3872d0e5;
  the firmware's PLL word 0x34000000 gives about 65 Hz, which is what its vblank counter shows).
- Touching the DSI block before the MIPI PLL runs hangs the bus (the first run froze the player; it rebooted itself). Rule: map and read
  DSI registers only after `pll_prepare`.
- DSI needs a lane enabled (`TXRX_CON LANE_NUM`) and the clock lane switched to HS (`PHY_LCCON = 1`) to run its video timing at all; with
  `dl=0` it stays in a fixed state with no frames. With lanes on and the panel unprepared there is no contention error once the lane
  analog words (`ml=1`) are set.

What does not work: the mutex never sees the DSI frame start.
- With `sof=1` (and `sof=9`), RDMA never starts a frame: RDMA FIFO level stays `0x3ff` (about `0x0d` when frames flow, as in the
  software-trigger mode and in the firmware), the mutex INTSTA update bit 0 is never set (it is set in software-trigger mode and in
  the firmware), OVL INTSTA stays 0. Same with DPI off, DSI started before the pipeline, mutex re-enabled after the DSI start, output
  routed to DSI (`DISP_OUT_SEL = 0`) or DPI, geometry matched to the DSI (480x360) or the audio frame (512x960).
- A register-for-register comparison of the live firmware (screen on) and the lab state (MMSYS, OVL, RDMA, COLOR, DPI, MUTEX, DSI,
  MMSYS clock gates and DCM, SPM domain bits, MIPI TX) shows only trivial differences (two extra ungated clock bits, MIPI TOP_CON bit 11, the PLL word,
  RDMA/OVL interrupt enables, color tuning regs 0x404/0x408/0xf08, the OVL fetch address). So the SOF routing is not controlled by
  anything in these register sets. What is left is state the lab flow does not reproduce: the firmware's command-mode to video-mode
  switch of the DSI, clock-framework rates (mm/dsi/dpi clocks), or a reset sequence.

Conclusion: both hardware SOF sources (DPI and DSI) stay dead from the lab module. Continuous frames still need a software start per frame.

Last DSI attempt (module `y2_dpi_softr`, `dcmd=1|2`): a firmware-style command stage first (DCS NOP through the command queue in command mode; the
command-done flag arrives, so the command engine works), then the switch to video mode and start, with and without a DSI reset in between,
with the DSI started before or after the pipeline. Result unchanged: RDMA FIFO stays `0x3ff`, no mutex update event. The DSI route is closed.

## Second pass (2026-11-27, evening): 48 kHz on the crystal, and why the DPI route is parked

Sources read this pass: the full CS43131 DS1155F2 text (the Cirrus PDF is encrypted; macOS PDFKit extracts it:
`osascript -l JavaScript -e 'ObjC.import("PDFKit"); $.PDFDocument.alloc.initWithURL($.NSURL.fileURLWithPath("<pdf>")).string.js'`),
the MT6582 spec text from the earlier session, Google's MT6582 BSP (`android.googlesource.com/kernel/mediatek`, commit 53aba21e,
`dispsys/mt6582/ddp_path.c`, `video/mt6582/dpi_drv.c`), Linux v6.18 `sound/soc/codecs/cs43130.{c,h}`.

### 48 kHz does not need the codec PLL (datasheet), and it plays (measured)

Everything on the Y2 assumed 48 kHz needs the CS43131 PLL (Y2Linux `y2_clk_get` refuses rates the crystal does not divide, the AFE
offers 44.1 kHz only, Reborn `WIRED_RATE = 44_100` with a test asserting `22_579_200 % rate == 0`). The datasheet says otherwise:
- Table 4-6 (serial port clock generation) lists for MCLK_INT = 22.5792 MHz: 32, 44.1, 48, 88.2, 96, 176.4, 192 and 352.8 kHz,
  48 kHz with N/M = 20/147 at 64 SCLK per frame. Upstream `cs43130.h` carries the same entry (`cs43130_64_clk_gen`
  `{22579200, 48000, {20, 147}}`); only upstream's `CS43130_MCLK_22M % rate` test sends 48 kHz to the PLL.
- Table 3-6 (wideband flatness mode) is characterized at **192 kHz with MCLK_INT = 22.5792 MHz from the crystal**, 123 dB DR.
- The PLL reference can only be the XTI/MCLK pin (§4.6, §4.7.1), so the DAC cannot lock to SCLK; the I2S out of the MT6582 is
  "master output mode only" (spec §53.2), so the DAC cannot be the clock master either.

Device probe (`scripts/rate48-probe/`, player on kernel 9.3.39, Reborn 9.3.40, speaker route, Master -15 dB, Mac microphone).
Lab module `y2_rate48.ko` switches a running 44.1 kHz DL1 stream to rate code 0xA in `AFE_DAC_CON1[3:0]`, `AFE_IRQ_CON[7:4]` and
`AFE_I2S_CON3[11:8]`; `rate48.sh` reprograms the DAC over I2C (mute, HP down, ASP down, `SP_SRATE` 0x1000B = 2, `ASP_NUM` 20,
`ASP_DEN` 147, pop-free power-up per Example 5-5, unmute). MCLK_INT stays on the crystal (0x10006 = 0x04), PLL never started.
Test tone 997 Hz, -12 dBFS, generated for 48 kHz and sent as a 44.1 kHz stream (914 Hz until the switch).

| Section (run 2) | Pitch | Tone dB | Harmonics | 200-900 Hz | 1.1-3 kHz | 3-8 kHz | DAC status 2 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| A: 44.1 kHz reference file | 997.0 | 50.1 | -49.0 | -29.5 | -33.3 | -42.0 | 0x00 |
| C: AFE 48 kHz, DAC still set to 44.1 kHz | 997.0 | 50.1 | -48.8 | -29.2 | -33.3 | -41.5 | 0x00 |
| D: AFE and DAC at 48 kHz (crystal) | 997.0 | 50.1 | -49.4 | -29.8 | -33.4 | -42.1 | 0x00 |

(Bands are non-tone power relative to the tone, harmonic bands excluded; mic and room limited, so they only catch gross faults.)
Run 1 gave the same numbers. A 5-minute run of D (`results/run5min-*`): status 2 read-clear every 20 s, 0x00 at all 15 polls; pitch
996.5-997.4 Hz; median tone/bands equal to the reference; 10-ms high-frequency click scan 0.68 % of blocks above 4x median vs
0.78 % in the reference. One 0.9-s broadband event at 82 s (tone dipped up to 3 dB, no dropout, no DAC flag), cause unknown, most
likely a room sound.

Findings:
- **48 kHz plays on the crystal, no PLL**, with no measurable difference from 44.1 kHz at this mic's resolution. This removes the
  reason for converting every 48 kHz-family file to 44.1 kHz.
- **The DAC follows the incoming rate by itself** in slave mode: section C (SP_SRATE still 44.1 kHz) already played the 48 kHz
  stream at the right pitch with clean flags. So the earlier "LRCK window of +-0.25 %" in the DPI tests was not a DAC rate
  window; it came from the DPI stream structure.
- The DAC's I2C write format has a pad byte after the 24-bit address (`w5@0x30 a2 a1 a0 0x00 val`); a 4-byte write is ignored
  silently. Reads work without the pad (`w3 ... r1`). Earlier notes only ever read.
- Pin map (`gpio-dump-2026-11-27.txt`, read-only): GPIO43/44 mode 4 (I2SOUT_BCK/LRCK), GPIO46 mode 3 (I2SOUT_DATA_OUT),
  **GPIO45 mode 3 = I2SIN1_DATA_IN** (an input LK sets with the I2S group; it reads high, unused), GPIO47 GPIO with pull. No pad
  besides these three carries an audio function, and the DAC's SCLK2/LRCK2/CLKOUT wiring stays unknown (no schematic, no FCC
  filing for the Y2; grantee 2A6DB lists Y1, G1, G5, D1 only). Native DSD needs SCLK2/LRCK2 (DSDA shares SDIN1); DoP needs
  176.4 kHz frames. Both out.

### Why the DPI route is parked (analysis, not new measurements)

The DPI drives the pads low in its vertical blanking (at least 1+1+1 lines) in every video frame, however the frame is started.
With frames of at most about 960 lines that is a clock gap 46 times a second whether software or a hardware SOF starts the frames,
which fits "3, 2 or 1 blank lines all read 0x68". A working hardware SOF would therefore not have removed the noise. Not tried and
left for a possible reopening: SOF values 3..7 (mainline MT2701 uses 3 for DPI0, but the MT6582 BSP itself writes 2), the BSP's
dead-code hint MMSYS 0x060 = 0x8 ("DPI src clock"), and the one geometry that cuts the gap rate about tenfold (1 pixel per BCLK
cell in dual-edge mode, 640-pixel lines = 10 audio frames per line, pixel clock = 64 x fs). Even then the low 8 bits could not be
shown audible without analog measurement gear. User decision 2026-11-27: park it, do native 48 kHz.

### Native 48 kHz implemented and played end to end (2026-11-27, late evening)

Code (commits on branch `wired-48k`):
- Y2Linux `ad806676`: `y2_clk_get` accepts 48000 and keeps the crystal (the PLL is still never used); AFE offers 44.1 and 48 kHz;
  `pcm_contract` and the audio capabilities list both rates; `tests/test_codec_clock.py` checks 48 kHz runs on the running crystal
  with no PLL work and that 32/96/192 kHz are still refused.
- Y2Reborn `1a4f789` (contract sync) and `d3b1c9a`: `crates/reborn-audio/src/wired_rates.rs` (`wired_rate()`: 48 kHz for the
  multiples of 8 kHz, 44.1 kHz otherwise; remembered fallback to 44.1 kHz when a kernel refuses 48 kHz), `AlsaSink::plan_for`,
  `SinkSpec::fits_source`; a kept sink and a gapless join only within one family, a reopen at a family change.
- Gates: Reborn fmt/clippy/tests/ratchet green; Y2Linux gate green except the known container-only failures (the transfer test
  and 42 golden cases that fail identically on untouched `origin/main`: host disk `capacity_state`, `utc_offset_minutes`).

On the player, current kernel (9.3.39, 44.1 kHz only): a 48 kHz MP3 falls back to 44.1 kHz once per run (`plan_failed` -22, then
`wired_rate_fallback`), later 48 kHz tracks do not retry.

Test kernel: the player's 9.3.39 kernel source plus only the three audio files, built with the project's `run.py` in the cached
build environment (the official 9.3.39 lock pins Alpine packages the mirror no longer serves; the cached one has LLVM 22.1.3-r1
instead of -r0). The unmodified rebuild is not byte-identical to the official kernel (same size, version string and timestamp,
7.5 % of words differ), so the test kernel is "same source, same compiler version, newer packaging revision". It was packed with
the player's own ramdisk and DTB by `tools/build/bootimage.pack` (the original BOOTIMG round-trips byte-exact) and written with
mtkclient (`wo 0x2900000 0x1000000`, BOOTIMG only; on Linux the partition is `/dev/mmcblk0` at 0x1D80000; the running kernel may
not write it). Original BOOTIMG: `backups/bootimg-2026-11-27/bootimg-before-48k.img` (sha256 1bb91dab...); test image
`builds/test-bootimg-48k/` (sha256 22910e90...). Readback after boot matched.

Results with the test kernel:
- ALSA opens 44.1 and 48 kHz (96 kHz requests negotiate to 48 kHz). The real driver programs the DAC exactly as the lab did:
  `SP_SRATE` 2, N/M 20/147, `0x10006` = 0x04 (crystal); the full register cache differs between 44.1 and 48 kHz only there.
- Mic, speaker route, 997 Hz, segments 48/44.1/48/44.1 kHz interleaved: H2 -55.5..-56.0 dB, H3 -58.9..-60.2 dB, rest -28.8..-29.1 dB
  re tone in all four (an earlier single pair showed H2/H3 about 10 dB higher during the 48 kHz part and drifting over seconds;
  the interleaved repeat did not, so it was the room or the position, not the rate). DAC status 2 0x00 during playback.
- Reborn: Kraftwerk 48 kHz MP3 plays at 48 kHz with no resampling ("no rate/channel resampling", `audio_resamples` 0) and joins the
  next 48 kHz track gaplessly (no reopen). In "Haus der Lüge" (44.1 kHz tracks around one 48 kHz track) the sink reopens at each
  family change, about 0.7 s from drop to start; `next_track_other_rate` logged; crystal stayed up (`errors=0 cycles=0`).
- Two xruns in about 25 stream starts this session, both about 0.45 s after a fresh open, at the moment the decode thread
  publishes the cover (one on the old kernel at 44.1 kHz). Ten further fresh opens (five per rate) gave none. Sporadic, not tied
  to the rate; the family change only adds stream starts.

The library on this player is 44.1 kHz FLAC/MP3 plus 134 MP3 at 48 kHz (Kraftwerk, Einstürzende Neubauten), so after this change
nothing in it is resampled any more.

### Phase 3: the resampler (host, FFmpeg 9.0.1 `aresample` defaults = swr defaults Reborn uses; float in and out)

| Conversion | 20 kHz tone | Ultrasonic tone folded back | THD+N, 997 Hz at -1 dBFS |
| --- | --- | --- | --- |
| 96 -> 48 kHz (new path for 24/96) | -0.04 dB | 30 kHz -> 18 kHz at -106.4 dB | -146.3 dB |
| 192 -> 48 kHz (new path for 24/192) | -0.04 dB | 60 kHz -> 12 kHz at -111.9 dB | -147.2 dB |
| 48 -> 44.1 kHz (old path for 48 kHz files) | -1.28 dB | 23 kHz -> 21.1 kHz at -19.9 dB | -108.7 dB |
| 96 -> 44.1 kHz (old path for 24/96) | -1.28 dB | 23 kHz -> 21.1 kHz at -19.9 dB | -121.6 dB |

So the integer decimations of the new path are clean with the defaults (everything below the 16-bit floor) and need no tuning.
The 44.1 kHz output filter is what costs: 1.3 dB down at 20 kHz and little rejection of content just above 22 kHz. Native 48 kHz
removes that for every 48 kHz-family file. It still applies to 88.2/176.4 kHz files and odd rates; a tuned 44.1 kHz filter
(larger `filter_size`, adjusted `cutoff`) would be the only resampler change worth considering, and none of those files are in this
library. Not built.

Open: listening by the user, the upstream issue (draft to be shown first), whether the test kernel stays (an OTA expects the
official BOOTIMG for root-only updates; restore = mtkclient `wo 0x2900000 0x1000000` with the backup).

## DPI reopened once: long lines, about 4.6 frame restarts per second (2026-11-27, night): negative, route closed

The one experiment left in "Why the DPI route is parked", run on the test kernel with the user's go ("96, 192 kHz, can we use them
now?"). Pass rule agreed beforehand: clean mic result and clear DAC flags; anything else closes the route.

Setup (`scripts/dpi-probe/y2_dpi_long.c`, built as `y2_dpi_long`/`long2`/`long3` against the test kernel tree; streams
`mic-tests/make_long_streams.py`; runs `mic-tests/long-run.sh`, `long-mic.sh`, `analyze-long.py`; logs `long-results/`):
- One pixel per BCLK cell: BCLK on one colour bit of the dual-edge pad (G4 or B0), LRCK and DATA held for the whole pixel.
  640-pixel lines = 10 audio frames, 960 lines = 9600 frames per video frame (the size limits found earlier), so 4.6 restarts
  per second at 44.1 kHz instead of 46.
- MIPI PLL post-dividers TXDIV0 = TXDIV1 = 2 divide the pixel clock by 8 at the same VCO. The module times the DPI line
  counter: 2,844,500 Hz measured for 2,844,491 Hz wanted, so `26 MHz x PCW / 512` holds exactly (the 0.7 % "slow clock" of the
  earlier tests was not the PLL).
- Software frame start as before, but the sleep is counted from the live line counter and interrupts are off for at most one
  line (226 us); softf's fixed sleep plus 96 ms guard missed triggers with 218 ms frames. 92/92 and 55/55 triggers hit.
- Pad capture: one GPIO read takes about 420 ns, so BCLK (2.84 MHz) only shows aliased; LRCK half-periods are 11.3 us (44.1 kHz).

Mic, speaker, Master -15 dB, same 9600-frame loop (996.84 Hz, -12 dBFS) through the AFE and the DPI, two recordings:

| Section | Pitch | Tone | Harm. 2-5 | 200-900 Hz | 1.1-3 kHz | 3-8 kHz | DAC status 2, steady state |
| --- | --- | --- | --- | --- | --- | --- | --- |
| AFE reference (4 sections) | 996.86 | 50.7-50.8 | -50.6..-50.9 | -31.4..-31.8 | -34.2 | -42.6..-43.0 | 0x00 |
| DPI 640 + 3 px lines, BCLK on G4 (2 runs) | 1001.40 | 48.6 | -46.9..-47.2 | -26.7..-27.2 | -26.4 | -38.6 | 0x00 |
| DPI 640 + 3 px lines, BCLK on B0 | 1001.38 | 48.7 | -47.1 | -27.2 | -26.5 | -38.4 | 0x00 / 0x78 |
| DPI 636 + 4 px lines (uniform 64-px frames) | 1001.38 | 48.6 | -45.1 | -27.3 | -26.0 | -36.3 | 0x50 every poll |

(dB re tone; mic and room limited. Switching the pads over reads 0x78/0x68 at the start and 0x50/0x60 at the end of every run.)

Findings:
- The DAC decodes the long-line stream in both BCLK half orders (G4 or B0 makes no difference), but it plays 0.457 % fast
  (as if about 44 of every 9600 samples were dropped per video frame) with 4-8 dB more noise and 4-6 dB more harmonics than the AFE.
- The horizontal layout is not the cause: uniform 64-pixel frames (the line blanking moved into a left phase's zero padding)
  give the same pitch and noise, and add an ASP flag because one frame per line then has 60 BCLK pulses. What both layouts share
  is the vertical blanking (3 lines, pads low, every video frame), the gap the parking analysis predicted. No layout removes it,
  frames cannot grow past 960 x 640 pixels, and 96/192 kHz would need 2x/4x the restarts per second.
- One missed trigger (a 218 ms clock stop) silenced the DAC for the rest of that run.
- The silent pre-runs (speaker and headphone switches off) read status 2 = 0x00 even across the pad switch-over, so with both
  outputs off the DAC does not report serial-port errors at all; those readings proved nothing.

Verdict: fails the agreed rule. The display-pipeline route is closed: the hardware gives 16-bit at 44.1/48 kHz frames, which the
native 48 kHz work above already uses. The three lab modules stay loaded on the player until its next reboot (idle, registers
restored, `restore_ok=1`); mic clips deleted after analysis.

## Two 16-bit words per sample (2026-11-28, measured on the player)

User's question: get past 16 bits by sending each sample as two 16-bit words. Player on the test BOOTIMG (9.3.39 kernel +
the 48 kHz audio files), Reborn cc462ef2, speaker route, Mac microphone. Tools in `scripts/two-word/` (README below).

### The arithmetic that decides it

The serializer (`AFE_I2S_CON3`, the spec calls it I2S4) carries 16 payload bits per LRCK half (session-3 pad capture), at
most 48 kHz frames (96 kHz probe): 1.536 Mbit/s on the one data pad. Two 16-bit words per channel in stereo need 64 bits per
sample: 2.82 Mbit/s at 44.1 kHz, 3.07 Mbit/s at 48 kHz; even packed 24-bit needs 2.12 Mbit/s. So "two words" is a bandwidth
question first: it fits only by lowering the sample rate, or with a faster serializer clock.

### Spec facts (MT6582 functional spec v0.91, re-downloaded, archive and PDF sha256 match `sources.json`)

- `CLK_CFG_3` bit 16 `clk_audio_sel`: 0 = f_f26m_ck, 1 = syspll1_d16 (1092 / 2 / 16 = 34.125 MHz). There is no audio PLL.
- GPIO44 mode 3 = `I2SIN1_LRCK` (IO), GPIO43 mode 3 = `I2SIN1_BCK0` (IO), GPIO45 mode 3 = `I2SIN1_DATA_IN`: the I2S *input*
  block has its own clock pads on the DAC's BCLK/LRCK nets. `AFE_I2S_CON` (that block): bit 0 EN, 1 WLEN, 2 master(0)/slave(1),
  3 FMT, 5 INV_LRCK, 7 inv_pad_ctrl, 28 I2SIN_PAD_SEL (0 connsys, 1 io_mux), 31 phase_shift_fix. Its rate is `AFE_DAC_CON1[11:8]`.
- `AUDIO_TOP_CON1` bit 1: soft reset for "4-wire I2S" (I2S_CON with I2S_CON1). I2S4 (CON3) is master-only.
- `PLL_HP_CON0` (0x10209014) = 0 on the player: no PLL is under FHCTL hopping/spread spectrum.

### T1: does the DAC join two consecutive serializer words? Yes (bit-exact placement)

Serializer at WLEN=16 (32 SCLK per frame, payload gap-free), DAC in TDM mode with a 32-SCLK frame (LCPR 32, LCHI 16, STP 0,
FSD 1 SCLK), one channel, `ASP_SPSIZE` matched to the channel size. Stream S_hi = 1 kHz at -6 dBFS in the L word, S_lo = the
same in the R word. Run 2 (`results/t12-run2-*`; run 1 is invalid: ffmpeg's avfoundation input dropped 17 % of the samples,
which led to the gap-free `record.py`):

| Section | DAC channel 1 | Expected | 1 kHz level |
| --- | --- | --- | --- |
| A, S_hi | 32 bits at SCLK 0 | loud (word 1 = high half) | 57.1 dB |
| B, S_lo | 32 bits at 0 | silent (word 2 = low half, -96 dB) | -6 dB (room floor) |
| C, E, S_lo | 16 bits at 16 | loud | 56.9 dB |
| D, F, S_lo | 24 bits at 8 | 48.2 dB below C/E | 49.7 / 49.5 dB below |
| G, S_lo | 32 bits at 0 | silent | room floor |

ASP status 2 = 0x00 throughout. One bit of misplacement would be 6 dB; the extra 1.3-1.5 dB sits where the speaker/mic chain
already reads low (the quiet sections are at about +7 dB on this scale).

### T2: can one DAC frame span two serializer frames? No

LCPR 64 (LCHI 16 or 48) with the channel at SCLK 32: silent in both variants; the LCPR-32 controls before and after are loud.
The CS43131 starts a frame at every LRCK frame-start edge (it does not flywheel over an early edge). So the DAC needs its own
LRCK at a lower rate than the serializer.

### T6: split clocks. The DAC decodes stereo 24-bit at 32 kHz

SCLK + DATA from I2S4 at 48 kHz WLEN=16 (one continuous 1.536 Mbit/s bitstream); LRCK from the I2S input block in **master**
mode at 32 kHz, pad select io_mux, GPIO44 switched to mode 3. The DAC then sees 48 SCLK per frame: 50/50 mode, LCPR 48,
LCHI 24, two 24-bit channels = **stereo 24-bit at 32 kHz** (48 bits per stereo sample = 3 serializer words). Measured:
- GPIO44 carries 31,998.6 Hz in mode 3 (47,998.6 Hz in mode 4); the DAC reports no serial-port error (status 2 0x00).
- **Without phase_shift_fix the two blocks are not phase-locked**: a fixed stream decodes as noise, silence and short clean
  stretches within seconds (`results/t6-fix1-*`), while the flags stay 0x00.
- **With `AFE_I2S_CON` bit 31 (phase_shift_fix) set they are locked**: the same fixed stream holds one decode for 37 s
  (1 kHz 24.8-25.0 dB, `results/t6-fix-psf-*`). The phase of the DAC's grid against the bitstream is set at each start (sweeps
  aligned at segments 37 and 39 in two runs; live sessions at phases 47 and 6), so a driver would have to set or measure it.
- A phase sweep (48 segments, one inserted bit each) matches the simulated decode at every misalignment (fit rms 1.9-2.1 dB:
  the -6 dB/bit side, the irregular wrap side, the notch at +6 bits). The aligned segment read 6 dB low while channel B held
  exact zeros: `PCM_AMUTE` is on per channel (0x90003 = 0xab) and the speaker is fed differentially from A and B; later streams
  keep a -40 dBFS 1.5 kHz tone in R. The T1 stock-vs-test 7 dB difference has the same cause (channel 2 disabled).
- Live session (`t6live.py`, one stream, `twfeed` sets the bit phase at run time; `results/t6live-2-log.txt`):

| Section | Content / DAC read | Expected re X | Measured |
| --- | --- | --- | --- |
| R0, Q4 | 24-bit tone at -6 dBFS, 24 bits at 0 | X | 43.4 / 43.4 dB |
| Q2 | tone in bits 15..0 of the 24-bit sample, read as 16 bits at SCLK 8 | 0 | 0.0 dB |
| Q1v, Q3v | same, read as 24 bits, DAC volume +45 dB (0x5a -> 0x00) | -3.2 dB | -5.0 / -4.9 dB |
| Q1 | same, 24 bits, volume unchanged | -48.2 dB | -53.2 dB (at the room floor, chain reads low) |

  So the 24-bit samples arrive whole, with their low 16 bits taken from two serializer words at the right positions. An
  unexplained 1.8 dB remains on the volume-compensated read (suspects: the DAC volume law, the chain); one bit would be 6 dB.

### The faster clock does not exist

`clk_audio_sel` = syspll1_d16 (module v2 `audsel 1`, AFE running): LRCK stays at 47,998.6 Hz and the input block at
31,998.7 Hz, the stream keeps playing. The I2S rate generators run from the 26 MHz crystal whatever `hf_faudio_ck` is, so there
is no 63/42 kHz version. With rate codes capped at 48 kHz (96 kHz probe), the payload ceiling stays 1.536 Mbit/s.

### What it means

| Format through this hardware | Sample rate | Status |
| --- | --- | --- |
| stereo 16-bit (today) | 44.1 / 48 kHz | product |
| stereo 24-bit, split clocks (48 k serializer + 32 k LRCK) | **32 kHz max** (16 kHz audio bandwidth) | decodes correctly, locked with phase_shift_fix |
| stereo 32-bit (two words per channel), split clocks (48 k + 24 k) | 24 kHz | not run (same mechanism) |
| mono 32-bit (two words, T1 framing) | 44.1 / 48 kHz | proven framing |

24-bit at 32 kHz gives up everything above 16 kHz to gain resolution that the DAC volume (#207) already mostly recovers at
everyday volumes (simulation: within 1.5 dB of the DAC floor at -30 dB). For music it is a worse trade than 16-bit at 48 kHz.
Not measured: the analog noise floor (no electrical capture), minutes-long stability beyond 37 s, a deterministic start phase.

### Tools (`scripts/two-word/`)

- `y2_twoword.c` (lab module, snapshot/restore; built as `y2_twoword.ko` and, with `TWMOD=y2_twoword2`, as v2 with `clk` and
  `audsel`): `wlen`, `i2sin`, `pad`, `sample` (GPIO pad edge counter), `restart`, `restore`. Build: cached Alpine toolchain,
  `make -C /src O=/build/kernel M=/labmod` against the `y2build-out-48k` output tree (the running test kernel).
- `tw.sh` (DAC serial port over I2C with the safe power-down order, save/restore), `make_streams.py`/`t12.sh` (T1/T2),
  `make_t6.py`/`t6.sh`/`analyze_t6.py` (T6 file streams), `twfeed.c` (bitstream feeder, run-time phase; cross-built with the
  Buildroot SDK) with `t6live.py`, `t6live-setup.sh`, `t6live-stop.sh`, `record.py` (gap-free mic capture via PortAudio).
- Device state after the runs: every register restored and read back (pads mode 4, `I2S_CON` 0, `I2S_CON3` 0a0b, `CLK_CFG_3`
  bit 16 = 0, DAC registers back to their saved values); `y2_twoword` and `y2_twoword2` stay loaded until the next reboot (idle).

## Beyond the serializer: GPIO-DMA drives the DAC pins (2026-11-28/29, measured on the player, Mac mic)

The AFE serializer is the 16-bit, 1.536 Mbit/s ceiling (I2S rates come from the 26 MHz crystal, `audio_sel` does not change them,
the PCM block only does 8/16 kHz, DPI is closed). The DAC pads (GPIO43 BCLK, GPIO44 LRCK, GPIO46 DATA) can also be plain GPIO
outputs, so a DMA channel can write a software-built I2S waveform to `GPIO_DOUT2` (0x10005420) instead.

**Mechanism.** AP_DMA generic channels G_DMA0/G_DMA1 write 2-byte words to the fixed address `GPIO_DOUT2` (`WADDR_FIX_EN`). Each
BCLK cell takes two writes (BCLK low, BCLK high, same LRCK and DATA), so a 24-bit stereo frame with 48 BCLK is 96 writes. Each
channel runs buffer A (LEN1), jumps (`WRAP_EN`, `JUMP_ADDR`) to buffer B (LEN2) and stops; the two channels alternate, the CPU
restarts the next one when the first ends and re-arms the finished one. A channel overruns if LEN1 is written while it runs.

**Write rate** (always-on bus, 26 MHz cycles per write): stock `TOP_DCMCTL` 7: 3.24 M writes/s = 1.62 Mbit/s = **24-bit stereo up to
33.8 kHz**. Bit 0 (bus DCM) cleared: about 5.2 M writes/s (enough for 44.1 and 48 kHz) but sustained runs hang the SoC (watchdog
reset after 31 s); bursts up to 15 ms are fine. Every CPU access to that bus takes a write slot from the DMA (round robin).

**Result at stock DCM (module `y2_gstream`, `scripts/gpio-dma/`).** The DAC decodes the stream: 33.77 kHz LRCK, DAC set to two
24-bit channels in 48-BCLK frames (`tw.sh asp 1 48 24 0x08 0 0x06 0 0x0e -`).
- Bit placement and level: **data phase 0** (not -1). At -1 the DAC read every sample one bit high (+6 dB, wrap/clip at -6 dBFS,
  harmonics at -23 dB). At phase 0 the tone levels equal the AFE path at -6/-12/-24/-36 dBFS within 0.5 dB.
- Quality against the AFE path (same session, speaker, mic): harmonics, 200-900 Hz and 3-8 kHz noise equal within the room
  floor, 0.75% envelope dropouts; the 12.4 Hz restart rate leaves sidebands at -23 dB (AFE: -37).
- Rate: 32.08 and 30.7 kHz (extra hold writes per frame) play at the right pitch, so the DAC simply follows LRCK.

**The dropout cause (about 45% of the time muted, found 2026-11-29).** The kthread waited until 0.7 ms before the expected end of a
run and then read `EN` back to back with IRQs off. Those reads take slots from the DMA, the stream slows for 0.7 ms and the DAC
mutes for about 40 ms (fade 10 ms, then a hard return). Not the cause: frame stretches of 3/12/40 writes in mid-stream, the
handover pause (0-1000 µs added), re-arming, refill, hard reset, buffer length, the data rate class. Fix: wake 150-350 µs
early, poll `EN` with `udelay(8..10)` between reads, predict the next run from the last one (runs vary 80.68-80.85 ms). Result:
no mute in 400+ handovers over 32 s. Start arguments `wake_us poll_us` (the last two of `start`).

**Higher rates with the bus DCM off (2026-11-29).** `TOP_DCMCTL` 6 (bit 0 cleared; `gs-setup.sh` env `DCM=6 WCYC=5`) gives
5.196 M writes/s (a 131072-word run takes 50.45 ms). With the paced handover the old hang is gone: 45 s at 44.04 kHz (892 runs)
and 120 s at 48.1 kHz (2378 runs, 0 late restarts) ran without a reset, so the hangs came from the old back-to-back polling
(or its interaction with the DCM-off bus), not from the write rate. Frame length is set with the hold writes per frame
(`xtra`): 96 + 22 = 118 writes -> 44.04 kHz, 96 + 12 = 108 -> 48.11 kHz (both 0.1-0.2% off nominal; the DAC follows LRCK).
Mic A/B against the AFE path (24-bit 48-BCLK frames, speaker, same session):

| LRCK | tone | harmonics 2-5 | noise 200-900 / 1.1-3k / 3-8k Hz | dropouts | sidebands (12 Hz) |
| --- | --- | --- | --- | --- | --- |
| 44.04 kHz | 79.3 vs 79.1 dB | -57.6 vs -56.4 | -38.1 / -41.3 / -41.0 vs -38.0 / -42.8 / -41.6 | 0% | -32.6 vs -33.9 |
| 48.11 kHz | 79.0 vs 79.2 dB | -53.8 vs -53.5 | -38.4 / -36.3 / -41.6 vs -35.9 / -40.2 / -38.8 | 0.5% | -24.0 vs -36.1 |

(One 44 kHz run showed 15-20 dB more noise; two repeats were clean. Bit depth was proven at 33.8 kHz (Q2/Q1v); the bit path
is the same at the higher rates, not repeated.) So **stereo 24-bit at 44.1 and 48 kHz is possible** from the SoC through
GPIO-DMA; it costs the DCM-off bus clock, a CPU thread that restarts a DMA channel every 50 ms, and stays a lab module.
Not done: integration (audio source, pause/seek, power), power/battery cost, the 12 Hz restart sideband at 48 kHz, an
analog-level measurement of the low bits (no electrical capture), several-hour runs.

Tools in `scripts/gpio-dma/`: `y2_gdma.c` (single-channel lab), `y2_gstream.c` (streamer; `cmd`: `start ... [norefill buf_words gap
xtra hx bx norearm scan wake_us poll_us]`, `stat`, `src`, `phase`), `gs-setup.sh`/`gs-stop.sh` (device), `gsquality.py` (A/B against
AFE), `gsamp.py` (levels at four amplitudes, both paths), `gsenv.py`, `gsonce.py`, `gsquad.py`, `gshalf.py`, `make_gs.py`. Logs in `results/`.

### Avoiding the remaining drops at 48 kHz (2026-11-29)

After the paced handover, 48 kHz runs still showed intermittent noise bursts (200-900 Hz band at -15 to -28 dB against -36 dB for the
AFE path; spurs sliding between 700 and 1230 Hz, 0.5-1 s long, not tied to the 50 ms restart). Findings:

- **Cause: the CPU refill.** The generator wrote the 4 x 256 KB buffers through uncached coherent memory (one half-word per bus
  transaction, about 19 ms per refill). That DRAM traffic delays the DMA's source reads and the stream's write timing wobbles.
  The same stream from buffers that are not refilled (`norefill`, periodic content) was clean in 4 of 4 runs.
- **Fix:** cached pages (`__get_free_pages`) mapped with `dma_map_single` and `dma_sync_single_for_device` after each refill, so
  the CPU writes cache lines. 4 of 4 runs at 48.000 kHz with live refill: harmonics -58 dB, noise -37/-41/-40 dB (AFE: -36/-40/-39),
  dropouts <= 0.11%. Run length is steady: 50.44 ms +- 10 us with a rare +120 us outlier.
- **Rate centring:** `xq` adds fractional hold writes per frame (xq/16 on average): 96 + 12 + 4/16 = 108.25 writes -> 48.000 kHz,
  96 + 21 + 13/16 -> 44.1 kHz (the first 48.11 kHz setting sat at the +0.24% edge of what the DAC accepts).
- **Remaining:** the 12 Hz restart sideband (-27 to -33 dB, AFE -34): the handover pause jitters by the poll interval; wake/poll
  settings 350/10, 250/4 and 200/2 us made no clear difference.
- **Stability:** 300 s at 48.000 kHz with live refill, 5946 handovers, 0 late restarts, no reset. 44.1 kHz: two clean A/B runs
  (A 77.5 dB vs B 77.5 dB, harmonics -54 vs -55, noise equal).

Settings (module `y2_gstream`, via `gs-setup.sh`): `DCM=6 WCYC=5`, 48 kHz `EXTRA="0 131072 0 12 0 0 0 0 350 10 4"`, 44.1 kHz
`EXTRA="0 131072 0 21 0 0 0 0 350 10 13"`, data phase 0, PCM sections of N = 48000 / 44100 frames (`make_gs.py out N`).

### Power draw of the GPIO-DMA stream (2026-11-29)

No current meter, so the battery voltage was used with charging inhibited (`charge_behaviour inhibit-charge`; the system runs from
the battery): a step in the supply current shows as an instant voltage step of current x the battery's resistance. Calibration: a
charging toggle (charge current 450-497 mA by the charger's own sense estimate) moves `voltage_now` by 82 mV at once -> about
0.17-0.18 ohm. Method: `scripts/gpio-dma/gs-power.sh` switches a state on and off for 20 s, six times; the step is read against the
neighbouring off periods. The AFE plays zeros the whole time (DAC and amp on) unless noted. CPU use is the idle-jiffies counter.

| State on top of the reference | Voltage step | Extra current | Extra CPU |
| --- | --- | --- | --- |
| AFE zeros (DAC + amp on) vs nothing | -2.6 mV (n=4) | about 14-16 mA | 0% |
| GPIO-DMA stream 48 kHz, DCM off (vs AFE zeros) | -4.8 mV, sd 0.45 (n=6) | **about 25-29 mA** (about 100-115 mW) | 30% of one core |
| GPIO-DMA stream 33.8 kHz, stock DCM | -2.9 mV (n=4) | about 16-18 mA | 17% of one core |

The current follows the CPU time (about 0.9-1 mA per percent of a core), so the generator thread, not the DMA or the DCM-off
bus, is the cost: the two streams differ by 1.6x in write rate and 1.8x in CPU. A table-driven generator (one 32-bit store per BCLK
cell instead of per-bit branching; the two writes of a cell are a fixed pair per data bit) should cut that several-fold; not done.
Unchecked: the absolute current (screen state unknown here), the cost of DCM off alone (small, below the 0.5 mV noise), a long-run
battery slope, power with Bluetooth/Wi-Fi active. Calibration error: the charge current is only known within 10%.

### Table-driven generator (2026-11-29, measured on the player)

`scripts/gpio-dma/y2_gen.h`: one BCLK cell is a fixed pair of words per (LRCK, data bit), so a byte of the frame is a 32-byte copy
from a 2 x 256 table (16 KB); a frame is six copies plus the hold words. `y2_gstream` takes it with `tgen 1` (per-bit stays the default).
- **Same words:** `test_gen.c` (host) and `gencheck` (on the player, 4 rate policies x 17 phases, odd buffer split) compare it with the
  per-bit generator: 0 mismatches. A copy lives in Y2Linux as `kernel/audio/y2-hires-gen.h` with `tests/test_hires_gen.py`.
- **Refill:** 2 x 131072 words took 8.6-14 ms per-bit and 1.1-1.3 ms table (`filltest`), about 8x less.
- **Power** (`gs-power.sh`, `TGEN=0|1`, `gs-power-analyze.py`; 6 on/off cycles of 20 s, charging inhibited, R = 0.175 ohm from the
  earlier calibration; this run's own charge toggle gave 0.05 ohm, so it is not a usable calibration here, the per-bit result
  matching the earlier 25-29 mA is the cross-check):

| Generator | Voltage step | Extra current | Extra CPU |
| --- | --- | --- | --- |
| per-bit | -4.57 mV, sd 0.05 (n=6) | about 26 mA | 30% of one core |
| table | -2.91 mV, sd 0.50 (n=6) | **about 17 mA** (13-21 per cycle) | 4.4% of one core |

  The CPU goal (below 10% of a core) is met. The current fell by about a third, not by 8x: about 12 mA stays with the DMA, the bus DCM
  being off and the pads, so the earlier reading "the generator thread is the cost" holds for only about 9 of the 26 mA.
- **Mic A/B** (VOL 120, 48 kHz, room noise high, so only the A-B difference counts): tone level A-B -0.2 dB (per-bit run) and -0.04 dB
  (table run); harmonics -37/-36 dB vs -39/-40 dB; dropouts 1.3% vs 1.5-1.7% on both paths (room noise). No difference between generators.
  Not repeated: the 300 s soak and the 12 Hz sideband with the table generator.

### 96 kHz through GPIO-DMA: not reachable today, one possibility to explore (2026-11-29)

**Arithmetic.** Each BCLK cell needs two pin writes (low, high). 96 kHz needs about 6.1 M writes/s for 16-bit stereo (32 BCLK per
frame) and about 9.2 M for 24-bit stereo (48 BCLK); 88.2 kHz 16-bit needs 5.6 M. The measured maximum is 5.2 M/s (bus DCM off,
`TOP_DCMCTL` bit 0 cleared; stock 2.6-3.2 M/s), so 96 kHz 16-bit is about 15% short, 24-bit about 1.8x short. With the measured
rate the stereo LRCK ceiling is about 54 kHz (24-bit) or 81 kHz (16-bit): no standard rate above 48 kHz.

**Checked on the player (`y2_gdma`, 16 K writes per run, polled, stock DCM):** the write rate does not move with the DMA burst
size (0-7: 2.58-2.61 M/s) or the write width (2 or 4 bytes: 2.60 M/s); of the nine whitelisted bus-DCM registers
(`0x10000004`, `0x10001010/14`, `0x10001050/54/58`, `0x10003050/54/58`) only `0x10001010` changes it (-> 4.36 M/s polled, the
known DCM-off step; the unpolled rate is the 5.2 M/s above). All restored afterwards. So the limit is per-transaction latency of
the path DMA -> bridge -> always-on GPIO block (5 cycles of 26 MHz with DCM off, 8 with it on), not the DMA engine, burst or
width. Other routes to the pads stay closed: the audio serializer stops at 48 kHz, the display route has the per-frame blanking
gap (0.46% fast, noisy), the split-clock trick needs a 96 kHz LRCK from a block that stops at 48 kHz, and the DMA writes are not
locked to a BCLK from another block.

**Possibility to explore (nothing tried yet): re-clocking or shortening the always-on bus path.** 96 kHz 16-bit needs
the cycle count per write to drop from 5 to 4 (6.5 M/s) or the bus clock to rise by at least 20%; 24-bit needs 3 cycles (8.7 M/s;
still short of 9.2 M, so 24-bit at 96 kHz would need 2.8 or fewer). Ideas, cheapest first:
1. Measure whether the write rate depends on any other clock: CPU frequency (DVFS points), the EMI/memory clock, `axi`/`ahb`
   style muxes in `CLK_CFG_0..` (TOPCKGEN) and the infra/peri dividers (`peek` 0x10000000-0x10003fff is already available in
   `y2_gdma`). The assumption that the path runs on the 26 MHz crystal comes from the cycle count only; it was never confirmed
   in the clock tree.
2. Read what the stock firmware's `y2_ccf_slow_idle` / bus-DCM states change besides `TOP_DCMCTL` (the stock sequence writes the
   bus DCM to run the bus at 26 MHz when idle; the faster, DCM-off state may still be below the bus's maximum).
3. Compare with a CPU write loop to the same register (it measured 384-615 ns per read; writes not measured separately) to see
   whether the bridge or the GPIO block sets the latency, and whether another alias of the group-2 output register (set/clear
   registers, `GPIO_DOUT2_SET/CLR`) sits behind a shorter path.
4. Only if one of these gives at least 6.5 M writes/s: a 96 kHz 16-bit test (the DAC accepts 96 kHz from the 22.5792 MHz crystal
   natively, Table 4-6) with the existing streamer (`xtra`/`xq` set the frame length).
Risk: the earlier hangs with the bus DCM off were traced to back-to-back polling, but any further change to bus clocks can hang the
SoC (power-button reset, then the Mac alias again). Expected value is low: no evidence yet that a faster bus mux exists for this path.

### Product driver on the player, and the Wi-Fi hang (2026-11-29)

The ASoC PCM (`kernel/audio/y2-hires.c`, device `hw:Y2Audio,3`, branch `hires-24bit`) was flashed in a test kernel (9.3.39 source + 48 kHz + the
24-bit files). Mic A/B against the AFE path, speaker, same session, 48 and 44.1 kHz: tone 46.6-47.3 dB against 46.8-47.3 dB (phase 1 right: one
bit off would be 6 dB), identical pitch, harmonics and noise bands equal, dropouts 0-0.2%; one noise burst in one of four 44.1 kHz runs. A tone in
bits 15..0 only at DAC volume 255 comes back +2.8 dB above the reference (expected +2.8): the low bits reach the DAC. Opening one of the two PCMs
while the other is open gives EBUSY both ways; 30 start/kill cycles, underrun and recovery were clean.

**Wi-Fi on makes the stream stall (half the runs missing) and then resets the player (warm reset, no recorded cause), within about three streams
after any boot but the first.** Isolation (all on the player, same boot conditions):

| Condition | Result |
| --- | --- |
| product PCM, Wi-Fi + Bluetooth off | 25 of 25 streams clean (57 runs each) |
| product PCM, Bluetooth on, Wi-Fi off | clean |
| product PCM, Wi-Fi on, Bluetooth off | stall at stream 3, then reset |
| product PCM, Wi-Fi + Bluetooth on | reset within 1-4 streams (5 boots) |
| lab module, AFE playing silence, Wi-Fi on, bus DCM off | reset after about 15 s |
| lab module, AFE playing silence, Wi-Fi on, bus DCM stock (33.8 kHz) | 100 s, 1239 runs, no error |

Not the cause: the underrun path, the AFE clocks (runtime PM held on), a workload lease, CPU core parking, Wi-Fi power save (already off). So the
hang needs `TOP_DCMCTL` bit 0 cleared (the bit that gives 5.2 M writes/s instead of 3.24 M) **and** Wi-Fi; Bluetooth is harmless. The other DCM
registers of `dcm-policy.h` (PERICFG 0x10003050/54/58, INFRA 0x10001050/54/58/14, bits 1-2 of 0x10001010) do not change the DMA run time (80.7 ms
at stock DCM for 2 x 131072 writes), so bit 0 is the only knob for the speed (`scripts/gpio-dma/y2_dcmpoke.c`). Wi-Fi here is CPU register access
over the AHB (`kernel/platform/connectivity/wifi/ahb.c`, no DMA). Working theory, not proven: at 5 bus cycles per write the stream occupies the
peripheral bus almost completely, and the CPU's Wi-Fi accesses behind it are starved. At stock DCM (8 cycles) there is headroom. The earlier
300 s lab runs were made with the radios in some state that was not recorded (possibly a quieter Wi-Fi); that was not checked.

**What the MT6582 Functional Specification v0.91 adds (re-downloaded and read 2026-11-29; archive sha256 7b749bf4..., as pinned).** `TOP_DCMCTL` bit 0 is
"Enables TOP Bus DCM" (0x10001010). The spec lists a debounce count and frequency ratio for the INFRA DCM (`INFRA_DCMDBC` 0x10001054, `INFRA_DCMFSEL`
0x10001058, `INFRA_DCMCTL` 0x10001050), a debounce for the TOP DCM (`TOP_DCMDBC` 0x10001014: Y2 sets a count of 1), idle-bypass bits in the peripheral
DCM (`PERI_GLOBALCON_DCMCTL` 0x10003050 bits 12:8, bit 0 = "ap_dma idle bypass"; Y2 clears them) and a bandwidth limiter for the AP DMA
(`PERIAXI_AXI_LMT_CON4` 0x1000332C). Each was set on the running stock-DCM stream (bit 0 still on) and the DMA run time read back (80.7 ms for
2 x 131072 writes): debounce counts up to 0x7f in both registers, frequency selects, the AXI-clock-stop and DCM-enable bits of `INFRA_DCMCTL`, and all
five idle-bypass bits changed nothing. With bit 0 cleared the run is 50.4 ms; the limiter at 8 to 255 grants per 256 cycles (bandwidth filter on)
did not change that either. So bit 0 is the only lever for the write speed, and none of these settings is a way around the Wi-Fi hang. The spec's
bus diagram shows the Wi-Fi MCU (`WIFI MCU ahb_busy_monitor`, connectivity block) as a master on the AXI fabric of its own, so the Wi-Fi
traffic is not only the host driver's register accesses; the exact collision stays unexplained. Lab tool: `scripts/gpio-dma/y2_dcmpoke.c`
(whitelisted register read/write through debugfs).

Mitigation: the 24-bit stream is only used with Wi-Fi off (Reborn holds Wi-Fi off while a 24-bit track plays: `y2-radiod ctl wifi off-runtime`,
state field `held`). Bluetooth may stay on.

### Product path in Reborn, and why it pops (2026-11-29, measured on the player)

Reborn side built on branch `hires-24bit` (worktree `innioasis-y2-hires24/Y2Reborn`): Settings > Sound > Output > "24-bit
Playback", marked Experimental, off by default; turning it on asks in a pop-up that Wi-Fi stays off while it plays. A song
deeper than 16 bits on the headphone jack then plays on `hw:CARD=Y2Audio,DEV=3` (S24_LE; the platform offers it in
`audio-enabled.json` under `hires_24bit`), everything else on the standard path; a failed plan falls back to the standard sink.
It works as designed, with one fix found on the player: **Wi-Fi must be fully down before the stream starts.** The interface
(`wlan0`) disappears after about 20 ms, but the radio core's Wi-Fi function (`functions=0x9`, bit 3) is off only about 210 ms
after the request. A stream that started in between froze the player twice. Waiting for the function bit plus 300 ms
(`wifi::hold_off`) gives clean starts (3 of 3 in a script, then in Reborn). A stop releases the hold, so a lab stream started
after a stop needs Wi-Fi off again (I forgot once: a third freeze).

**The stream pops, and the earlier A/B did not see it.** The listener hears occasional pops with music, with a plain tone, and
only at higher output levels (Master 220: pops; Master 150: clean; the 16-bit path at 220: clean). Measured with the Mac
microphone on the speaker route (`scratchpad/clicks.py`: 2 ms blocks, 4-20 kHz energy 30x over the median counts as a click;
same 1 kHz tone, about 26 s per window):

| condition (speaker Master 190) | 24-bit clicks | 16-bit AFE clicks |
|---|---|---|
| Reborn running, screen on | 15, 19 | 0, 2 |
| Reborn stopped | 4, 3 | 0, 0 |
| Reborn stopped, panel blanked | 5, 6 | 23 (noise outlier), 0 |
| speaker Master 140 | 0, 0 | 0, 0 |

Phase tracking of the recorded tone (complex demodulation at 1 kHz):
- The 24-bit tone is **+169 and +179 ppm** above the 16-bit one (997.163 / 997.173 Hz against 996.995 Hz): the DAC's output
  clock follows the software bit clock, and the hold-word count assumes 5.196 M writes/s exactly.
- Timing error of the 24-bit tone: standard deviation 323 us over 24 s, with a ramp of about -110 us/s and jumps of hundreds
  of us every few seconds; the 16-bit path: 0.66 us.
- Around each jump the tone's amplitude falls to about 10 % for 5-7 ms: the DAC drops out (mutes and re-locks), which is the
  pop. Glitches scale with the volume, so the same error is inaudible at low gain.

Reading: the stream's frame period is set by the bus at full write rate (108.25 writes per 48 kHz frame at 5.196 M/s, no
slack), the DAC locks its clock to our BCLK, and any contention stretches a frame. More system activity gives more drop-outs
(Reborn running: about 0.6 per second; idle: about 0.15 per second). Not tried: a DAC clock-lock source with more filtering,
trimming the hold words to the measured rate (the driver already measures each run's length), a smaller write budget per frame.
The Wi-Fi hang and the drop-outs share the cause: this stream uses all of the peripheral bus.

### Bounded attempt to remove the pops, and why it is shelved (2026-11-29, measured on the player)

One attempt, with a test kernel (6.18.56 beta.9.3.39 + the product driver, flashed twice) that logs the length of every
DMA run (2 x 131072 words, 50.44 ms) with the hand-over and wake-up latency of the generator thread. Detector: envelope dips
of the recorded tone below 50 % (`dips.py`; the older click counter is too insensitive).

- **The stalls are real bus or DMA stalls inside a run.** Hand-over to the second channel (at most 0.7 us late) and thread
  wake-up (typically 30-70 us, rarely 110-290 us) are not the cause. A run is normally within +-5 us of its reference.
- **They come in two sizes:** about +20-25 us (about one frame; 7-10 per minute) and about +120-155 us (3-4 per minute, which
  matches the number of audible dips). Both stretch the DAC's clock, because the DAC follows our BCLK/LRCK, and the DAC then
  mutes for 4-5 ms.
- **Not the cause:** Reborn (same with it stopped), the display (blanked), cpufreq governor and transitions, cpuidle, the
  DAC's interrupt/status registers (they do not log the event), Bluetooth state, the hand-over and wake-up timing.
- **Refill spreading did nothing.** Filling the next buffer in 16 KB pieces with a 300 us sleep between them (instead of one
  block with the cache sync) was run twice against the unchanged driver, 60 s each: no spreading 10 and 13 outliers
  (3 and 3 of them above 100 us); with spreading 13 and 15 (3 and 4 above 100 us). The stalls' position relative to the refill
  is mixed (some had already happened by its end).
- **Conclusion:** with the bus saturated (about 5 cycles per write, zero slack by design) a stall of 20-150 us every ten
  seconds or so is built in, and nothing found on the CPU or driver side removes it. A reliable fix needs a slower stream
  (fewer writes per frame, which the table-driven generator can only do by coarser phase steps) or a DMA that is not shared with
  the other bus masters; neither is available on this chip with what was measured.
- **Decision:** the opt-in 24-bit path stays unproposed. No PR. The Reborn side (Settings entry, consent pop-up, Wi-Fi hold,
  fallback) and the driver are kept on branch `hires-24bit` (not pushed as a proposal); at Master 150 and below the stream
  is clean, at 190 and above it pops about three times a minute.
