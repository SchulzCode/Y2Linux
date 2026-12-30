# Cartridge: Game Boy games and their controls

Status: **Cartridge 2 needs Beta 10.3 or newer.** Older versions of Y2Linux keep Cartridge 1, which has other buttons.

Cartridge plays your own Game Boy and Game Boy Color games. You get it in **Get Apps** (hold **Back** on Home).

## The controls

![The Controls page of Cartridge](https://schulzcode.github.io/Y2Reborn/img/cartridge-controls.png)

| On the player | In the game |
| --- | --- |
| **Press an edge of the wheel** (top, right, bottom, left) | Up, right, down, left |
| **Centre button** | A |
| **Volume +** | B |
| **Volume –**, short press | Start |
| **Volume –**, held | Select |
| **Power, held for 1 second** | **Cartridge's menu** |
| Power, short press | Pause and screen off |
| Turning the wheel | Nothing |

**Try them first:** Cartridge shows this page when you open it for the first time. Press any button there and it lights up with
what it does. You find it again in the menu under **Controls**.

## How do I get out of a game?

**Hold Power for one second.** The menu opens. Choose **Library** for your other games. In the library, hold Power again (or
press Volume +) and you are back in Reborn. Your place in the game is kept.

- **Holding Back does not leave Cartridge**, unlike other apps. Back is the top edge of the wheel, so it is Up in a game.
- Don't hold Power for three seconds: that turns the player off, as everywhere.

## How do I change the volume?

The volume buttons are B, Start and Select in a game. **Hold Power, then choose Volume** and press the left or right edge.

## Why these buttons?

Putting a Game Boy's controls on this player is hard. A Game Boy has eight buttons, and you often press several of them at once.
The Y2 was made for music: it has the wheel's four edges, the centre button, two volume buttons and Power. That leaves seven for
the game, because Power has to stay free for the menu and the screen.

So one button has to do two jobs. We chose Volume –, for the two that games need least:

- **B has a button of its own,** because you hold it to run while you move and press A.
- **Start counts when you let go,** because only then is it clear that you didn't want Select.
- **Start and Select together don't work.** Some games use that to restart; choose **Restart** in the menu.
- **The wheel does nothing,** because a thumb on its way to an edge turns it by accident.

It takes a few minutes to get used to. The buttons can't be changed at the moment.

## Your games

Cartridge comes without games. Copy your own files (`.gb` or `.gbc`, unpacked) into a folder named **Games** on Internal Storage
or the SD card. A save from another emulator is used too: put the `.sav` file beside the game, under the same name.

## The menu

| | |
| --- | --- |
| **Continue** | Back to the game (also: Volume +) |
| **Save State, Load State** | Keep this moment, and go back to it. There is one for each game; saving again replaces it. |
| **Speed** | Normal, 2× or 3× |
| **Volume** | Left and right edge |
| **Controls** | The page above |
| **Restart** | As if switched off and on. What the game saved itself stays. |
| **Library** | Your other games |

Bluetooth headphones can't play the sound of apps.
