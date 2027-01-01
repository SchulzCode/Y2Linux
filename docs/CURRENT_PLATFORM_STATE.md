# Current Y2Linux platform state

**1.0 Beta 10.5.1**, 1 January 2027. This page is rewritten at every release. Older versions: [changelog](CHANGELOG.md).
The player's side: [current Reborn state](https://github.com/SchulzCode/Y2Reborn/blob/main/docs/CURRENT_REBORN_STATE.md).

| Item | Value |
| --- | --- |
| Tag in both repositories | `baseline-383`, update sequence 28800 |
| Built from | Y2Linux `ed919e46`, Y2Reborn `d1afddcd` |
| Kernel | `6.18.71-y2linux-1.0.0-beta.10.5.1` |
| Root file system | `2026.08-platform-v1.403` (Buildroot 2026.08.3) |
| Program interface | 6 (apps for interface 2 and later still run) |
| Report | [1.0 Beta 10.5.1](validation/Y2-LINUX-1.0-BETA-10.5.1.md) |

## What works

| Area | State |
| --- | --- |
| Start | The unchanged stock loader starts Linux. The home draws about 9 s after the kernel starts |
| Display | 480 × 360, both panels (GC9503V, ST7701S), Mali-400 through Lima and Mesa |
| Input | Click wheel, five buttons, Power |
| Wired sound | CS43131, 16-bit at 44.1 kHz only, by [decision](FEATURE-BASELINE.md#frozen-until-10). The internal speaker plays when nothing is plugged in |
| Bluetooth | SBC, AAC and LDAC at 44.1 kHz; `y2-radiod` owns connections and radio power ([radio daemon](architecture/radio-daemon.md)) |
| Wi-Fi | 2.4 GHz, WPA2. WPA3-only networks are impossible: the radio's firmware has no support |
| FM | On units whose hardware receives it ([FM radio](FM-RADIO.md)) |
| Radio firmware | Not in the image; each player takes it from its owner's Innioasis package |
| Sleep | Deep sleep with memory in self-refresh; Power, the cable, the clock and battery events wake it ([deep suspend](architecture/deep-suspend.md)) |
| Processor | 598 to 1300 MHz, spare cores off, deep idle while the screen is dark ([power contract](architecture/platform-power-v1.md)) |
| Charging | Current follows the charger that is detected ([charging policy](knowledge/charging-current-policy.md)) |
| Storage | Internal Storage (ext4), SD cards with FAT32, exFAT or ext4, check and repair ([internal storage](knowledge/internal-storage.md)) |
| Computer | MTP while charging; the SD card as a USB drive, off by default ([design](design/sd-card-usb-drive.md)) |
| Video | H.264 and MPEG-4 Part 2 on the video chip, the rest in software ([videos](VIDEO.md)) |
| Updates | Signed, over Wi-Fi, installed by the Y2 recovery image; undone by itself when the new system isn't healthy ([updates](RECOVERY-AND-UPDATES.md)) |
| Programs | Isolated apps with permissions, replaceable start screen, SDK, signed store ([programs](developer/PROGRAMS.md)) |
| Error reports | Off until the owner turns them on ([error reports](ERROR-REPORTS.md)) |

The platform is Rust (`y2-platform`, `y2-radiod`); there is no Python on the player.

## Known problems

- **Sleep drain differs between units and starts.** About one start in five in the field reports of December 2026 slept at
  25 to 36 mA instead of 1 to 6 mA, with the same logged state. All figures are estimates from the battery voltage: the
  board has no current sensor. [Power plan](planning/POWER-PLAN-2026-12.md)
- **Some players switch off during playback, or restart without a trace.** Cause unknown.
- **AirPods Pro** can drop the connection for a moment after a pause of about 20 seconds.
- **HLS-only radio stations** don't play ([#137](https://github.com/SchulzCode/Y2Linux/issues/137)).

## Not tried on a player

- Beta 10.5.1 on a player with the GC9503V panel, asleep without the cable; its battery use, exFAT
  repair and Restore Previous System.
- Sync apps: a long film over Wi-Fi, pulling the SD card during a sync, a full SD card, battery use of a long sync.
- Apps: Update and Update All with a real update, more than one page of apps, sleep with an app in front.
- SD card as a USB drive: Windows, macOS, a FAT32 card, pulling the cable without ejecting.
- A complete return to the stock firmware.
- Charging above 650 mA has no measurement of the battery's own rating behind it.

Most testing is on one Y2. Open work is in the [roadmap](planning/roadmap.md).
