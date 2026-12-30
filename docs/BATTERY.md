# Battery: what is normal, and what to do about drain

Y2Linux is a complete system of its own, with its own drivers for the charger, sleep and screen. It doesn't depend on the manufacturer's
code, so faults can be found and fixed here. Reports from owners have led to many of these fixes.

## What is normal

The battery holds about 1300 mAh, so **13 mA for an hour is about 1 %**.

| The player is | Roughly | What it means |
| --- | --- | --- |
| asleep, as it should be | 1 to 6 mA | a few percent in a night |
| asleep, but using too much | 25 to 36 mA | 2 to 3 % an hour. Some players do this on some starts, and the cause isn't known yet |
| awake with a dark screen | about 60 mA | 4 to 5 % an hour: it didn't go to sleep at all |

**More than about 1 % an hour asleep is worth a report.** These are estimates: the player has no sensor for current, so they
come from the battery's voltage. The percentage does too. It can jump by a few percent right after you unplug the cable or stop
the music, and one short test says little.

## Before you report drain

1. **Update:** Settings → System → Software Update. These causes are fixed:

   | Fixed in | What kept the battery busy |
   | --- | --- |
   | Beta 9.3.21 | no sleep while Bluetooth was off or not set up |
   | Beta 9.3.51 | on some starts the chip answered too late, and every sleep was refused |
   | Beta 9.3.56 | the processor ran too fast while playing with the screen off |
   | Beta 9.3.63 | the screen stayed powered in the first sleep after a start |
   | Beta 9.3.66 | no sleep after a start on an Apple or "fast" phone charger |
   | Beta 9.3.72 | one failed sleep blocked all later ones; restarts after Power Off when the Power button read as pressed |
   | Beta 9.3.76 | too much use asleep without the Wi-Fi and Bluetooth firmware |

2. **Restart once** without the cable: hold **Power** and choose **Restart**.
3. **Test one night:** stop the music, unplug the cable and turn the screen off. Write down the time and the percentage before and after.

## Report it

The next morning, **before you restart the player**, choose Settings → System → Error Reports → **Send Report Now** (it needs Wi-Fi), or
**Save Report** and attach the file. Then [open an issue](https://github.com/SchulzCode/Y2Linux/issues/new/choose) with:

- the **Install ID** from the Error Reports page,
- the times and percentages,
- whether it happened asleep, while playing, or switched off,
- what was on: Wi-Fi, Bluetooth, an SD card.

The report shows whether the player slept, what refused the sleep and the battery's voltage before and after. It has no song titles, Wi-Fi names or
passwords ([what is in a report](ERROR-REPORTS.md)).

## Make it last longer

- **Settings → Display & Battery:** a darker screen, a shorter **Screen Off After**, and **Battery Saver**.
- **Bluetooth:** keep **AAC Quality** on **Standard**. High makes the player work harder and get warmer.
- Turn off Wi-Fi and Bluetooth when you don't need them.

## When it may be the battery itself

A worn or faulty battery drops quickly while playing, jumps down by many percent or switches the player off early. If the newest version doesn't
help, the original firmware is a good comparison: when the player does the same there, it is probably the hardware, and a case for the seller.
