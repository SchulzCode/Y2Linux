# GPIO-DMA lab tools (24-bit output research)

Sources and Mac-side test tools for the software-built I2S stream (two AP_DMA channels writing GPIO_DOUT2) that the
`hires-24bit` branch turns into the `y2-hires` driver. Results and the reasoning: `docs/knowledge/hires-24bit-dac-research.md`.

- `y2_gstream.c`, `y2_gdma.c`, `y2_dcmpoke.c`, `y2_gen.h`, `test_gen.c`, `Makefile`, `build-module.sh`: lab kernel modules and the
  table-driven generator (built in Docker against the player's kernel; the player has `CONFIG_MODULE_UNLOAD=n`).
- `gs-*.sh`, `gs*.py`, `make_gs.py`: the lab runs (set-up on the player, record with the Mac microphone, analyse).
- `hires-quality.py`: tone level/noise/phase of the product PCM (`hw:Y2Audio,3`) against the AFE path.
- Pop measurement: `clicks.py`/`clicks2.py` (older click counter, insensitive) and `dips.py` (envelope dips of the recorded
  tone below 50 %, the metric that matched what was heard); `rl.sh` (on the player: one 24-bit stream with Wi-Fi off, prints the
  driver's `runlog`), `v2.sh`, `variants.sh` (batches of `rl.sh` runs from the Mac).
- `../two-word/record.py` (gap-free microphone recording through PortAudio) and `analyze.py` are imported by `gslive.py`.

The Mac needs numpy and sounddevice. Output (recordings, raw files) goes to `$GS_SP` (default `out/` here, ignored by git).
The player is reached at 10.42.0.1 with `~/.ssh/y2linux_ed25519`. Keep the Mac microphone input volume low (about 25):
it clips otherwise and hides the dips. Wi-Fi must be off (radio function bit clear) before any stream starts.
