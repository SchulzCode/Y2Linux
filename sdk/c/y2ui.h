/* Ready-made pages: lists, questions, messages, text entry. Each draws, waits and comes back with the answer.
 * SPDX-License-Identifier: MIT */
#ifndef Y2UI_H
#define Y2UI_H
#include "y2program.h"
#ifdef __cplusplus
extern "C" {
#endif

/* What a page answers when nothing was chosen. */
enum { Y2_WENT_BACK = -1,   /* Back was pressed */
       Y2_MUST_END = -2 };  /* the app has to end now: return from main */

/* The look of these pages; change it before the first one. */
typedef struct { uint32_t background, text, dim, accent, on_accent; } y2_look;
extern y2_look y2_style;

typedef struct { const char *label, *note; } y2_item;   /* `note` stands at the right, or NULL */

/* A list; `start` is the row to begin on. Previous and Next go a page at a time. The row chosen, Y2_WENT_BACK or Y2_MUST_END. */
int y2_menu(y2_program *, const char *title, const y2_item *items, int count, int start);
/* A text to read, scrolled by the wheel. 0 with Select, or as above. */
int y2_message(y2_program *, const char *title, const char *text);
/* 1 for `yes`, 0 for Cancel, or as above. */
int y2_confirm(y2_program *, const char *title, const char *text, const char *yes);
/* Let the owner write into `text` (it may hold something already). 0 when done, or as above. */
int y2_enter_text(y2_program *, const char *title, char *text, size_t size);
/* Where to save music (y2program.h: permission "music"), with the free space of each storage. `storage` holds the choice of
 * last time or "", and gets the new one: "internal" or "sd". Keep it with y2_save(). 0 when chosen, or as above. */
int y2_choose_storage(y2_program *, const char *title, char storage[12]);
/* "3.2 GB" for a number of bytes. */
void y2_size_text(int64_t bytes, char *text, size_t size);
/* Show that something takes a while; returns at once. `part` from 0 to 100, or -1 for none. */
void y2_working(y2_program *, const char *text, int part);

#ifdef __cplusplus
}
#endif
#endif
