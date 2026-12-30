# Y2Linux 1.0 Beta 10.3: games can use every button

Release `1.0.0-beta.10.3`, Y2Reborn `1.0.0-beta.10.3`, kernel `6.18.71-y2linux-1.0.0-beta.10.3`, update sequence
26400, root `2026.08-platform-v1.381`. GitHub release `baseline-359` (build 359). Previous release:
[Beta 10.2.2](Y2-LINUX-1.0-BETA-10.2.2.md).

This report is written for people who use the player. A short technical appendix is at the end.

## In short

- **Apps that are games can now use every button,** also Back, which used to leave an app when held. In such a game you **hold
  Power for one second** to get its menu. If the game doesn't react, the player leaves it and returns to Reborn.
- **Cartridge 2,** the new version of the Game Boy app, needs this release. It is in Get Apps:
  [its controls and how to leave a game](../CARTRIDGE.md).
- Music, settings and all other apps work as before. In them, holding Back still leaves the app.

## How it was tested

- The platform gate, the platform's and Reborn's tests and the 601 release image tests passed.
- Build 359 was installed as an update on the developer's player (ST7701S panel) and passed the
  [standard test](../../tests/README.md):

| Step | Result | What was seen |
| --- | --- | --- |
| Start | passed | 1.0.0-beta.10.3, every health check is well, no kernel warning |
| Play | passed | 8 s of a song, no gap, no error |
| Sleep and wake | passed | slept with the kernel suspended (1x), woke up, USB and charging are back |
| Update | passed | the last update is Acknowledged, looking for updates works |
| Restart | passed | back after 24 s; every health check is well, no kernel warning |

- On the same player, with Cartridge 2: all eight Game Boy buttons, B together with a direction and A, the menu, saving and
  loading, dark screen and back, leaving, and an app that hangs.
- **Not tested on a player:** a Bluetooth headset, sleep without the cable, battery use, the other display panel (GC9503V) and
  Restore Previous System from this version.

## Updating

Settings → System → Software Update → **Update Now**. Everything stays. **Restore Previous System** (Settings → System →
About, tap Version seven times, then Diagnostics) goes back to the version you had. Cartridge 2 doesn't open on older versions.

## Known issues

- In a game that uses every button, Start and Select may share one button, so they can't be pressed together.

Everything listed for [Beta 10.2.1](Y2-LINUX-1.0-BETA-10.2.1.md#known-issues) still applies.

## Technical appendix

- Program interface 4: `"buttons": "game"` in the manifest. The session sends `menu` after Power was held for 1 s and leaves the
  app when it hasn't answered within 1.5 s; 3 s is still Power Off ([programs](../developer/PROGRAMS.md)).
- The SDK has `Y2_MENU`; its simulator can hold buttons.
- No change to the kernel (only its name), memory, partitions or stored data.
- Images built from Linux `564b7691`, Reborn `344e5041`.
