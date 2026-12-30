/* Servers that speak the Subsonic or OpenSubsonic API: Navidrome, Gonic, Airsonic, Ampache, Nextcloud Music and others.
 * https://opensubsonic.netlify.app. The only file that knows it. SPDX-License-Identifier: MIT */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "md5.h"
#include "service.h"
#include "y2json.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/random.h>

#define ALWAYS "v=1.16.1&c=y2-music-sync&f=json"
#define STARRED "*starred*"          /* an id no playlist has */
#define LISTS 501

/* ---- Asking ---- */

static char *address_of(const account *a, const char *what, const char *id, const char *more) {
    char *address = NULL, *coded = y2_url_text(id);
    if (coded && asprintf(&address, "%s/rest/%s.view?%s&" ALWAYS "%s%s%s", a->url, what, a->login, *id ? "&id=" : "", coded, more) < 0)
        address = NULL;
    free(coded);
    return address;
}
/* Ask for `what` ("getPlaylist") of `id`, or "". The answer inside "subsonic-response", part of `*held`, which y2_json_free()
 * ends; or NULL, and `*problem` says why. */
static const y2_json *ask(y2_program *p, const account *a, const char *what, const char *id, y2_json **held, const char **problem) {
    static char said[200];
    char *address = address_of(a, what, id, ""), *body = NULL;
    *held = NULL;
    *problem = "The server did not answer. Is Wi-Fi on, and is the address right?";
    if (!address) return NULL;
    int status = y2_fetch(p, address, &body, NULL);
    free(address);
    if (status < 0) return NULL;
    *held = y2_json_read(body);
    free(body);
    const y2_json *answer = y2_json_at(*held, "subsonic-response");
    if (!strcmp(y2_json_text(answer, "status"), "ok")) { *problem = NULL; return answer; }
    int code = (int)y2_json_number(answer, "error.code");
    if (!answer) *problem = "There is a server, but it is not a Subsonic one at this address.";
    else if (code == 40 || code == 44) *problem = "The server does not know this user and password.";
    else if (code == 41 || code == 42)
        *problem = "This server wants an API key: leave the user empty and write the key as the password.";
    else {
        const char *words = y2_json_text(answer, "error.message");
        snprintf(said, sizeof(said), "The server says: %s", *words ? words : "it can't do that.");
        *problem = said;
    }
    return NULL;
}
static bool answers(y2_program *p, const account *a) {
    y2_json *held;
    const char *problem;
    bool there = ask(p, a, "ping", "", &held, &problem) != NULL;
    y2_json_free(held);
    return there;
}

/* ---- Login ---- */

/* The password goes nowhere, not into a file either: the server compares this. */
static void sign(account *to, const char *user, const char *secret) {
    uint8_t random[8] = {0};
    char salt[17], token[33], *name = y2_url_text(*user ? user : secret);
    if (getrandom(random, sizeof(random), 0) < 0) perror("getrandom");
    for (int i = 0; i < 8; i++) snprintf(salt + 2 * i, 3, "%02x", random[i]);
    md5(token, (const char *const[]){secret, salt, NULL});
    snprintf(to->user, sizeof(to->user), "%s", user);
    if (*user) snprintf(to->login, sizeof(to->login), "u=%s&t=%s&s=%s", name ? name : "", token, salt);
    else snprintf(to->login, sizeof(to->login), "apiKey=%s", name ? name : "");
    free(name);
}
static const char *login(y2_program *p, account *to, const char *url, const char *user, const char *secret) {
    static const struct { const char *before, *after; } ways[] = {{"https://", ""}, {"http://", ""}, {"http://", ":4533"}};
    char written[sizeof(to->url)];
    const char *problem = NULL;
    snprintf(written, sizeof(written), "%s", url);
    for (size_t n = strlen(written); n && (written[n - 1] == '/' || written[n - 1] == ' ');) written[--n] = 0;
    sign(to, user, secret);
    for (size_t i = 0; i < sizeof(ways) / sizeof(*ways); i++) {
        y2_json *held;
        bool whole = strstr(written, "://");
        if (!whole && *ways[i].after && strchr(written, ':')) break;         /* it has a port */
        int size = snprintf(to->url, sizeof(to->url), "%s%s%s", whole ? "" : ways[i].before, written, whole ? "" : ways[i].after);
        if ((size_t)size >= sizeof(to->url)) break;
        bool good = ask(p, to, "ping", "", &held, &problem);
        bool right = good || y2_json_at(held, "subsonic-response");          /* a no is an answer too */
        y2_json_free(held);
        if (good) return NULL;
        if (right || whole) return problem;
    }
    return problem ? problem : "This address is too long.";
}

/* ---- What there is ---- */

static const char *lists(y2_program *p, const account *a, song_list **found, int *count) {
    y2_json *held;
    const char *problem;
    *count = 0;
    *found = calloc(LISTS, sizeof(**found));
    if (!*found) return "There is not enough memory.";
    (*found)[(*count)++] = (song_list){STARRED, "Starred songs and albums", "Starred Songs"};
    const y2_json *answer = ask(p, a, "getPlaylists", "", &held, &problem);
    for (const y2_json *one = y2_json_first(y2_json_at(answer, "playlists.playlist")); one && *count < LISTS; one = y2_json_next(one)) {
        song_list *list = &(*found)[*count];
        const char *id = y2_json_text(one, "id"), *name = y2_json_text(one, "name");
        if (!*id || strlen(id) >= sizeof(list->id)) continue;                /* a cut id would be another list */
        snprintf(list->id, sizeof(list->id), "%s", id);
        snprintf(list->label, sizeof(list->label), "%s", name);
        snprintf(list->playlist, sizeof(list->playlist), "%s", name);
        ++*count;
    }
    y2_json_free(held);
    return problem;
}

static const char *first_text(const y2_json *from, const char *name, const char *other) {
    const char *text = y2_json_text(from, name);
    return *text ? text : y2_json_text(from, other);
}
static void hand_over(const y2_json *one, bool in_playlist, void (*take)(void *, const song *), void *with) {
    for (; one; one = y2_json_next(one)) {
        if (y2_json_number(one, "isDir") || !strcmp(y2_json_text(one, "type"), "video")) continue;
        take(with, &(song){
            .id = y2_json_text(one, "id"), .title = first_text(one, "title", "name"),
            .artist = first_text(one, "displayAlbumArtist", "artist"), .album = y2_json_text(one, "album"),
            .kind = y2_json_text(one, "suffix"), .cover = y2_json_text(one, "coverArt"),
            .track = (int)y2_json_number(one, "track"), .disc = (int)y2_json_number(one, "discNumber"),
            .size = y2_json_number(one, "size"), .in_playlist = in_playlist});
    }
}
static const char *songs(y2_program *p, const account *a, const char *list, void (*take)(void *, const song *), void *with) {
    y2_json *held, *inner;
    const char *problem;
    bool starred = !strcmp(list, STARRED);
    const y2_json *answer = ask(p, a, starred ? "getStarred2" : "getPlaylist", starred ? "" : list, &held, &problem);
    hand_over(y2_json_first(y2_json_at(answer, starred ? "starred2.song" : "playlist.entry")), true, take, with);
    for (const y2_json *one = y2_json_first(y2_json_at(answer, "starred2.album")); one && !problem; one = y2_json_next(one)) {
        const y2_json *album = ask(p, a, "getAlbum", y2_json_text(one, "id"), &inner, &problem);
        hand_over(y2_json_first(y2_json_at(album, "album.song")), false, take, with);
        y2_json_free(inner);
    }
    y2_json_free(held);
    return problem;
}

/* ---- Files ---- */

static char *song_address(const account *a, const char *id, int mp3, bool other_way) {
    char more[48] = "";
    if (mp3 && other_way) return NULL;
    if (mp3) snprintf(more, sizeof(more), "&format=mp3&maxBitRate=%d", mp3);
    /* A user who may listen but not download gets the same file as a stream. */
    else if (other_way) snprintf(more, sizeof(more), "&format=raw");
    return address_of(a, mp3 || other_way ? "stream" : "download", id, more);
}
static char *cover_address(const account *a, const char *id) { return address_of(a, "getCoverArt", id, "&size=600"); }

const service subsonic = {
    .welcome = "Music Sync copies playlists and starred music from your own server: Navidrome, Gonic, Airsonic, Ampache, Nextcloud "
               "Music and others that speak Subsonic.\n\nNext it asks for the address, such as 192.168.1.20:4533, your user and your password.",
    .ask_user = "User (empty with an API key)", .ask_password = "Password", .ask_key = "API key",
    .login = login, .answers = answers, .lists = lists, .songs = songs, .song = song_address, .cover = cover_address,
};
