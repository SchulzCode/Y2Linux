# Apps may read the listening history: the `listening` permission

Status: phases 0 to 2 built on 2027-01-01, released in 1.0 Beta 10.4.10; measured on a player the same day (results in the [audit](roadmap-gap-audit.md)). Checked against Y2Linux `fb89b7c2` (1.0 Beta 10.4.7) and Y2Reborn `main` of the same day.
First user: [Listening Stats](https://github.com/SchulzCode/Y2Reborn/issues/416).

## Goal

An app can show what was played, for how long and when, from the data Reborn records since Beta 10.4. It can't change that data, and
the data doesn't leave the player.

`.scrobbler.log` stays what it is: a file to pass plays on to Last.fm. It has no heard time, skips, genre, album artist or time zone.

## Decisions

Proposed, and accepted with the owner's "build the listening permission like you planned" (2027-01-01).

| # | Question | Proposal |
| --- | --- | --- |
| 1 | A new permission inside the 1.0 feature freeze? | Yes; the audit entry records it |
| 2 | May an app have `listening` and `network` together? | No, for now. Then "it stays on the player" in [FOR-YOU.md](../FOR-YOU.md) stays true for every app without full access. Can be opened later, for example for ListenBrainz |
| 3 | Does it include songs that were never played? | Yes. "Not played yet" needs them, and Reborn already knows the tags of every format |

## A copy, not the database

The app gets a read-only copy with chosen fields, made by Reborn. It never gets `listening.db` itself:

- The database also holds hearts, Less Like This, the wishlist, playlist names and Last.fm's answers. An app needs none of them.
- Its tables may change with any version of Reborn. A fixed format keeps apps working.
- SQLite is not in the SDK, and a database in WAL mode can't simply be handed over as one read-only file.
- The platform would have to know Reborn's tables.

## What an app gets

In the SDK, `"api": 5`:

```c
/* ---- What was played: permission "listening" ---- */

typedef struct {
    const char *artist, *title, *album, *album_artist, *genre;   /* "" when not known */
    const char *path;                /* "sd/Artist/01 Song.flac" for y2_open_file(), or "" when it is gone */
    int year, seconds;               /* 0: not known */
} y2_song;

typedef enum { Y2_STOPPED, Y2_FINISHED, Y2_SKIPPED } y2_play_end;

typedef struct {
    int song;                        /* in songs[] */
    int64_t at;                      /* when it began, seconds since 1970, UTC; 0: the clock wasn't set */
    int zone;                        /* local time was this many seconds ahead of UTC */
    int heard;                       /* seconds that were really heard */
    y2_play_end end;
} y2_played;

typedef struct {
    const y2_song *songs;   int song_count;      /* on the player now, and those played that are gone */
    const y2_played *plays; int play_count;      /* oldest first, skipped ones too */
    int zone;                                    /* local time now */
    bool recording;                              /* Learn from What I Play is on */
} y2_listening;

/* Everything in one piece, for y2_listening_free(); NULL with errno set. No plays yet is no error. */
y2_listening *y2_listening_read(y2_program *);
void y2_listening_free(y2_listening *);
```

Songs without a play are in `songs` with no entry in `plays`. Reading a cover still needs `files`.

**Left out:** hearts, Less Like This, wishlist, playlist names, where a song was played from, sittings, screen, Bluetooth, speaker and
lyrics. A field can be added later; one that was given can't be taken back. Plays imported from Last.fm are left out as well: they have
no heard time.

## How it gets there

1. The owner opens an app. Reborn knows its permissions. With `listening`, it notes that a copy is wanted.
2. The session ends Reborn, as today. Reborn writes the song that was playing into the history first (`for_you/mod.rs`, `settle`), then
   the copy. So the last song is in it, and nothing can change until the app is left.
3. The copy is `/run/y2/listening` (0600, in memory, named in `y2p-contract`), written beside and renamed. An old one is deleted first: if writing fails, the app gets
   none, never an old one.
4. The app asks the session `{"op":"listening"}`. The session opens that one file and passes a read-only descriptor, as `file` does.
   Reasons: `not_allowed`, `busy`, `no_history`.
5. Reborn deletes the copy when it starts again, so there is none while it runs.

The format on the wire is text, a line each, fields divided by tabs, with a version in the first line. Only the SDK reads it; the format is
written down in PROGRAMS.md for programs in other languages. Readers ignore fields they don't know at the end of a line.

## Work

### Phase 0: audit
An entry in `roadmap-gap-audit.md`, a line in the feature baseline under Apps, and the three answers above.

### Phase 1: Y2Linux

| Part | Change |
| --- | --- |
| `y2p-contract/src/programs.rs` | `API` 5, `Permission::Listening`, `since` 5 |
| `session/catalog.rs` | Refuses `listening` with `network` (`manifest_listening_and_network`) |
| `session/storage.rs`, `server.rs`, `running.rs` | The request, on the thread that opens files for apps |
| `sdk/c/y2listening.c` (new), `y2program.h` | Reading, with every number and length checked |
| `sdk/y2app`, `y2sim.c`, `app_standard.py` | The permission; `y2app sim --listening empty`, `none` or a file. Without it: a made-up history that is the same each time |
| Documents | APP-GUIDE, APP-RECIPES, PROGRAMS, app-isolation, APPS, FOR-YOU ("apps you allow can read it") |

The made-up history also gives Listening Stats real pictures in the store, which today shows only its first question.

### Phase 2: Y2Reborn

| Part | Change |
| --- | --- |
| Contract | `release.py sync-contract` |
| `reborn-core/src/apps.rs` | The permission, in words: "see your songs and what you played" |
| `reborn-library` | `history/share.rs`: one query for songs, one for plays, written line by line |
| `app/reborn/src/for_you/` | A job for the copy, run after the last play at the end; deleting it |
| `tools/apps/app_source.py`, `site/apps/apps.js` | The words, and the refusal together with `network` |
| `docs/APP-STORE.md` | What to look at in such an app |

The copy is in memory and never on a partition, so neither an image nor an error report can hold it.

### Phase 3: Listening Stats
The maker moves to the new call. The time zone page, the reading of genres and lengths, and the matching of plays to files go away.

## Tests

- Contract: `listening` with `api` 4, and together with `network`, is refused. Without the permission the answer is `not_allowed`.
- The copy: skipped plays, a play without a clock, a deleted song, a song never played, tabs and line breaks in tags, an empty history.
- Private things stay private: a history with a wishlist, a heart and a playlist name, and none of them in the copy.
- SDK: cut off, empty and damaged files, with the compiler's memory checks.
- Writing fails or takes too long: no old copy is handed out, and Reborn still ends in time.

## To measure on a player before publishing

- How long the copy takes and how large it is with 1,000, 20,000 and 300,000 plays (the most Reborn keeps), and 20,000 songs. Reborn has
  to end within the session's limit. If the largest case is too slow, the copy is limited to the newest plays and says so.
- Opening an app while music plays: that song is in the copy.
- Leaving the app: the copy is gone, For You works as before.
- An older player refuses the app and says it needs a newer version.

## Not part of this

Writing to the history, a live view while music plays, reading hearts or playlists, and Y2Wrapped. Y2Wrapped stays a page of Reborn
for later, because music stops while an app is open.
