/* Reborn's own look for an app: its text, colours, icons, rows and pages. SPDX-License-Identifier: MIT
 *
 * Copy the two fonts of sdk/fonts into the app's folder `assets`, and call y2_reborn() once after y2_open(). From then on
 * the pages of y2ui.h and y2phone.h look like Reborn too. Reborn's rules are short: one blue, for what is on, playing or
 * moving; the row in focus is grey, never blue; one line under a title at most; no lines that explain the buttons. */
#ifndef Y2REBORN_H
#define Y2REBORN_H
#include "y2ui.h"
#ifdef __cplusplus
extern "C" {
#endif

/* False with errno set when the fonts are not there; nothing below may be used then. */
bool y2_reborn(y2_program *);

/* 0xRRGGBB, but the GLASS ones are 0xAARRGGBB for y2_round(). */
enum { Y2_BACKGROUND = 0x06070A, Y2_TEXT = 0xF6F6F8, Y2_MUTED = 0xB4B8C2, Y2_DIM = 0x989CA8, Y2_BLUE = 0x6EA0FF, Y2_RED = 0xFF7864,
       Y2_GREEN = 0x3CC878, Y2_YELLOW = 0xFFBE3C };
#define Y2_GLASS_FAINT 0x10FFFFFFu   /* a card */
#define Y2_GLASS 0x24FFFFFFu         /* the row in focus */
#define Y2_GLASS_STRONG 0x32FFFFFFu  /* the empty part of a bar */
/* For tiles. */
enum { Y2_TILE_BLUE = 0x3E7BFF, Y2_TILE_PURPLE = 0x8A63E0, Y2_TILE_TEAL = 0x1E9AA8, Y2_TILE_GREEN = 0x2FA866, Y2_TILE_ORANGE = 0xF2663F,
       Y2_TILE_GREY = 0x4A4D55 };

/* ---- Text ---- */

/* R: regular, S: semibold; the number is the size. A row's name is R15, and S15 in focus; what stands under it is R11. */
typedef enum { Y2_R11, Y2_R13, Y2_R15, Y2_S13, Y2_S15, Y2_S17, Y2_S20, Y2_S46, Y2_FACES } y2_face;
typedef enum { Y2_LEFT, Y2_MIDDLE, Y2_RIGHT } y2_side;
int y2_face_width(y2_face, const char *text);
int y2_face_height(y2_face);
/* One line inside x to x + w, cut with "…" when it is longer. */
void y2_write(y2_program *, int x, int y, int w, const char *text, y2_face, uint32_t colour, y2_side);
/* Several lines, at most `most`; the y after them. */
int y2_write_lines(y2_program *, int x, int y, int w, int most, const char *text, y2_face, uint32_t colour, y2_side);

/* ---- Shapes ---- */

/* A box with round corners, 0xAARRGGBB. */
void y2_round(y2_program *, int x, int y, int w, int h, int radius, uint32_t colour);
/* A picture with round corners, such as a cover. */
void y2_round_image(y2_program *, int x, int y, int w, int h, const uint32_t *pixels, int radius);

typedef enum { Y2_NO_ICON, Y2_ICON_BACK, Y2_ICON_OPENS, Y2_ICON_CHECK, Y2_ICON_SYNC, Y2_ICON_SERVER, Y2_ICON_PLUS, Y2_ICON_SETTINGS,
               Y2_ICON_SONG, Y2_ICON_PLAYLIST, Y2_ICON_PERSON, Y2_ICON_ALBUM, Y2_ICON_VIDEO, Y2_ICON_CARD, Y2_ICON_REMOVE, Y2_ICON_SEARCH,
               Y2_ICON_WARNING, Y2_ICON_MORE, Y2_ICON_HEART, Y2_ICONS } y2_icon;
void y2_draw_icon(y2_program *, y2_icon, int x, int y, int size, uint32_t colour);
/* A white icon on a colour: 28 pixels beside a row, larger in place of a cover that isn't there. */
void y2_tile(y2_program *, y2_icon, int x, int y, int size, int radius, uint32_t colour);

/* ---- Parts of a page ---- */

/* An empty page with its title; `back`: with the arrow, on every page but the app's first. */
void y2_page(y2_program *, const char *title, bool back);
/* How far something is, `part` of 1000. */
void y2_bar(y2_program *, int x, int y, int w, int h, int part);
/* 34 high; white when it is in focus. */
void y2_button(y2_program *, int x, int y, int w, const char *label, bool focus);
/* The round mark of something that can be chosen, 22 wide. */
void y2_mark(y2_program *, int x, int y, bool on);
/* Where a long list is: `shown` of `count` rows from `first`, along `h` pixels. Nothing when all are shown. */
void y2_rail(y2_program *, int x, int y, int h, int first, int shown, int count);

/* ---- A page in two halves, as in Reborn's settings: rows at the left, and a card about the row in focus ---- */

typedef struct {
    const char *label, *note;        /* `note` stands under it, or NULL */
    y2_icon icon;
    uint32_t colour;                 /* the tile's */
    bool opens;                      /* another page: an arrow at the right */
} y2_row;
typedef struct {
    const char *title;
    bool first_page;                 /* without the arrow back */
    const y2_row *rows;
    int count;
    /* Draws into the card: Y2_CARD_W wide from Y2_CARD_X, and from Y2_CARD_Y down to Y2_CARD_END. */
    void (*card)(y2_program *, void *with, int row);
    void *with;
} y2_halves;
enum { Y2_CARD_X = 282, Y2_CARD_W = 174, Y2_CARD_Y = 54, Y2_CARD_END = 338 };
/* The row chosen, or as y2_menu(). */
int y2_halves_menu(y2_program *, const y2_halves *, int start);
/* "Songs      412" in the card; the y of the next one. */
int y2_fact(y2_program *, int y, const char *label, const char *value);

/* A question with two answers: 0 for `no`, in focus first, 1 for `yes`, or as y2_menu(). */
int y2_question(y2_program *, const char *title, const char *text, const char *no, const char *yes);

#ifdef __cplusplus
}
#endif
#endif
