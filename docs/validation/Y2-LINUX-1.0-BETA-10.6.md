# Y2Linux 1.0 Beta 10.6: the screen in apps

Release `1.0.0-beta.10.6`, Y2Reborn `1.0.0-beta.10.6`, kernel `6.18.71-y2linux-1.0.0-beta.10.6`, update sequence 28900,
root `2026.08-platform-v1.404`. GitHub release `baseline-384` (build 384). Previous release:
[Beta 10.5.1](Y2-LINUX-1.0-BETA-10.5.1.md).

This report is written for people who use the player. A short technical appendix is at the end.

## In short

- **Apps go dark when you want them to.** The screen in an app turned off after one minute, whatever you had chosen. Now it follows
  Settings → Display & Battery → Screen Off After, and Battery Saver. That helps when you read a book, for example.
- **Apps can keep the screen on** while you watch something without pressing a button. Power still turns it off at any time. The player
  lets go by itself when the battery is at 15 %, after three hours without a button, and when the app hangs.
- Apps have to use the second part; no app in the store does yet.

## How it was tested

- The platform gate, the platform's, the SDK's and Reborn's tests and the release image tests passed.
- On the developer's player (ST7701S display panel), with a small test app: the screen went dark after the time that was set, stayed on while the app asked for it and went dark after it stopped asking. An app that hung lost the screen too, and Power darkened it at once. The same app on Beta 10.5.1 went dark after a minute and had no trouble with the new call.
- Installed over the air on that player. Start, playing a song, sleep and wake, the update and a restart passed.
- **Not tested on a player:** the limit of three hours, the limit on a low battery (both only in tests on the computer), a night asleep, and players with the GC9503V display panel.

## Updating

Settings → System → Software Update → **Update Now**. Everything stays.

## Known issues

- With Screen Off After set to Never, an app's screen stays on until you press Power or the battery is at 15 %.
- Everything listed for [Beta 10.5](Y2-LINUX-1.0-BETA-10.5.md#known-issues) still applies.

## Technical appendix

- Y2Reborn #437. `y2_keep_lit` in the SDK, `keep_lit` on the session socket ([programs](../developer/PROGRAMS.md)). No new permission and
  no new interface number: older players take no notice of it.
- Reborn leaves the time in `/run/y2/screen-timeout`; without that file it is 60 seconds.
- No change to the kernel, memory or partitions.
- Images built from Linux `51e7416f`, Reborn `a030e678`.
