# Y2Linux 1.0 Beta 10.3.1: the same settings everywhere, a gallery for new skins

Release `1.0.0-beta.10.3.1`, Y2Reborn `1.0.0-beta.10.3.1`, kernel `6.18.71-y2linux-1.0.0-beta.10.3.1`, update sequence
26500, root `2026.08-platform-v1.382`. GitHub release `baseline-360` (build 360). Previous release:
[Beta 10.3](Y2-LINUX-1.0-BETA-10.3.md).

This report is written for people who use the player. A short technical appendix is at the end.

## In short

- **Settings pages with a list look alike:** the list on the left, details on the right. New are Wi-Fi, Bluetooth,
  Equalizer, Balance, Time Zone, Date & Time, Home Menu, Last.fm, Error Reports and Software Update.
- **Every skin has these settings,** in its own colours and fonts, also a skin you copied yourself. A skin's own equalizer,
  Wi-Fi or Bluetooth screen is no longer used.
- **Get Skins is a gallery** like Skins: updates first, then new skins, then those you have.
- **Neon Night, Lowercase, Tangerine and Green Display** were made anew.
- **Eight look-alike skins are no longer included:** Mini Blue, Gold, Green, Pink and Silver, Nano Glass, Colour and Video.
  The skin you use stays when you update from Beta 9.3.78 or newer. From an older version the player shows Reborn's own look.
- Fixed: in skins with different lists on different screens, a list could scroll too early or too late.

## How it was tested

- The platform gate, the platform's and Reborn's tests and the 601 release image tests passed.
- The new pages were drawn in all 54 skins of the store and about half of these pictures were looked at.
- Build 360 was installed as an update on the developer's player (ST7701S panel) and passed the
  [standard test](../../tests/README.md):

| Step | Result | What was seen |
| --- | --- | --- |
| Start | passed | 1.0.0-beta.10.3.1, every health check is well, no kernel warning |
| Play | passed | 8 s of a song, no gap, no error |
| Sleep and wake | passed | slept with the kernel suspended (1x), woke up, USB and charging are back |
| Update | passed | the last update is Acknowledged, looking for updates works |
| Restart | passed | back after 26 s; every health check is well, no kernel warning |

- On the same player: Wi-Fi with the networks around it, Skins, and Get Skins with pictures from the store.
- **Not tested on a player:** the other new pages, the new pages in a skin, downloading a skin from the new gallery, updating
  while one of the eight skins is in use, a Bluetooth headset, sleep without the cable, battery use, the other display panel
  (GC9503V) and Restore Previous System from this version.

## Updating

Settings → System → Software Update → **Update Now**. Everything stays. **Restore Previous System** (Settings → System →
About, tap Version seven times, then Diagnostics) goes back to the version you had.

## Known issues

Everything listed for [Beta 10.3](Y2-LINUX-1.0-BETA-10.3.md#known-issues) still applies.

## Technical appendix

- The pages come from `views_places` and `place_details`; `skin/halves.rs` makes them from a skin's `list`
  ([skin guide](https://github.com/SchulzCode/Y2Reborn/blob/main/docs/skins.md)).
- Get Skins fetches the picture in the middle first, then two on each side, one at a time, and only while it is open.
- No change to the kernel (only its name), memory, partitions or stored data.
- Images built from Linux `b9201dc8`, Reborn `6a44f25a`.
