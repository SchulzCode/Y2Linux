/* What this app needs from a music server, in plain words: no address, no JSON and no name of a service beyond this line.
 * The pages (main.c) and the sync (sync.c) know only this. A service is one file that fills in a `service`, as subsonic.c does.
 * SPDX-License-Identifier: MIT */
#ifndef SERVICE_H
#define SERVICE_H
#include "y2program.h"

/* How to reach the owner's server. Saved as it is, so it never holds the password. */
typedef struct {
    char url[300];                   /* https://music.example.org, no / at the end */
    char user[100];                  /* to show; may be "" */
    char login[400];                 /* what proves who asks, in the service's own form */
} account;

/* Something to switch on and off: a playlist, or all that is starred. */
typedef struct {
    char id[128];
    char label[200];                 /* in the list to choose from */
    char playlist[200];              /* the playlist it becomes on the player */
} song_list;

/* A song as the server tells of it. The texts are good until `take` returns. Unknown: "" or 0. */
typedef struct {
    const char *id, *title, *artist, *album;
    const char *kind;                /* "flac", "mp3", ... */
    const char *cover;               /* what `cover` takes */
    int track, disc;
    int64_t size;                    /* of the original file */
    bool in_playlist;                /* false: it only comes along, such as the songs of a starred album */
} song;

/* Each `const char *` answer is NULL when it worked, or what to tell the owner. */
typedef struct {
    const char *welcome;             /* before the first login: which servers, and what will be asked */
    const char *ask_user, *ask_password, *ask_key;      /* `ask_key` when the user was left empty */

    /* Try to log in, and fill `to`. `url` is as the owner wrote it: perhaps without http:// or the port. */
    const char *(*login)(y2_program *, account *to, const char *url, const char *user, const char *secret);
    bool (*answers)(y2_program *, const account *);     /* the server is still there */

    /* What there is to choose, to free(). */
    const char *(*lists)(y2_program *, const account *, song_list **, int *count);
    /* Hand over each song of a list. After an answer other than NULL they were not all. */
    const char *(*songs)(y2_program *, const account *, const char *list, void (*take)(void *with, const song *), void *with);

    /* Addresses to load from, to free(). `mp3` is 0 for the original, or the kbit/s to convert to. `other_way`: the first address
     * was refused; NULL when there is no other. */
    char *(*song)(const account *, const char *id, int mp3, bool other_way);
    char *(*cover)(const account *, const char *id);
} service;

extern const service subsonic;
#endif
