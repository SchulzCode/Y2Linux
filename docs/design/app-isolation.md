# Apps for everyone: isolation, SDK, guide and store

Owner's word, 2026-12-29: people shall be able to build what they want, there shall be a full SDK, a guide, a way to
submit apps and a store like the skin store's, and no app may harm a player. Follows
[PROGRAMS-PLAN.md](programs.md) (interface 1, Beta 9.3.76), whose apps ran as root.

## Decisions

| Question | Decision | Why |
|---|---|---|
| Who does an app run as? | A user of its own (20000–20999), no capabilities, no new privileges, a seccomp filter | The eMMC, I2C, PMIC, sysfs and `/data` records are root's already: a user of its own is most of the protection. The filter closes the network, button grabs and mixer writes |
| Kernel | `CONFIG_SECCOMP` and `CONFIG_SECCOMP_FILTER` only | Namespaces, cgroups and LSMs are larger changes. Without seccomp an app is refused, never run less protected |
| Apps written for interface 1 | Isolated too, with every ordinary permission | Safe by default; the interface is two days old |
| Programs that need everything | `full_access`: root as before, asked about on the player, never in the store | Openness stays, and it says what it is. A home needs it (it installs and opens programs) |
| Files | The session opens them for the app (`openat2`, beneath the two storages, read only) and passes the descriptor | Works on ext4 and exFAT alike; mount options stay as they are |
| Sound | The session owns the mixer: lowest headphone level, bounded volume | No app can be loud by accident or on purpose |
| Store packages | GitHub builds a submission only to test it; the pull request carries its source. The owner's computer builds that source again, in a sandbox without network or home, and signs the result | What was reviewed is what players run, and no program from outside is ever signed. An app runs beside the key only in the simulator, inside that sandbox |
| Where the store lives | Y2Reborn, beside the skins, with its own keys and format line | One website, no server; a skin key can't sign an app |

## Permissions (interface 2)

| Name | Gives | Enforced by |
|---|---|---|
| none | Screen, buttons without Power, its own folder | groups on the device nodes |
| `sound` | Playing sound, asking for a volume | group on `/dev/snd`; mixer writes filtered; volume by the session |
| `network` | Internet and local network sockets | seccomp on `socket` |
| `files` | Reading Internal Storage and the SD card | the session's file request |
| `music`, `video` (interfaces 3 and 6) | Adding, listing and removing files in its own folder of the storages | the session writes each file; the app never gets one it can write |
| `listening` (interface 5) | A copy of the songs and plays; refused together with `network` | the session's request for that one file; the manifest |
| `vibration` | The motor | group on its input device |
| `full_access` | Everything, as root | nothing: the owner's decision |

## What an app can't do

Write to a partition, a rail, the DAC's registers, the backlight or another program's files; read Wi-Fi passwords, logs
or Reborn's data; keep the player from being left (Back) or switched off (Power); survive being left; become root through
a setuid file; fill `/data` below what the player needs; outlive memory pressure before the platform does.

**What is left:** a hole in the kernel's own DRM, GPU, ALSA or network code; battery use while it runs; misuse of a
permission that was given (an app with `files` and `network` can upload what it reads, which the player says
before installing). The review before the store and withdrawal are for these.

## Phases

1. **Isolation:** kernel options, `y2-app-run`, users, groups, session requests, limits, tests.
2. **SDK 2:** only a compiler needed; menus, text entry, sound, web, files; simulator for a PC; `y2app`; examples.
3. **Guide:** `docs/developer/APP-GUIDE.md`, reference in `PROGRAMS.md`, the owner's side in `docs/APPS.md`.
4. **Store:** `reborn-store` reads an apps catalogue; Get Apps in Reborn; tools, form, workflow and web page.
5. **Qualification:** gate, host isolation tests, image build, then the checks on the player listed below.

Later, not in this plan: sound that goes on after an app is left, writing into the storages, FM, Bluetooth output, CJK
text in the SDK.

## State (2026-12-29)

All five phases are done and released with Beta 9.3.80, together with the app drawer and the picture that stays between two
programs. The store opened empty (owner's word: the players start with Reborn alone); the three apps it was tried with stay
in `sdk/` as examples. What was checked on a player, and what was not, is in the
[Beta 9.3.80 report](../validation/Y2-LINUX-1.0-BETA-9.3.80.md). The form's way through GitHub has not had a real submission.

## Checks named before the release

On the player: start, sleep and wake with the new kernel; an isolated app's user, groups and filter; that it is refused
Wi-Fi's configuration, `/dev/mmcblk*`, the mixer and a grab of the buttons; name resolution with Wi-Fi; sound by
headphones and speaker at the lowest and highest volume; leaving and Power with an app that ignores SIGTERM.
