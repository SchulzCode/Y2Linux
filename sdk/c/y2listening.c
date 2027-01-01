/* What was played: reads the copy the player hands over. Its format is in docs/developer/PROGRAMS.md.
 * SPDX-License-Identifier: MIT */
#define _GNU_SOURCE
#include "y2internal.h"
#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define LARGEST (128 << 20)          /* 300,000 plays and 100,000 songs are about 40 MB */
enum { FIELDS = 9 };

/* All of it in one place: `told` is what the app sees, the texts of the songs point into `text`. */
typedef struct {
    y2_listening told;
    y2_song *songs;
    y2_played *plays;
    char *text;
} history;

static char *read_all(int fd) {
    struct stat found;
    char *text = NULL;
    size_t used = 0;
    if (!fstat(fd, &found)) {
        if (found.st_size > LARGEST) errno = EFBIG;
        else text = malloc((size_t)found.st_size + 1);
    }
    while (text && used < (size_t)found.st_size) {
        ssize_t n = read(fd, text + used, (size_t)found.st_size - used);
        if (n < 0 && errno == EINTR) continue;
        if (n < 0) { int error = errno; free(text); text = NULL; errno = error; }
        if (n <= 0) break;
        used += (size_t)n;
    }
    if (text) text[used] = 0;
    return text;
}

/* A whole number from `least` to `most`. */
static bool number(const char *text, int64_t least, int64_t most, int64_t *to) {
    char *end;
    errno = 0;
    long long value = strtoll(text, &end, 10);
    if (errno || end == text || *end || value < least || value > most) return false;
    *to = value;
    return true;
}
static bool whole(const char *text, int least, int most, int *to) {
    int64_t value;
    if (!number(text, least, most, &value)) return false;
    *to = (int)value;
    return true;
}

/* Cut `line` at its tabs; how many fields there are, of which the first FIELDS are kept: newer players may add some. */
static int cut(char *line, char *field[FIELDS]) {
    int count = 0;
    for (char *one; (one = strsep(&line, "\t")); count++) if (count < FIELDS) field[count] = one;
    return count;
}

static bool read_song(char *const f[FIELDS], int count, y2_song *to) {
    *to = (y2_song){.artist = f[1], .title = f[2], .album = f[3], .album_artist = f[4], .genre = f[5], .path = f[6]};
    return count >= 9 && whole(f[7], 0, 9999, &to->year) && whole(f[8], 0, INT_MAX, &to->seconds);
}
static bool read_play(char *const f[FIELDS], int count, int songs, y2_played *to) {
    int end;
    *to = (y2_played){0};
    if (count < 6 || !whole(f[1], 0, songs - 1, &to->song) || !number(f[2], 0, INT64_MAX, &to->at)
        || !whole(f[3], -86400, 86400, &to->zone) || !whole(f[4], 0, INT_MAX, &to->heard) || !whole(f[5], 0, INT_MAX, &end)) return false;
    to->end = end <= Y2_SKIPPED ? (y2_play_end)end : Y2_STOPPED;
    return true;
}

/* The first line: the format, its version, the zone now and whether plays are written down. */
static bool read_head(char *line, y2_listening *to) {
    char *f[FIELDS];
    int recording;
    if (!line || cut(line, f) < 4 || strcmp(f[0], "y2-listening") || strcmp(f[1], "1")) return false;
    if (!whole(f[2], -86400, 86400, &to->zone) || !whole(f[3], 0, 1, &recording)) return false;
    to->recording = recording;
    return true;
}

/* Whether all of it is there and right: a copy that was cut off has no `end`. */
static bool read_lines(history *h, char *rest) {
    if (!read_head(strsep(&rest, "\n"), &h->told)) return false;
    for (char *line; (line = strsep(&rest, "\n"));) {
        char *f[FIELDS];
        int count = cut(line, f);
        if (!strcmp(f[0], "end")) return true;
        if (!strcmp(f[0], "song")) {
            if (!read_song(f, count, &h->songs[h->told.song_count++])) return false;
        } else if (!strcmp(f[0], "play")) {
            if (!read_play(f, count, h->told.song_count, &h->plays[h->told.play_count++])) return false;
        }                                                         /* another kind: from a newer player */
    }
    return false;
}

/* Room for what the lines at `text` hold. */
static bool make_room(history *h) {
    size_t songs = 1, plays = 1;
    for (const char *at = h->text; at; at = strchr(at, '\n')) {
        at += *at == '\n';
        songs += !strncmp(at, "song\t", 5) || !strncmp(at, "song\n", 5);
        plays += !strncmp(at, "play\t", 5) || !strncmp(at, "play\n", 5);
        if (!*at) break;
    }
    h->songs = calloc(songs, sizeof(*h->songs));
    h->plays = calloc(plays, sizeof(*h->plays));
    return h->songs && h->plays;
}

y2_listening *y2_listening_read(y2_program *p) {
    int fd = y2i_listening(p);
    if (fd < 0) return NULL;
    history *h = calloc(1, sizeof(*h));
    if (h) h->text = read_all(fd);
    int error = !h || !h->text ? errno : !make_room(h) ? ENOMEM : !read_lines(h, h->text) ? EBADMSG : 0;
    close(fd);
    if (error) {
        if (h) y2_listening_free(&h->told);
        errno = error;
        return NULL;
    }
    h->told.songs = h->songs;
    h->told.plays = h->plays;
    return &h->told;
}

void y2_listening_free(y2_listening *listening) {
    history *h = (history *)listening;                            /* `told` is its first part */
    if (!h) return;
    free(h->songs);
    free(h->plays);
    free(h->text);
    free(h);
}
