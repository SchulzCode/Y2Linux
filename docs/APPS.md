# Apps: other programs on your player

Status: **in Beta 9.3.76 and later; the store, the drawer and locked-in apps since Beta 9.3.80.** Tried on one player so far.

Reborn, the music player, is one program on Y2Linux. You can put others beside it: a game, a reader, a tool, or a
different start screen in place of Reborn. Updates keep what you installed.

> **On Beta 9.3.76 to 9.3.79** an app can use everything on the player. Update before you install apps.

## What an app can do

Before you install a store app, the player shows the permissions it requests. Sound, internet access,
vibration and read-only access to your files are separate permissions. Store apps can’t access your
system settings, passwords or another app’s private data.

**Adding music (Beta 10.1 and later)** is a separate permission. Choose Internal Storage or the SD card.
The app can add, replace and delete songs only in its own folder, `App Music/<id>`. When you return to
Reborn, the library reflects those changes. Uninstalling the app leaves the music in place.

**Adding videos (Beta 10.5 and later)** works the same way, with a permission and a folder of its own, `App Videos/<id>`.

A small cloud marks songs, videos, albums and playlists that an app keeps on the player. **Song Info** says which app.

Keep a sync app open until the transfer finishes. The screen can turn off, but music playback stops.
**Exit the app before removing the SD card.** The project hasn’t tested removing it during a sync.

**Seeing what you played (Beta 10.4.10 and later)** is a separate permission. Such an app can read a list of your songs, when you played each
one, and whether you finished it. It can't change that list, doesn't see your favorites, playlists or wishlist, and isn't allowed to use
the internet. **Settings → Music & Storage → Listening History** turns the recording off or clears it.

### Media Sync

Media Sync is in the store, under Music & Sync. It brings music from your own servers, Jellyfin, Navidrome and others that speak
Subsonic, and movies and shows from Jellyfin. Videos need Beta 10.5.

1. Turn on Wi-Fi, open Media Sync and choose **Add Server**.
2. **Jellyfin:** choose your server. The player shows a code; enter it in Jellyfin under **Quick Connect**.
   **Navidrome, Subsonic:** scan the QR code with your phone, in the same Wi-Fi, and enter the address, user and password there.
   The page isn't encrypted, so use it in your own Wi-Fi only. You can also write with the wheel.
3. Choose playlists, favorites, artists, albums, movies or shows, then **Sync Now**.

**Shows:** choose the next 3, 5 or 10 unwatched episodes, or all. They begin after the last one watched **on the server**. Once you mark
episodes as watched there, the next sync brings new ones and asks before it removes the old ones. What you watch on the player isn't
reported to the server.

**Video Quality:** small videos the player can show come as they are. Your server makes the others fit the screen first, which takes it
a while: a movie of two hours is about 835 MB, or 401 MB with **Smaller**. Subtitles come along when they are text and the server
shows them by default.

**Music Quality** keeps the songs as they are or has the server make smaller MP3s. Removing a server asks whether its files stay.
Large libraries, a full SD card and battery use haven't been tested.

Developers find a smaller example in [Music Sync](developer/SYNC-APPS.md).

A few programs need **full access**, mostly start screens. They are never in the store, and the player asks you first.
Those can change everything: install them only from people you trust.

## Get apps from the store

You start with Reborn alone. What is in the store appears here and
on [the website](https://schulzcode.github.io/Y2Reborn/apps/).

Hold **Back** on Home, then **Get Apps**, with Wi-Fi on. Turn back to the category to
see only games, for example, or one further to the search. An app's page shows its screens; read what it may use, then **Install**. The store's apps are built from
their source code and looked at by a person before they are in it. If one turns out to be bad it is taken back: the player
says why and doesn't open it any more.

## Add an app by hand

An app is one folder with a file named `manifest.json` in it.

1. Connect the player to your computer, or put its SD card into the computer.
2. Make a folder named **Apps** on Internal Storage or on the SD card, if there is none.
3. Copy the app's folder into it, so that you have, for example, `Apps/hello/manifest.json`.
4. On the player, hold **Back** on Home. The app is there, dimmed, after the ones you have.
5. Choose it, then **Install**. The player copies it to its own storage; you can delete the folder in **Apps**
   afterwards.

## Use it

- **Your apps:** hold **Back** for about a second on Reborn's Home. The wheel goes along the top row, the bottom row and on
  to the next page; **Back** returns to Home. A button of your own can open them too: the command **App Drawer** in
  Settings > Buttons & Wheel > Buttons.
- **Open:** Select. **Music stops while an app is open**, because one program runs at a time.
- **Everything else about an app:** hold **Select** on it: Update, Move, About This App, Remove.
- **Leave:** hold **Back** for about a second. (A game may need Back itself: then hold **Power** for a second for its menu, as in
  [Cartridge](CARTRIDGE.md).) Reborn comes back with the same page of apps, and with your queue and
  your place in the song.
- **Update:** copy the new folder over the old one in **Apps**, then hold Select on it and choose **Update**. Apps from
  the store update there too, or all together under **Manage > Update All**. What the app saved stays.
- **Remove:** hold Select on it, **Remove**. What it saved is removed too. Music and videos it added stay; delete them with a
  computer, in `App Music` and `App Videos`, or in the app before you remove it, if it offers that.

## Start with something other than Reborn

Some programs are made to be the start screen. They have **Start with the Player** instead of Open, and the player
starts them in place of Reborn from then on, also after an update.

To get Reborn back:
- choose Reborn in that program, if it offers it, or
- hold **Back** while the player starts; then **Manage > Start Screen > Reborn** in your apps makes it stay.

If such a program crashes three times in a row or doesn't report within 30 seconds that it is ready, Reborn starts by
itself, and **Manage** in your apps says why. To try again, choose the program and **Start with the Player**. (Up to Beta 9.3.80
that needs a restart of the player.)

## If something doesn't work

| What you see | What it means |
| --- | --- |
| Where are my apps? | Hold **Back** on Home. Since Beta 10 they are no longer a row on Home. |
| My app isn't in the list | Check that the folder is `Apps/<name>/manifest.json`, not one folder deeper. |
| A grey name with a few words beside it | That folder can't be used; the words say why. Ask the person who made the app. |
| "needs a newer Y2Linux" | Update the player. |
| "… stopped by itself the last time" | The app crashed. Your music and settings are not affected by that alone. |

A fault in an app belongs with the person who made it. A fault in installing, opening or leaving apps belongs in
[our issues](https://github.com/SchulzCode/Y2Linux/issues).

## Make your own

[Make an app](developer/APP-GUIDE.md): from an empty folder to an app in the store. You try it in a window on your computer.
You need no change to Reborn or Y2Linux. [Submit an app](https://schulzcode.github.io/Y2Reborn/apps/submit.html) has every step in short.
