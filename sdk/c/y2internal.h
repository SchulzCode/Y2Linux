/* What the library's parts share. Not for apps. SPDX-License-Identifier: MIT */
#ifndef Y2INTERNAL_H
#define Y2INTERNAL_H
#include "y2ui.h"

/* The front of each backend's own struct. */
struct y2_program {
    int width, height;
    uint32_t *picture;
    bool lit;
    bool awake_app, awake_sound;      /* who wants the player awake */
    bool keep_lit;                    /* the app is watched without a button */
};

/* Each backend (y2player.c, y2sim.c) has these. */
extern volatile int y2i_ended;                         /* the app has to end */
extern const char *const y2i_sound_device;
int y2i_storage(y2_program *, const char *name);       /* a descriptor of a file or folder */
int y2i_listening(y2_program *);                       /* a descriptor of the history's copy */
int y2i_volume(y2_program *, int steps);
int y2i_output(y2_program *);                          /* output on: 1 headphones, 2 speaker, or -1 */
void y2i_output_off(y2_program *);
bool y2i_online(y2_program *);                         /* may use the web at all */
void y2i_awake(y2_program *, bool on);
void y2i_lit(y2_program *, bool on);
int y2i_music_storages(y2_program *, y2_storage storages[2]);
/* `video`: in the folder for videos, not that for music. */
void *y2i_music_open(y2_program *, bool video, const char *path, int64_t size);
int y2i_music_piece(void *file, const void *data, size_t size);
int y2i_music_end(void *file, bool keep);              /* frees `file` */
int y2i_music_list(y2_program *, bool video, const char *storage); /* a descriptor with {"file":…,"size":…} lines, {"ok":true} last */
int y2i_music_remove(y2_program *, bool video, const char *path);
/* Whom y2_ask_nearby() asks: all, or in the simulator's tests one address. */
struct sockaddr_in;
void y2i_nearby(struct sockaddr_in *to);
void y2i_phone_address(const char *address);            /* the simulator tells it, for tests */
int y2i_music_errno(const char *reason);               /* the session's word for it */

/* An answer of the web, given on as it comes. */
typedef struct {
    bool (*take)(void *with, const char *data, size_t size);            /* false with errno set: stop */
    bool (*go_on)(void *with, int64_t have, int64_t all);               /* false: stop; or NULL */
    void *with;
    long patience;                   /* seconds without a byte before it is given up; 0: the usual */
    long status;                     /* these three are known when the first `take` comes */
    int64_t length;                  /* -1: not told */
    char type[64];
} y2i_answer;
/* The status, or -1 with errno set. */
int y2i_web(y2_program *, const char *url, const y2_ask *, y2i_answer *);

/* Reborn's look (y2reborn.c): y2_reborn() was called, and how the ready-made pages are drawn then. */
bool y2i_reborn(void);
y2_font *y2i_font_open(const void *data, size_t size, int em);         /* letters as wide as they are, not whole pixels */
int y2i_menu_rows(void);
void y2i_draw_menu(y2_program *, const char *title, const y2_item *items, int count, int first, int at);
int y2i_draw_message(y2_program *, const char *title, const char *text, int first, int *shown);      /* how many lines it has */
void y2i_draw_question(y2_program *, const char *title, const char *text, const char *const answers[2], int at);
void y2i_draw_keys(y2_program *, const char *title, const char *text, const char *keys, int count, int across, int at);
void y2i_draw_working(y2_program *, const char *text, int part);
int y2i_draw_phone(y2_program *, const char *title, const char *address);                           /* the x of the code's middle */
/* What an event does in a list (y2ui.c): a row, Y2_WENT_BACK, Y2_MUST_END, or Y2I_GO_ON with `at` and `draw` set. */
#define Y2I_GO_ON (-3)
int y2i_choose(y2_event, int *at, int count, int shown, bool *draw);
int y2i_scrolled(int first, int at, int shown);        /* the first row to show so that `at` is seen */

/* What y2draw.c and y2font.c share. */
unsigned y2i_next(const char **text);                  /* the next character of UTF-8 text */
/* How many bytes of `text` fit into `width`, when `wide` tells how wide a character is. */
size_t y2i_fit(const char *text, int width, int (*wide)(const void *with, unsigned code), const void *with);
/* `over` on `under`; `level` from 0 (nothing) to 255 (solid). */
static inline uint32_t y2i_mix(uint32_t under, uint32_t over, unsigned level) {
    uint32_t out = 0;
    for (int shift = 0; shift <= 16; shift += 8)
        out |= (((under >> shift & 255) * (255 - level) + (over >> shift & 255) * level) / 255) << shift;
    return out;
}
#endif
