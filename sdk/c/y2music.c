/* Adding music and videos to the app's own folders. The backend (y2player.c, y2sim.c) has the storages; names, loading from the web
 * and the words for what went wrong are here. SPDX-License-Identifier: MIT */
#include "y2internal.h"
#include "y2json.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NAME_MAX_BYTES 100           /* the player takes 200: room for a number before it, and its kind after it */

/* The session's words for what is wrong. */
int y2i_music_errno(const char *reason) {
    static const struct { const char *reason; int error; } all[] = {
        {"no_space", ENOSPC}, {"no_such_storage", ENODEV}, {"not_allowed", EACCES}, {"bad_name", EINVAL}, {"not_music", EINVAL},
        {"not_video", EINVAL},
        {"read_only", EROFS}, {"card_has_errors", EROFS}, {"card_being_checked", EBUSY}, {"media_operation_in_progress", EBUSY},
        {"name_taken", EEXIST}, {"no_such_file", ENOENT}, {"too_large", EFBIG}, {"busy", EAGAIN}, {"cancelled", ECANCELED}};
    for (size_t i = 0; i < sizeof(all) / sizeof(*all); i++)
        if (!strcmp(all[i].reason, reason)) return all[i].error;
    return EIO;
}
const char *y2_music_problem(int error) {
    switch (error) {
    case ENOSPC: return "Storage is full.";
    case ENODEV: return "No SD card inserted.";
    case EROFS: return "SD card errors. Open Settings > Music & Storage > Storage to repair the card.";
    case EBUSY: case EAGAIN: return "Checking the SD card. Try again in a minute.";
    case EFBIG: return "This file is too large for the SD card.";
    case EACCES: return "This app doesn't have permission.";
    case EINVAL: case EEXIST: return "Choose a different file name.";
    case ECANCELED: return "Stopped.";
    case EBADMSG: return "The server sent no music or video.";
    case ENOENT: return "File not found.";
    default: return "Check your connection and storage. Try again.";
    }
}

int y2_music_storages(y2_program *p, y2_storage storages[2]) { return y2i_music_storages(p, storages); }

char *y2_music_name(const char *text) {
    char *name = malloc(NAME_MAX_BYTES + 2), *to = name;
    if (!name) return NULL;
    while (*text == ' ' || *text == '.') text++;
    for (const char *at = text; *at;) {
        const unsigned char c = (unsigned char)*at;
        size_t length = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
        if (strnlen(at, length) < length || (size_t)(to - name) + length > NAME_MAX_BYTES) break;
        /* Control characters of one byte and of two (C2 80 to C2 9F). */
        if (c < 32 || c == 127 || (c == 0xC2 && (unsigned char)at[1] < 0xA0)) *to++ = ' ';
        else if (length == 1 && strchr("<>:\"\\|?*/", c)) *to++ = '-';
        else { memcpy(to, at, length); to += length; }
        at += length;
    }
    while (to > name && (to[-1] == ' ' || to[-1] == '.')) to--;
    if (to == name) *to++ = '_';
    *to = 0;
    return name;
}

struct y2_music { void *file; };
static y2_music *add(y2_program *p, bool video, const char *path, int64_t size) {
    y2_music *m = calloc(1, sizeof(*m));
    if (!m) return NULL;
    m->file = y2i_music_open(p, video, path, size);
    if (m->file) return m;
    int error = errno;
    free(m);
    errno = error;
    return NULL;
}
y2_music *y2_music_add(y2_program *p, const char *path, int64_t size) { return add(p, false, path, size); }
y2_music *y2_video_add(y2_program *p, const char *path, int64_t size) { return add(p, true, path, size); }
int y2_music_write(y2_music *m, const void *data, size_t size) {
    for (const char *from = data; size;) {
        size_t part = size > 65536 ? 65536 : size;
        if (y2i_music_piece(m->file, from, part)) return -1;
        from += part; size -= part;
    }
    return 0;
}
static int finish(y2_music *m, bool keep) {
    int done = y2i_music_end(m->file, keep), error = errno;
    free(m);
    errno = error;
    return done;
}
int y2_music_keep(y2_music *m) { return finish(m, true); }
void y2_music_drop(y2_music *m) { int error = errno; if (m) finish(m, false); errno = error; }

typedef struct {
    y2_program *p;
    bool video;
    const char *path;
    y2_music *music;
    y2i_answer *answer;
    bool (*go_on)(void *, int64_t, int64_t);
    void *with;
    int64_t told;                    /* when go_on was called last */
    void (*look)(void *with, const char *data, size_t size);
} loading;
/* The server's error page in place of a song. */
static bool only_words(const loading *l) {
    const char *kind = strrchr(l->path, '.'), *type = l->answer->type;
    static const char texts[] = " .lrc .m3u .m3u8 .srt .ass .ssa .vtt ";
    char word[16];
    if (kind && (size_t)snprintf(word, sizeof(word), " %s ", kind) < sizeof(word) && strcasestr(texts, word)) return false;
    return !strncmp(type, "text/", 5) || strstr(type, "json") || strstr(type, "xml");
}
static bool take(void *with, const char *data, size_t size) {
    loading *l = with;
    if (l->answer->status != 200) return true;     /* what it says about the error is not kept */
    if (!l->music) {
        if (only_words(l)) { errno = EBADMSG; return false; }
        l->music = add(l->p, l->video, l->path, l->answer->length);
        if (!l->music) return false;
    }
    if (l->look) l->look(l->with, data, size);
    return !y2_music_write(l->music, data, size);
}
static bool still(void *with, int64_t have, int64_t all) {
    loading *l = with;
    int64_t now = y2_ms();
    if (!l->go_on || now - l->told < 100) return true;
    l->told = now;
    return l->go_on(l->with, have, all);
}
int y2_music_load(y2_program *p, const char *url, const char *const *headers, const char *path,
                  bool (*go_on)(void *with, int64_t have, int64_t all), void *with) {
    return y2_music_load_checked(p, url, headers, path, &(y2_music_check){.go_on = go_on, .with = with});
}
/* Seconds: a server that converts may think for a while. The session gives a file up after 60. */
#define PATIENCE 50
static int load(y2_program *p, bool video, const char *url, const char *const *headers, const char *path, const y2_music_check *check) {
    loading l = {.p = p, .video = video, .path = path, .go_on = check->go_on, .look = check->look, .with = check->with};
    y2i_answer answer = {.take = take, .go_on = still, .with = &l, .patience = PATIENCE};
    y2_ask ask = {.headers = headers};
    l.answer = &answer;
    int status = y2i_web(p, url, headers ? &ask : NULL, &answer);
    if (status != 200) { y2_music_drop(l.music); return status; }
    if (!l.music) { errno = EBADMSG; return -1; }    /* nothing came */
    if (check->whole && !check->whole(check->with)) { y2_music_drop(l.music); errno = EBADMSG; return -1; }
    return y2_music_keep(l.music) ? -1 : 200;
}
int y2_music_load_checked(y2_program *p, const char *url, const char *const *headers, const char *path, const y2_music_check *check) {
    return load(p, false, url, headers, path, check);
}
int y2_video_load(y2_program *p, const char *url, const char *const *headers, const char *path, const y2_music_check *check) {
    return load(p, true, url, headers, path, check);
}

static int list(y2_program *p, bool video, const char *storage, y2_music_file **files) {
    size_t size = 0, lines = 1;
    char *text = y2_read(y2i_music_list(p, video, storage), &size);
    int count = 0;
    bool whole = false;
    *files = NULL;
    if (!text) return -1;
    for (const char *at = text; *at; at++) lines += *at == '\n';
    /* The paths stand behind the files; each is shorter than its line. */
    y2_music_file *found = calloc(1, lines * sizeof(*found) + size + 1);
    char *names = found ? (char *)(found + lines) : NULL;
    for (char *line = text, *end; found && !whole && (end = strchr(line, '\n')); line = end + 1) {
        *end = 0;
        y2_json *one = y2_json_read(line);
        const char *path = y2_json_text(one, "file");
        whole = y2_json_number(one, "ok") == 1;
        if (*path) {
            size_t length = strlen(path) + 1;
            found[count++] = (y2_music_file){.path = memcpy(names, path, length), .size = y2_json_number(one, "size")};
            names += length;
        }
        y2_json_free(one);
    }
    free(text);
    /* A list cut short would make the app load, or remove, the wrong files. */
    if (!whole) { free(found); errno = EIO; return -1; }
    *files = found;
    return count;
}
int y2_music_list(y2_program *p, const char *storage, y2_music_file **files) { return list(p, false, storage, files); }
int y2_video_list(y2_program *p, const char *storage, y2_music_file **files) { return list(p, true, storage, files); }
int y2_music_remove(y2_program *p, const char *path) { return y2i_music_remove(p, false, path); }
int y2_video_remove(y2_program *p, const char *path) { return y2i_music_remove(p, true, path); }
