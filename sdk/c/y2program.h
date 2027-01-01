/* An app for Y2Linux: the screen, the buttons, text, files, sound and the web, in one small library.
 * SPDX-License-Identifier: MIT
 *
 * The guide is docs/developer/APP-GUIDE.md. What an app may use is in its manifest.json; a call that needs a
 * permission it has not got fails, here and on a PC.
 *
 * One program is in front and has the screen and the buttons to itself. The player owns Power: it
 * tells the program when the screen goes dark and comes back (y2_wait handles both), puts the
 * player to sleep, and ends the program with SIGTERM. Holding Back leaves an app, unless its manifest says
 * "buttons": "game" ("api": 4): then every button is its own, and holding Power sends Y2_MENU. */
#ifndef Y2PROGRAM_H
#define Y2PROGRAM_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

typedef struct y2_program y2_program;

/* ---- Start and end ------------------------------------------------------------------------- */

/* Open the screen and the buttons and connect to the session; NULL with errno set. */
y2_program *y2_open(void);
void y2_close(y2_program *);

/* ---- Buttons ------------------------------------------------------------------------------- */

/* Milliseconds from a clock that only goes forward: for animations and to measure time. */
int64_t y2_ms(void);

enum y2_button { Y2_SELECT = 28, Y2_WHEEL_BACK = 103, Y2_PREVIOUS = 105, Y2_NEXT = 106,
                 Y2_WHEEL_ON = 108, Y2_VOLUME_DOWN = 114, Y2_VOLUME_UP = 115, Y2_BACK = 158, Y2_PLAY = 164 };

typedef enum {
    Y2_NOTHING,   /* the time passed */
    Y2_PRESSED,   /* `button` went down, or the wheel moved one step */
    Y2_RELEASED,
    Y2_REDRAW,    /* the screen is back: draw and y2_present() */
    Y2_END,       /* leave now (SIGTERM) */
    Y2_MENU       /* Power was held in an app with "buttons": "game": show a menu that also leaves the app */
} y2_event_kind;

typedef struct { y2_event_kind kind; int button; } y2_event;

/* The next event, waiting at most `ms` (-1: for good). */
y2_event y2_wait(y2_program *, int ms);

/* ---- Drawing ------------------------------------------------------------------------------- */

int y2_width(const y2_program *);
int y2_height(const y2_program *);
/* The picture to draw: 0xRRGGBB, y2_width() pixels a row, kept between frames. */
uint32_t *y2_pixels(y2_program *);
void y2_fill(y2_program *, int x, int y, int w, int h, uint32_t colour);
/* A picture of w x h pixels, 0xAARRGGBB (AA 255: solid, 0: nothing). */
void y2_image(y2_program *, int x, int y, int w, int h, const uint32_t *pixels);
/* A part of a larger picture that is `across` pixels wide: w x h pixels from px, py. For sprites in one file. */
void y2_image_part(y2_program *, int x, int y, const uint32_t *pixels, int across, int px, int py, int w, int h);
/* Like y2_fill with 0xAARRGGBB: what is below shines through. */
void y2_shade(y2_program *, int x, int y, int w, int h, uint32_t colour);
/* Shapes with smooth edges, 0xRRGGBB. A line has round ends; `radius` of a ring is to the middle of its `width`. */
void y2_line(y2_program *, float x0, float y0, float x1, float y1, float width, uint32_t colour);
void y2_disc(y2_program *, float cx, float cy, float radius, uint32_t colour);
void y2_ring(y2_program *, float cx, float cy, float radius, float width, uint32_t colour);
/* Show the picture. The first one ends the start: the light goes on. Nothing while dark. */
int y2_present(y2_program *);

/* Text is UTF-8: Latin, Greek and Cyrillic letters and common signs; others show as a box. */
typedef enum { Y2_SMALL, Y2_NORMAL, Y2_LARGE } y2_size;
/* Text of normal size with its top left corner at x, y; the x after it. */
int y2_text(y2_program *, int x, int y, const char *text, uint32_t colour);
int y2_text_height(void);
int y2_text_sized(y2_program *, int x, int y, const char *text, uint32_t colour, y2_size size);
int y2_text_width(const char *text, y2_size size);
int y2_line_height(y2_size size);
/* How many bytes of `text` fit into `width`, ending at a space where there is one. */
size_t y2_text_fit(const char *text, int width, y2_size size);

/* ---- Pictures and fonts from files --------------------------------------------------------- */

/* A file of the app's folder `assets`, whole, with a 0 after it, to free(); NULL with errno set. At most 32 MB. */
char *y2_asset(const char *name, size_t *size);
/* The same for a descriptor, such as one of y2_open_file(); it is closed. */
char *y2_read(int fd, size_t *size);

/* A PNG or JPEG picture as pixels for y2_image(), to free(); NULL when it is none, damaged, or has over 16 million pixels. */
uint32_t *y2_picture(const void *data, size_t size, int *w, int *h);
/* The same picture in another size, to free(). Smaller is smooth, larger keeps its hard pixels. */
uint32_t *y2_resize(const uint32_t *pixels, int w, int h, int to_w, int to_h);

/* A TrueType or OpenType font of the app's own, for other letters and sizes; Chinese, Japanese and Korean work with a
 * font that has them. `height` is a line's, 4 to 400 pixels. Keep `data` until it is closed, and use fonts you trust:
 * the app's own, never one from the internet or a card. NULL with errno set. */
typedef struct y2_font y2_font;
y2_font *y2_font_open(const void *data, size_t size, int height);
void y2_font_close(y2_font *);
/* As y2_text, y2_text_width, y2_line_height and y2_text_fit. */
int y2_font_text(y2_program *, y2_font *, int x, int y, const char *text, uint32_t colour);
int y2_font_width(const y2_font *, const char *text);
int y2_font_height(const y2_font *);
size_t y2_font_fit(const y2_font *, const char *text, int width);

/* ---- Dark screen and sleep ----------------------------------------------------------------- */

/* The screen is on. Stop animations while it is not. */
bool y2_lit(const y2_program *);
/* Keep the player awake while the screen is dark (it plays sound, it copies files). */
void y2_keep_awake(y2_program *, bool on);
/* Keep the screen on without a button press, for what is watched or read along: a film, a score, a timer. The screen
 * costs the most battery of all, so end it with the film, and while it is paused. Power still darkens the screen, and the
 * player lets go of it on a low battery, after three hours without a button, and when y2_wait isn't called any more.
 * Without it the screen goes dark after the time the owner chose. Players before 1.0 Beta 10.6 take no notice. */
void y2_keep_lit(y2_program *, bool on);

/* ---- The app's own files (no permission needed) -------------------------------------------- */

/* Save `size` bytes as `name`, whole or not at all; 0, or -1 with errno set. */
int y2_save(y2_program *, const char *name, const void *data, size_t size);
/* What was saved as `name`, with a 0 after it, to free(); NULL when there is none. */
char *y2_load(y2_program *, const char *name, size_t *size);

/* ---- Internal Storage and the SD card, to read: permission "files" ------------------------- */

/* `name` is "internal/..." or "sd/...". A descriptor to read from, or -1. */
int y2_open_file(y2_program *, const char *name);
typedef struct { char name[256]; bool folder; } y2_entry;
/* What a folder holds, sorted, folders first: the number of entries, and the entries to free(); or -1. */
int y2_list(y2_program *, const char *name, y2_entry **entries);

/* ---- What was played: permission "listening" (manifest: "api": 5; not together with "network") ---- */

/* Reborn writes down what plays, skipped songs too. An app reads a copy from the moment it was opened: music stops
 * while it is open, so nothing is missing. */
typedef struct {
    const char *artist, *title, *album, *album_artist, *genre;   /* "" when not known; several artists or genres: "A;B" */
    const char *path;                /* "sd/Artist/01 Song.flac" for y2_open_file(), or "" when it isn't on the player now */
    int year, seconds;               /* 0: not known */
} y2_song;
typedef enum {
    Y2_STOPPED,                      /* paused and left there, or switched off: says nothing about the song */
    Y2_FINISHED,
    Y2_SKIPPED                       /* another song was wanted */
} y2_play_end;
typedef struct {
    int song;                        /* in `songs` */
    int64_t at;                      /* when it began, seconds since 1970, UTC; 0: the player didn't know the time */
    int zone;                        /* local time was this many seconds ahead of UTC */
    int heard;                       /* seconds that were really heard: less than the song's, or more when a part was repeated */
    y2_play_end end;
} y2_played;
typedef struct {
    const y2_song *songs;            /* those on the player, and those played before that are gone */
    int song_count;
    const y2_played *plays;          /* oldest first; those with no time come before the others */
    int play_count;
    int zone;                        /* local time now, seconds ahead of UTC */
    bool recording;                  /* the owner has Learn from What I Play on */
} y2_listening;
/* Everything in one piece, for y2_listening_free(). A new player has songs and no plays: that is no error. NULL with errno
 * set: ENOENT there is no history to read, EBADMSG it is damaged. Show y2_working() first: a large one takes a moment. */
y2_listening *y2_listening_read(y2_program *);
void y2_listening_free(y2_listening *);

/* ---- Adding music: permission "music" (manifest: "api": 3) ----------------------------------- */

/* An app has one folder of its own on each storage, "App Music/<id>", and can write, list and remove music there and
 * nowhere else. Reborn finds what is new by itself when the app is left. A `path` is "internal/..." or "sd/...", without
 * that folder: "sd/Artist/Album/01 Song.flac". Folders are made as needed, at most five deep. Allowed are the kinds of
 * music Reborn plays, covers (jpg, png), lyrics (lrc) and playlists (m3u, m3u8). */

typedef struct {
    char id[12];                     /* "internal" or "sd": what a path begins with */
    const char *name;                /* "Internal Storage" or "SD card" */
    int64_t free, total;             /* bytes; `free` is what an app may still use */
    const char *problem;             /* why nothing can be added now, in words, or NULL */
} y2_storage;
/* The storages that are there: how many, or -1 with errno set. The SD card comes and goes: ask when it matters. */
int y2_music_storages(y2_program *, y2_storage storages[2]);

/* A name for a file or folder from any text, such as a title: without what a storage can't have. To free(). */
char *y2_music_name(const char *text);

/* Load a file from the web to `path`, of any size. The status (200: it is in its place), or -1 with errno set. Anything
 * else than 200 leaves no file, and neither does a load that ends early. `headers` may be NULL; with them it goes to this
 * address alone, as y2_request(). `go_on` is called several times a second, or NULL: draw there, call y2_wait(p, 0), and
 * return false to stop (errno ECANCELED). `all` is 0 while the size isn't known.
 * An answer that is a text or JSON where music was asked for is the server's error message: -1 with errno EBADMSG. */
int y2_music_load(y2_program *, const char *url, const char *const *headers, const char *path,
                  bool (*go_on)(void *with, int64_t have, int64_t all), void *with);

/* The same, looked at before it is kept. A server that converts a song doesn't know its size, and when its converter stops
 * early the load still ends like a good one. So count what comes, and say at the end whether it was all. */
typedef struct {
    bool (*go_on)(void *with, int64_t have, int64_t all);       /* as above, or NULL */
    void (*look)(void *with, const char *data, size_t size);    /* each piece as it comes, or NULL */
    bool (*whole)(void *with);       /* false: keep nothing, -1 with errno EBADMSG; or NULL */
    void *with;
} y2_music_check;
int y2_music_load_checked(y2_program *, const char *url, const char *const *headers, const char *path, const y2_music_check *);

/* The same by hand, for what doesn't come from the web. `size` is its size, or -1. One file at a time. */
typedef struct y2_music y2_music;
y2_music *y2_music_add(y2_program *, const char *path, int64_t size);
int y2_music_write(y2_music *, const void *data, size_t size);
/* Put it in its place, over an older one of this name; or let it go. Both end it. 0, or -1 with errno set. */
int y2_music_keep(y2_music *);
void y2_music_drop(y2_music *);

/* What the app has added to a storage ("sd"): how many files, and they, in one free(); or -1. */
typedef struct { const char *path; int64_t size; } y2_music_file;
int y2_music_list(y2_program *, const char *storage, y2_music_file **files);
/* Remove a file it added, and the folders that leaves empty. */
int y2_music_remove(y2_program *, const char *path);
/* What the last of these (errno) means, in words for the owner. */
const char *y2_music_problem(int error);

/* ---- Adding videos: permission "video" (manifest: "api": 6) ----------------------------------- */

/* As with music, in a folder of its own: "App Videos/<id>". Reborn shows what is there in Videos. Allowed are mp4, m4v, mov,
 * mkv, webm and avi, subtitles of the same name beside them (srt, ass, ssa, vtt) and pictures (jpg, png). y2_music_storages,
 * y2_music_name, y2_music_write, y2_music_keep, y2_music_drop and y2_music_problem are for both.
 * The player shows H.264, MPEG-4 (Xvid), VP8 and VP9, on 480 x 360: have a server make larger ones smaller. An SD card with
 * FAT32 takes no file of 4 GB or more (errno EFBIG). */
int y2_video_load(y2_program *, const char *url, const char *const *headers, const char *path, const y2_music_check *);
y2_music *y2_video_add(y2_program *, const char *path, int64_t size);
int y2_video_list(y2_program *, const char *storage, y2_music_file **files);
int y2_video_remove(y2_program *, const char *path);

/* ---- The battery ("api": 6) ------------------------------------------------------------------- */

/* 0 to 100, as Reborn shows it, and whether it is charging (or NULL); -1 when it isn't known. For a warning before long work. */
int y2_battery(y2_program *, bool *charging);

/* ---- Sound: permission "sound" ------------------------------------------------------------- */

typedef struct y2_sound y2_sound;
/* Open the output for 16 bit samples of 1 or 2 channels; NULL when there is none. The player stays
 * awake while it is open. */
y2_sound *y2_sound_open(y2_program *, int rate, int channels);
/* Give it frames; how many it took (it holds about 0.2 s: 0 means full, wait a little), or -1. */
int y2_sound_write(y2_sound *, const int16_t *samples, int frames);
/* For sound made as it is needed, such as a game's: how many frames are not heard yet, or -1 as y2_sound_write(). It begins
 * to play what was given, however little; without it the output waits until it is full. Give more while it is under
 * 0.06 s, and the sound stays close to the picture. */
int y2_sound_waiting(y2_sound *);
void y2_sound_close(y2_sound *);

/* Sounds over one another, for games: start them with y2_play() and call y2_play_on() at least every 20 ms while the
 * sound is open. Not together with y2_sound_write(). A sound is heard about 0.1 s after y2_play().
 *
 * Play mono samples of the output's rate, once or in a loop, `left` and `right` from 0 to 100. Keep the samples until
 * they were played. A number for the calls below, or 0 when 16 sounds play already. */
int y2_play(y2_sound *, const int16_t *samples, int frames, bool loop, int left, int right);
/* The same, `delay` frames after what is mixed already: music keeps its beat however long a picture takes. */
int y2_play_in(y2_sound *, int delay, const int16_t *samples, int frames, bool loop, int left, int right);
/* The frames mixed since the sound was opened: the clock y2_play_in() counts from. They are heard about 0.1 s later. */
int64_t y2_play_clock(const y2_sound *);
/* Change how loud it is; false when it is over. */
bool y2_play_level(y2_sound *, int which, int left, int right);
void y2_play_stop(y2_sound *, int which);
/* Mix and hand over what the output needs now: how many sounds go on, or -1 as y2_sound_write(). */
int y2_play_on(y2_sound *);

/* Change the volume by `steps` (0: only ask); the volume from 0 to 100, or -1. */
int y2_volume(y2_program *, int steps);

/* ---- The web: permission "network" --------------------------------------------------------- */

/* GET an http or https address (at most 8 MB, 20 s without an answer): the status (200), or -1 without an answer. `body` is to free()
 * and has a 0 after it. Waits: show something first. */
int y2_fetch(y2_program *, const char *url, char **body, size_t *size);

/* The same with more to say. Unlike y2_fetch() it goes to this address alone: when the answer is another address, the
 * status is 301 to 308. */
typedef struct {
    const char *method;              /* "GET", "POST", "PUT", ...; NULL: POST with data, else GET */
    const char *const *headers;      /* "Name: value", the last one NULL; or NULL */
    const void *data;                /* what to send, or NULL; at most 8 MB */
    size_t size;
} y2_ask;
int y2_request(y2_program *, const char *url, const y2_ask *, char **body, size_t *size);
/* Text for a part of an address ("a b" becomes "a%20b"), to free(). */
char *y2_url_text(const char *text);

/* Ask the whole home network at once who is there, as some servers allow: send `question` to every device's UDP `port`, and
 * hand over each answer that comes within `ms`, with the sender's address ("192.168.1.20"). False ends it early. How many
 * answers came, or -1 with errno set. */
int y2_ask_nearby(y2_program *, int port, const char *question, int ms,
                  bool (*take)(void *with, const char *from, const char *answer), void *with);

/* ---- The motor: permission "vibration" ----------------------------------------------------- */

/* Vibrate for `ms`, at most 1000; -1 without a motor. */
int y2_vibrate(y2_program *, int ms);

#ifdef __cplusplus
}
#endif
#endif
