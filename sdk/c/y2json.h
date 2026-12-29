/* Reading JSON, the answers of most servers. SPDX-License-Identifier: MIT
 *
 *   y2_json *all = y2_json_read(body);
 *   for (const y2_json *song = y2_json_first(y2_json_at(all, "album.song")); song; song = y2_json_next(song))
 *       add(y2_json_text(song, "title"), y2_json_number(song, "size"));
 *   y2_json_free(all);
 *
 * Every function takes NULL and then finds nothing, so an answer that looks different than expected is no crash. */
#ifndef Y2JSON_H
#define Y2JSON_H
#include <stdbool.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

typedef struct y2_json y2_json;
/* The whole of `text`; NULL when it is damaged. What the others return is part of it, until it is freed. */
y2_json *y2_json_read(const char *text);
void y2_json_free(y2_json *);
/* A value by its names ("a.b.c"; NULL or "" for this one itself), or NULL. */
const y2_json *y2_json_at(const y2_json *, const char *path);
/* A value as text, "" when there is none; a number as it was written. */
const char *y2_json_text(const y2_json *, const char *path);
int64_t y2_json_number(const y2_json *, const char *path);      /* 0 when there is none; true is 1 */
/* What a list or an object holds, one after the other. */
const y2_json *y2_json_first(const y2_json *);
const y2_json *y2_json_next(const y2_json *);
/* The name of a value in an object, or "". */
const char *y2_json_name(const y2_json *);

#ifdef __cplusplus
}
#endif
#endif
