# Audiobooks

Since **Y2Linux 1.0 Beta 8.19** the Reborn player has a place of its own for audiobooks: it
remembers where you stopped in every book, moves by chapter, plays at the speed you like and can
stop by itself when you fall asleep. Books never mix with your music.

## Where to put books

Copy books to Internal Storage or the SD card, in any of these ways:

- **A folder named `Audiobooks`, `Hörbücher` or `Hörspiele`** (any capitals, anywhere), with one folder per
  book inside. An author folder in between is fine:
  `Audiobooks/Michael Ende/Momo/01.mp3`, `02.mp3`, …
  Folders called `CD 1`, `Disc 2`, `Part 3` (or `Teil 3`) inside a book belong to that book.
- **Any `.m4b` file**, wherever it is: one file is one book. Several `.m4b` files make one book
  only when they share the same album tag (`Book Part 1.m4b`, `Book Part 2.m4b`).
- **Files tagged with the genre `Audiobook`, `Hörbuch` or `Hörspiel`.**

A book's name comes from its album tag, else its folder (or file); the author from its album
artist or artist tag, else an author folder. Parts play in disc order, then folder order, then by
track number (when every file has one), then by file name, where `2` comes before `10`.

### Series

Books of one series stand on **Audiobooks** as one row (with the first book's cover); open it to
see its books in series order. Two or more books make a series when they share either

- **a series tag**: `SERIES` (with `SERIES-PART` for the place, as Audiobookshelf, Mp3tag and
  Audible downloads write it), ID3 `MVNM` (with `MVIN`), or else the grouping tag; or
- **a folder** inside the Audiobooks folder, one folder per book or one `.m4b` per book:
  `Hörspiele/Die drei ???/001 Der Super-Papagei/…`, `Audiobooks/Discworld/01 The Colour of Magic.m4b`.

Inside a series, books play in their `SERIES-PART` order (`1`, `2`, `2.5`, `10`), else by name
with `2` before `10`. The series row stands where its most recently heard book would. Switch it
off under **Settings → Home & Lists → Sorting → Audiobook Series** to list every book on its own.
The tags are read once after the update: only audiobook files are read again, not your music.

Books are not songs: they stay out of Songs, Albums, Artists, Genres, Folders, Cover Flow,
search's music results, Shuffle and the counts, and they are never scrobbled to Last.fm.

## Listening

**Home → Audiobooks** appears once your library holds a book (switch it off and on under
**Settings → Home & Lists → Home Menu**). Books you are listening to come first, the last one you
listened to at the top, with *Chapter 3 of 12 · 45 %*; new books follow A to Z, finished books
come last.

Open a book to see its chapters, how far you are and how long it still runs:

| Button | What it does |
| --- | --- |
| **Continue** (**Play** for a new book) | Goes on where you stopped, a little before. |
| **Start Over** | From the first chapter. |
| A chapter | Plays from the start of that chapter. |

Hold Select on a book for **Continue**, **Start Over**, **Mark as Finished** (or **Not Finished**)
and **Forget Progress**.

**Chapters** are the book's own chapter marks when its files have them (M4B, MP3 and Ogg files
usually do), otherwise each file is a chapter. While a book plays:

- **Next / Previous** go to the next or previous chapter when its start is less than 10 minutes
  away; further away they skip 30 seconds (so a press in a pocket never costs you an hour of a long
  chapter). Previous more than 5 seconds into a chapter goes back to that chapter's start. Next in
  the last chapter does nothing: your place is never lost.
- Hold Select on Now Playing for **Previous Chapter** and **Next Chapter**: they go to the chapter
  start however far away it is.
- **Holding Next / Previous** winds through the book: 10 seconds a step at first, then half a
  minute, then a minute.
- Now Playing shows the chapter, the book and its author, the chapter's progress and how much of
  the book is left. Bluetooth headphones and car radios see the chapter as the title.
- Shuffle, Repeat and Crossfade never apply to books; your music settings stay as they are.

## Where you stopped

Reborn keeps your place in every book (every few seconds while it plays, when you pause, change
chapter, switch to music and when the player turns off), also across restarts, updates and a
library rebuild. When you continue, it goes back a little so you can find your way in again:
5 seconds after a short pause, 15 seconds after more than ten minutes, 30 seconds after a day.
Renaming or moving a book's folder keeps its place.

A book that has played to its end is **Finished** and starts over next time.

## Speed

On **Now Playing**, hold **Select** and choose **Speed**. Turn the wheel to adjust playback
from 0.5× to 2× in 0.05× steps. Press **Select** to save or **Back** to cancel. Reborn keeps the
narrator’s pitch and remembers the speed for each book. Music plays at normal speed.

## Sleep timer

Hold **Select** on Now Playing and choose **Sleep Timer**. Pick a duration from 5 to 180 minutes, **End of Chapter**
or **End of Book**. For music, the last two options are **End of Song** and **End of Queue**.
A timed session fades out over the last ten seconds. **End of Chapter** pauses at the start of
the next chapter. Now Playing shows the remaining time. Choose **Off** to cancel the timer.
Restarting the player also cancels it.

## Good to know

- Very long single-file books play and seek normally (tested with a 10.5-hour M4B; books up to
  about 36 hours of AAC at 44.1 kHz). Opening such a book takes a moment more memory than a song.
- An M4B that carries its cover as a video track plays (the video part is ignored).
- A paused book with Bluetooth headphones connected keeps the player awake for 15 minutes, so the
  headphones' own play button can continue it.
