/* What the library's parts share. Not for apps. SPDX-License-Identifier: MIT */
#ifndef Y2INTERNAL_H
#define Y2INTERNAL_H
#include "y2program.h"

/* The front of each backend's own struct. */
struct y2_program {
    int width, height;
    uint32_t *picture;
    bool lit;
    bool awake_app, awake_sound;      /* who wants the player awake */
};

/* Each backend (y2player.c, y2sim.c) has these. */
extern volatile int y2i_ended;                         /* the app has to end */
extern const char *const y2i_sound_device;
int y2i_storage(y2_program *, const char *name);       /* a descriptor of a file or folder */
int y2i_volume(y2_program *, int steps);
int y2i_output(y2_program *);                          /* output on: 1 headphones, 2 speaker, or -1 */
void y2i_output_off(y2_program *);
bool y2i_online(y2_program *);                         /* may use the web at all */
void y2i_awake(y2_program *, bool on);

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
