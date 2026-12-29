# The Innioasis Y2's hardware

What the project found out about the board, from the stock firmware, donor sources and tests on a player. Where the
running system uses a value, the source is the [device tree](../../kernel/dts/innioasis-y2.dts) and the drivers in
[`kernel/`](../../kernel). Links to the archive lead to the research behind a finding.

## Board

| Part | Finding |
| --- | --- |
| SoC | MediaTek MT6582, four Cortex-A7 cores (ARMv7, NEON, VFPv4) |
| Board name | `eastaeon82_wet_kk`; stock is Android 4.4.2 with kernel 3.4.67 |
| Memory | 1 GiB at `0x80000000`; Linux gets `0x3e000000` bytes, the radio firmware the last 33 MiB from `0xbdf00000` |
| Internal storage | eMMC on MSDC0 (`0x11230000`), HS200 at up to 200 MHz ([limits](../validation/Y2-STORAGE-CEILING.md)) |
| SD card | MSDC1 (`0x11240000`), up to SDR104 |
| Power chip | MT6323 behind PWRAP (`0x1000d000`) |
| Display | 480 × 360 over DSI, panel GC9503V or ST7701S |
| GPU | Mali-400 MP2 r1p1 (`0x13010000`), 500.5 MHz |
| Headphones | CS43131 on I2C1 `0x30`, with a 22.5792 MHz crystal |
| Speaker amplifier | I2C1 `0x58`, AW87559 or OCA72559 depending on the unit |
| Click wheel | APT32F on I2C0 `0x51`, reset on GPIO56 |
| Buttons | GPIO 6 (previous), 7 (back), 9 (next), 10 (play), 54 (select); Power through the MT6323 |
| Radios | MT6627 (Wi-Fi 2.4 GHz b/g/n, Bluetooth, FM) behind the SoC's CONSYS (`0x18070000`) |
| USB | MUSB (`0x11200000`), used as a device only |
| Battery | JHCY 484648, 1300 mAh, 4.81 Wh (read from the cell) |

## Start

The boot ROM starts the stock preloader, then the stock loader LK. Neither is changed. LK loads the `BOOTIMG`
partition: an Android boot image with 2 KiB pages, whose kernel and ramdisk each carry a 512-byte MediaTek header (magic
`0x58881688`). It puts the kernel at `0x80008000`, the ramdisk at `0x84000000` and the tags at `0x80000100`, with machine
id `0x19b6`. The memory it occupies (`0x81800000`, 40 MiB) stays reserved. At the hand-over the screen shows the
framebuffer at `0xbfb00000`. LK starts `RECOVERY` instead when `MISC` asks for it ([updates](../architecture/platform-ota-v2.md)).

Sources: [loader hand-over](https://github.com/SchulzCode/Y2Linux/blob/docs-archive-2026-12/docs/knowledge/boot-chain.md), [memory policy](initial-ram-map.md).

## Storage addresses

Three address spaces must not be mixed: the stock kernel's logical disk, native eMMC sectors (logical + `0xb80000`
bytes, which is 23,552 sectors) and the scatter file's linear addresses (logical + `0x1400000`). Details:
[partition map](partition-map.md), [the correction](storage06-addressing-correction.md),
[partitions as data](../architecture/production-partitions.json).

## Sound

The SoC's AFE (`0x11220000`) sends I2S to the CS43131. The DAC's supplies come up in order: VGP2 at 1.8 V, then GPIO 20,
18 and 15. The crystal clocks 44.1 kHz directly; 48 kHz would need the DAC's PLL, which stock never runs and which stops
the crystal on some units ([crystal findings](cs43131-crystal.md)). At most 16 bits reach the DAC on the way stock uses.
Level and safety: [headphone drive](headphone-drive.md). Speaker and motor: [speaker and haptics](speaker-and-haptics.md).

Sources: [audio path](https://github.com/SchulzCode/Y2Linux/blob/docs-archive-2026-12/docs/knowledge/audio-path.md), [resolution study](https://github.com/SchulzCode/Y2Linux/blob/docs-archive-2026-12/docs/validation/Y2-HIGHRES-AUDIO-COMPLETION.md).

## Processor, graphics, video

| Clock | Voltage |
| --- | --- |
| 598, 747.5 and 1040 MHz | 1.15 V |
| 1196 MHz | 1.20 V |
| 1300 MHz | 1.25 V |

Sources: [frequency study](https://github.com/SchulzCode/Y2Linux/blob/docs-archive-2026-12/docs/knowledge/hardware-final-dvfs.md), [GPU](https://github.com/SchulzCode/Y2Linux/blob/docs-archive-2026-12/docs/knowledge/gpu-platform.md),
[video decoder registers](video-decoder.md).

## Power

- Charging: input protection at 7 V, battery protection at 4.3 V, constant voltage 4.175 V
  ([policy](charging-current-policy.md), [stock's charging states](m4-charging.md)).
- There is no usable battery temperature sensor and no current sensor. Drain and capacity are estimates.
- Sleep: [deep suspend](../architecture/deep-suspend.md), [what stock does](stock-suspend-re-ledger.md),
  [the radio's power saving](stp-psm.md).

## Radios

The connectivity core needs MediaTek's firmware, which each player takes from its owner's Innioasis package
([inventory](evidence/m5-firmware-inventory.json)). Bluetooth runs over BTIF with DMA. The Wi-Fi firmware does its own
authentication and knows open, WEP, WPA and WPA2 only. Source:
[connectivity research](https://github.com/SchulzCode/Y2Linux/blob/docs-archive-2026-12/docs/knowledge/m5-connectivity-implementation.md).

## Research records

Dated records that code refers to. They describe the bring-up of September 2026, not today's system:
[donor audit](donor-audit.md), [PWRAP probe](m2-pwrap-probe.md), [memory policy](initial-ram-map.md),
[charging](m4-charging.md), [power platform](m4-power-platform.md), [power completion](m4-end-user-power.md),
[USB and storage corrections](storage03-corrections.md).
