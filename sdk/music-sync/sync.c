/* The rules of a good sync:
 *  - nothing is removed unless every list came whole, and the owner said yes;
 *  - what is there and unchanged is not loaded again, also after a break;
 *  - a full or missing storage ends it at once, one bad song doesn't.
 * The system does the rest: a file is there whole or not at all. SPDX-License-Identifier: MIT */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "sync.h"
#include "md5.h"
#include <errno.h>
#include <poll.h>
#include <search.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- What is wanted ---- */

/* Cards don't tell capital letters apart. */
static int by_path(const void *a, const void *b) { return strcasecmp(((const wanted *)a)->path, ((const wanted *)b)->path); }
static int by_id(const void *a, const void *b) { return strcmp(((const wanted *)a)->id, ((const wanted *)b)->id); }
static wanted *at_path(const sync_job *s, const char *path) {
    void *found = tfind(&(wanted){.path = (char *)path}, &s->by_path, by_path);
    return found ? *(wanted **)found : NULL;
}
static wanted *add(sync_job *s, char *path, const char *title, const char *a, const char *b, const char *c) {
    if (s->count == s->room) {
        int room = s->room ? s->room * 2 : 256;
        wanted **more = realloc(s->all, (size_t)room * sizeof(*more));
        if (!more) { free(path); return NULL; }
        s->all = more; s->room = room;
    }
    wanted *w = calloc(1, sizeof(*w));
    if (!w) { free(path); return NULL; }
    w->path = path; w->title = strdup(title);
    md5(w->key, (const char *const[]){a, "/", b, "/", c, NULL});
    tsearch(w, &s->by_path, by_path);
    return s->all[s->count++] = w;
}
static const char *first_text(const y2_json *song, const char *const *names, const char *otherwise) {
    for (; *names; names++) if (*y2_json_text(song, *names)) return y2_json_text(song, *names);
    return otherwise;
}
static bool plays(const char *kind) {
    static const char all[] = " flac mp3 aac m4a m4b ogg oga opus wav aiff aif aifc ape wv ";
    char word[16];
    return *kind && (size_t)snprintf(word, sizeof(word), " %s ", kind) < sizeof(word) && strcasestr(all, word);
}
/* The cover beside the songs, for those that carry none inside. */
static void want_cover(sync_job *s, const y2_json *song, const char *folder) {
    const char *id = y2_json_text(song, "coverArt");
    char *path;
    if (!*id || asprintf(&path, "%s/cover.jpg", folder) < 0) return;
    if (at_path(s, path)) { free(path); return; }
    wanted *w = add(s, path, "", "cover", id, "");
    if (w) { w->id = strdup(id); w->what = "getCoverArt"; w->more = "&size=600"; }
}
static wanted *want_song(sync_job *s, const y2_json *song) {
    const char *id = y2_json_text(song, "id"), *title = first_text(song, (const char *const[]){"title", "name", NULL}, "Unknown");
    const char *kind = y2_json_text(song, "suffix");
    bool as_mp3 = s->quality || !plays(kind);
    char quality[8], number[24] = "", *path = NULL, *folder = NULL;
    if (!*id || y2_json_number(song, "isDir") || !strcmp(y2_json_text(song, "type"), "video")) return NULL;
    void *had = tfind(&(wanted){.id = (char *)id}, &s->by_id, by_id);
    if (had) return *(wanted **)had;

    char *artist = y2_music_name(first_text(song, (const char *const[]){"displayAlbumArtist", "artist", NULL}, "Unknown Artist"));
    char *album = y2_music_name(first_text(song, (const char *const[]){"album", NULL}, "Unknown Album"));
    char *name = y2_music_name(title);
    int track = (int)y2_json_number(song, "track"), disc = (int)y2_json_number(song, "discNumber");
    if (track > 0 && disc > 1) snprintf(number, sizeof(number), "%d-%02d ", disc, track);
    else if (track > 0) snprintf(number, sizeof(number), "%02d ", track);
    snprintf(quality, sizeof(quality), "%d", as_mp3 ? s->quality ? s->quality : 320 : 0);

    wanted *w = NULL;
    if (artist && album && name && asprintf(&folder, "%s/%s/%s", s->storage, artist, album) > 0
        && asprintf(&path, "%s/%s%s.%s", folder, number, name, as_mp3 ? "mp3" : kind) > 0) {
        char mark[33];
        if (at_path(s, path)) {          /* two songs of one name: the later one gets a mark of its own */
            md5(mark, (const char *const[]){id, NULL});
            free(path);
            if (asprintf(&path, "%s/%s%s (%.6s).%s", folder, number, name, mark, as_mp3 ? "mp3" : kind) < 0) path = NULL;
        }
        if (path) w = add(s, path, title, id, quality, y2_json_text(song, "size"));
    }
    if (w) {
        w->song = true; w->id = strdup(id);
        w->what = as_mp3 ? "stream" : "download";
        w->more = !as_mp3 ? "" : s->quality == 128 ? "&format=mp3&maxBitRate=128"
                  : s->quality == 192 ? "&format=mp3&maxBitRate=192" : "&format=mp3&maxBitRate=320";
        w->size = as_mp3 ? 0 : y2_json_number(song, "size");
        tsearch(w, &s->by_id, by_id);
        want_cover(s, song, folder);
    }
    free(artist); free(album); free(name); free(folder);
    return w;
}
void sync_want(sync_job *s, const y2_json *song, const char *name) {
    char *text = NULL, *path = NULL, *safe = y2_music_name(name);
    size_t size = 0;
    FILE *list = *name ? open_memstream(&text, &size) : NULL;
    for (; song; song = y2_json_next(song)) {
        const wanted *w = want_song(s, song);
        /* From Playlists/ up to the app's folder, and down to the song: it works on any storage and computer. */
        if (w && list) fprintf(list, "../%s\n", strchr(w->path, '/') + 1);
    }
    if (list) fclose(list);
    if (list && safe && size && asprintf(&path, "%s/Playlists/%s.m3u8", s->storage, safe) > 0) {
        if (at_path(s, path)) {
            char mark[33];
            md5(mark, (const char *const[]){text, NULL});
            free(path);
            if (asprintf(&path, "%s/Playlists/%s (%.6s).m3u8", s->storage, safe, mark) < 0) path = NULL;
        }
        wanted *w = path ? add(s, path, name, "list", text, "") : NULL;
        if (w) { w->text = text; text = NULL; }
    }
    free(text); free(safe);
}

/* ---- What is there ---- */

/* "key path" lines: what was loaded as what. What is there under its name and key hasn't changed; one that nothing is
 * known of (the app was removed, the player went off) is the same when its size is. */
static void compare_index(sync_job *s) {
    char *index = y2_load(s->p, "index", NULL);
    for (char *line = index, *end; line && strlen(line) > 33 && (end = strchr(line, '\n')); line = end + 1) {
        *end = 0;
        wanted *w = at_path(s, line + 33);
        if (w && w->there && w->loaded == UNKNOWN) w->loaded = strncmp(line, w->key, 32) ? OTHER : SAME;
    }
    free(index);
    for (int i = 0; i < s->count; i++) {
        wanted *w = s->all[i];
        w->there = w->there && (w->loaded == SAME || (w->loaded == UNKNOWN && w->size && w->size == w->held));
    }
}
const char *sync_compare(sync_job *s) {
    y2_storage storages[2];
    int held[2] = {0}, count = y2_music_storages(s->p, storages), files = 0;
    bool there = false;
    if (count < 0) return y2_music_problem(errno);
    for (int i = 0; i < count; i++) {
        held[i] = y2_music_list(s->p, storages[i].id, &s->held[i]);
        if (held[i] < 0) return y2_music_problem(errno);
        files += held[i];
        if (strcmp(storages[i].id, s->storage)) continue;
        there = true;
        if (storages[i].problem) return storages[i].problem;
    }
    if (!there) return y2_music_problem(ENODEV);
    s->old = malloc((size_t)(files + 1) * sizeof(*s->old));
    if (!s->old) return "There is not enough memory for so many songs.";
    for (int i = 0; i < count; i++)
        for (int k = 0; k < held[i]; k++) {
            y2_music_file *file = &s->held[i][k];
            wanted *w = at_path(s, file->path);
            if (w) { w->there = true; w->held = file->size; }
            else { s->old[s->old_count++] = file; s->old_size += file->size; }
        }
    compare_index(s);
    for (int i = 0; i < s->count; i++) {
        const wanted *w = s->all[i];
        s->songs += w->song;
        if (w->there || !w->song) continue;
        s->missing++;
        s->missing_size += w->size;
    }
    return NULL;
}
static bool is_song(const char *path) {
    const char *kind = strrchr(path, '.');
    return kind && plays(kind + 1);
}
int sync_remove_old(sync_job *s) {
    int songs = 0;
    for (int i = 0; i < s->old_count; i++) {
        if (y2_music_remove(s->p, s->old[i]->path) && errno != ENOENT) return -1;
        songs += is_song(s->old[i]->path);
    }
    return songs;
}

/* ---- Loading ---- */

static void save_index(const sync_job *s) {
    char *text = NULL;
    size_t size = 0;
    FILE *to = open_memstream(&text, &size);
    for (int i = 0; to && i < s->count; i++)
        if (s->all[i]->there) fprintf(to, "%s %s\n", s->all[i]->key, s->all[i]->path);
    if (to && !fclose(to)) y2_save(s->p, "index", text, size);
    free(text);
}
typedef struct { const sync_job *s; const wanted *w; int done; bool stopped; } step;
static bool go_on(void *with, int64_t have, int64_t all) {
    step *at = with;
    if (!all) all = at->w->size;
    int part = all > 0 ? (int)(have * 100 / all) : -1;
    at->stopped = !at->s->show(at->s->with, at->w->title, at->done, at->s->missing, part);
    return !at->stopped;
}
/* The status of the server, or -1 with errno set. */
static int load_one(step *at) {
    const sync_job *s = at->s;
    const wanted *w = at->w;
    if (w->text) {
        y2_music *file = y2_music_add(s->p, w->path, (int64_t)strlen(w->text));
        if (!file) return -1;
        if (y2_music_write(file, w->text, strlen(w->text))) { y2_music_drop(file); return -1; }
        return y2_music_keep(file) ? -1 : 200;
    }
    char *address = server_address(s->from, w->what, w->id, w->more);
    int status = address ? y2_music_load(s->p, address, NULL, w->path, go_on, at) : -1, error = errno;
    /* A user who may listen but not download gets the same file this way. */
    if (!strcmp(w->what, "download") && (status > 400 || (status < 0 && error == EBADMSG))) {
        free(address);
        address = server_address(s->from, "stream", w->id, "&format=raw");
        status = address ? y2_music_load(s->p, address, NULL, w->path, go_on, at) : -1;
        error = errno;
    }
    free(address);
    errno = error;
    return status;
}
static bool storage_is_out(int error) {
    return error == ENOSPC || error == ENODEV || error == EROFS || error == EBUSY || error == EAGAIN || error == EACCES;
}
const char *sync_load(sync_job *s, int *loaded, int *failed) {
    static const int pauses[] = {2, 5, 10};
    const char *why = NULL;
    *loaded = *failed = 0;
    save_index(s);                       /* without what is to be replaced */
    for (int i = 0; !why && i < s->count; i++) {
        wanted *w = s->all[i];
        step at = {.s = s, .w = w, .done = *loaded + *failed};
        if (w->there) continue;
        int status = load_one(&at), error = errno;
        for (int again = 0; status < 0 && error == EIO && !at.stopped && again < 3; again++) {
            for (int64_t until = y2_ms() + pauses[again] * 1000; !at.stopped && y2_ms() < until; poll(NULL, 0, 100)) go_on(&at, 0, 0);
            if (!at.stopped) { status = load_one(&at); error = errno; }
        }
        w->there = status == 200;
        if (w->there) { *loaded += w->song; if (*loaded % 10 == 0) save_index(s); continue; }
        if (at.stopped || error == ECANCELED) why = "";
        else if (status < 0 && storage_is_out(error)) why = y2_music_problem(error);
        else if (status < 0 && error == EIO) {
            /* One song the server can't give, or no server any more? */
            y2_json *held;
            if (!server_ask(s->p, s->from, "ping", "", &held, &why)) why = "The connection to the server was lost.";
            y2_json_free(held);
        }
        if (!why) *failed += w->song;
    }
    save_index(s);
    return why;
}

static void leave(void *node) { (void)node; }
void sync_free(sync_job *s) {
    tdestroy(s->by_path, leave); tdestroy(s->by_id, leave);
    for (int i = 0; i < s->count; i++) {
        wanted *w = s->all[i];
        free(w->path); free(w->id); free(w->text); free(w->title); free(w);
    }
    free(s->all); free(s->held[0]); free(s->held[1]); free(s->old);
    *s = (sync_job){0};
}
