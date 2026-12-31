# Y2Linux 1.0 Beta 10.4.1: the display starts reliably

Release `1.0.0-beta.10.4.1`, Y2Reborn `1.0.0-beta.10.4.1`, kernel `6.18.71-y2linux-1.0.0-beta.10.4.1`, update sequence 26900,
root `2026.08-platform-v1.386`. GitHub release `baseline-364` (build 364). Previous release:
[Beta 10.4](Y2-LINUX-1.0-BETA-10.4.md).

This report is written for people who use the player. A short technical appendix is at the end.

## In short

- **Display:** on about three starts in ten, the player's connection to its display came up in a bad state. Mostly nothing
  showed. Sometimes the screen stayed dark, the player froze, or an update was undone. The cause is found and gone.
- **Updates:** a new version that starts well but shows no picture is no longer undone at once. It gets a second start.
- **Audiobooks:** opening a book no longer sorts the whole library again
  ([Y2Linux #192](https://github.com/SchulzCode/Y2Linux/issues/192)).

## How it was tested

- The platform gate, the platform's and Reborn's tests and the release image tests passed.
- The developer's player (ST7701S panel) was restarted again and again, with the version before and with this one:

| Version | Starts | With the display fault |
| --- | --- | --- |
| Beta 10.4 | 25 | 7 |
| Beta 10.4.1 | 31 | 0 |

- On Beta 10.4 the player froze during at least one of these restarts, and its record shows the freeze known from error
  reports. Two more restarts took equally long. On Beta 10.4.1 none did.
- The screen was turned off and on three times: the panel started cleanly each time.
- The [standard test](../../tests/README.md) on the same player:

| Step | Result | What was seen |
| --- | --- | --- |
| Start | passed | 1.0.0-beta.10.4.1, every health check is well, no kernel warning |
| Play | passed | 8 s of a song, no gap, no error |
| Sleep and wake | passed | slept with the kernel suspended (1x), woke up, USB and charging are back |
| Update | passed | the last update is Acknowledged, looking for updates works |
| Restart | passed | back after 27 s; 1.0.0-beta.10.4.1, every health check is well, no kernel warning |

- **Not tested:** a player with the other display panel (GC9503V), from which most reports of this fault came. The faulty step
  is the same there. Also not tested: the time to open an audiobook on the player (sorting 12,000 files takes 3 ms instead of
  23 ms on a computer), a Bluetooth headset, a night asleep, battery use and Restore Previous System from this version.

## Updating

Settings → System → Software Update → **Update Now**. Everything stays. If an earlier update was undone by itself, try again:
the update is carried out by the version you have, but the check after the restart is the new version's.

## Known issues

- Turning on Wi-Fi while music plays over Bluetooth can interrupt the music, and sometimes it stays silent until Bluetooth is
  turned off and on ([Y2Reborn #395](https://github.com/SchulzCode/Y2Reborn/issues/395)). The cause is not known.
- Some players use more battery than others while asleep, and some restart without a trace. Some of those restarts may have
  been the freeze fixed here.

Everything listed for [Beta 10.4](Y2-LINUX-1.0-BETA-10.4.md#known-issues) still applies.

## Technical appendix

- The display driver kept a register dump taken right after the bootloader's picture was parked. By then both clocks of the
  DSI controller were off. All 128 reads returned `0000000a`, and afterwards every read could return the previous read's
  value for the rest of that boot: 536 of 1,805 boots in the stored error reports. The driver then worked around it by reading
  twice. The dump is removed, and the controller's interrupt is off while its clocks are.
- On the 16 recorded boots without any picture, the clock lane's high-speed bit was missing. It is now read back and set again.
  A controller that shows no frame 250 ms after its start is restarted when it reads busy, too.
- Update check: when only the first frame is missing after 180 s on the first of two health boots, the rollback is not queued.
  See [platform updates](../architecture/platform-update-v1.md).
- No change to memory, partitions or stored data.
- Images built from Linux `4bae9163`, Reborn `c89e1d9d`.
