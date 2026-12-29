# Y2Linux 1.0 Beta 9.3.72: players that never slept, installs over other firmwares, Power Off loops

Release `1.0.0-beta.9.3.72`, Y2Reborn `1.0.0-beta.9.3.72`, kernel `6.18.56-y2linux-1.0.0-beta.9.3.72`, update
sequence 23000, root `2026.08-platform-v1.348`. GitHub release `baseline-325` (build 325). Previous release:
[Beta 9.3.71](https://github.com/SchulzCode/Y2Linux/blob/docs-archive-2026-12/docs/validation/Y2-LINUX-1.0-BETA-9.3.71.md).

This report is written for people who use the player. A short technical appendix is at the end.

## In short

- **Players that stopped sleeping sleep again.** When the first sleep came before the Wi-Fi/Bluetooth chip had ever been
  started (for example without the radio firmware), that sleep failed and the player then refused every later one, so the
  battery ran down within a day. That sleep now works, and one harmless failure no longer blocks the rest. A player that
  is already stuck is freed by this update. (Y2Linux #197, Y2Reborn #326)
- **Installing over another firmware no longer ends at "Preparing storage".** Some other firmwares leave their own table
  of storage areas behind, and Y2Linux then looked in the wrong place. It now brings its own table. (Y2Linux #187)
- **Power Off no longer turns into restarts.** On a player whose Power button reads as pressed all the time, Power Off
  started it again and again until the battery was empty. (Y2Linux #199)
- **"Couldn't Start" says why**, with a short code such as STORAGE NOT FOUND (S1). The
  [install guide](../INSTALL.md#first-boot) explains each code.
- **Innioasis firmware 3.2.8 works for the radio firmware too.** Its files are the same as those in 3.2.0.

## How it was tested

- The platform gate, the Reborn tests and the release image tests passed.
- On the developer's player, the sleep failure was reproduced on Beta 9.3.70 by taking the radio firmware away: the first
  sleep failed and every later one was blocked. After the update to this version the same player slept and woke normally in
  the same situation, Wi-Fi and Bluetooth then started, and further sleeps were normal, also after a restart.
- The new storage table was checked on that player: every area is where it was, with music and settings intact. It has not
  been tried on a player that had another firmware.
- Power Off with the cable connected was tried. A Power button that stays pressed was only tested in the test programs.

## Updating

Settings → System → Software Update → **Update Now**. Your music, playlists, settings, Wi-Fi networks and Bluetooth
pairings stay. **Restore Previous System** (Settings → System → About, tap Version seven times, then Diagnostics) goes
back to the version you had. A player that shows "Couldn't Start" can't update itself: install this release again with all
four rows.

## Known issues

- Everything listed for [Beta 9.3.71](https://github.com/SchulzCode/Y2Linux/blob/docs-archive-2026-12/docs/validation/Y2-LINUX-1.0-BETA-9.3.71.md#known-issues) still applies.
- Some players still use much more battery than others while asleep (Y2Linux #198). The cause is not known yet.
- Without the radio firmware, sleep probably uses somewhat more battery than with it.
- After another firmware the player can start without Internal Storage, because it never formats storage it doesn't know.
  The SD card works. To get Internal Storage, install the stock firmware, start it once, then install Y2Linux.
- A player whose Power button reads as pressed stays dark after Power Off but keeps using battery until the button is
  released or a charger is connected.

## Technical appendix

- F87: LK leaves MD1 powered; only the first calibration turned it off. `SPM_CLK_SETTLE` then reads 128 (99 after a
  calibration), above the 99-tick budget, and `y2_spm_suspend_arm` returned `-ERANGE`; `product-sleep-guard.json` then
  quarantined the image. Now `y2_md_park` turns a never-started MD1 off before system sleep, a read above 99 keeps the full
  AP settle time, and an entry the kernel provably refused (`kernel_entry_refused`) is retried after 120 s. The raw read is
  logged as `md_settle`.
- Device evidence (one player, RTC wake after 45 s): 9.3.70 without radio firmware `suspend result=-34`, guard
  `pending=true`; 9.3.72 in the same state `result=0 md_settle=128`, guard clear, 43.7 s asleep; after the first calibration
  and after a restart `result=0 md_settle=99 r13=0xe8060000`.
- Open: with an MD1 that never ran, R13 bit 4 (`MD_SRCCLKENI`) stays set during that sleep (`r13=0xe8060090`), so the 26 MHz
  clock request is not dropped. It is clear after a calibration. The current it costs was not measured.
- F91: `fixed-partitions` under the eMMC card node with `CONFIG_OF_PARTITION`, parsed before MBR/EBR: the same eight
  partitions and numbers as the stock table. Nothing is written to the tables on the disk.
- F92: `y2_poweroff_reset_now` has no 15 s bound while PWRKEY_DEB reads pressed, and the PMIC's 11 s long-press reset
  (`TOP_RST_MISC` bit 6, turned on by the preloader at each start) is off during the wait. Why the key reads pressed on
  those players is not known.
- Failure milestones `rescue_s1` … `rescue_b1`, `timeout`, `reborn` (initramfs `init`, `reborn-splash.c`, Reborn `boot.rs`).
- Images built from Linux `8bad8d8e`, Reborn `e6680101`.
