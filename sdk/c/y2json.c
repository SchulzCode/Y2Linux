/* Reading JSON. SPDX-License-Identifier: MIT */
#include "y2json.h"
#include <stdlib.h>
#include <string.h>

#define DEEPEST 64
enum kind { NOTHING, PLAIN, TEXT, LIST, OBJECT };       /* PLAIN: a number, true, false */
struct y2_json {
    enum kind kind;
    const char *name, *text;
    y2_json *first, *next;
    char *held;                      /* the first one alone: all the text */
};
typedef struct { char *at; bool bad; } reader;

static void skip(reader *r) { r->at += strspn(r->at, " \t\r\n"); }
static bool is(reader *r, char c) {
    skip(r);
    if (*r->at != c) return false;
    r->at++;
    return true;
}
static int hex(const char *at) {
    int value = 0;
    for (int i = 0; i < 4; i++) {
        char c = at[i];
        int digit = c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : -1;
        if (digit < 0) return -1;
        value = value << 4 | digit;
    }
    return value;
}
static char *utf8(char *to, unsigned c) {
    if (c < 0x80) { *to++ = (char)c; return to; }
    int more = c < 0x800 ? 1 : c < 0x10000 ? 2 : 3;
    *to++ = (char)((0xFF00 >> (more + 1) & 0xFF) | c >> 6 * more);
    while (more--) *to++ = (char)(0x80 | (c >> 6 * more & 0x3F));
    return to;
}
/* A text after its first quote; it gets no longer when it is read, so it stays where it is. */
static char *text(reader *r) {
    char *start = r->at, *to = r->at;
    for (;;) {
        char c = *r->at++;
        if (c == '"') { *to = 0; return start; }
        if (!c) { r->at--; r->bad = true; return start; }
        if (c != '\\') { *to++ = c; continue; }
        c = *r->at ? *r->at++ : 0;
        const char *known = strchr("\"\\/bfnrt", c);
        if (c && known) { *to++ = "\"\\/\b\f\n\r\t"[known - "\"\\/bfnrt"]; continue; }
        int code = c == 'u' ? hex(r->at) : -1;
        if (code < 0) { r->bad = true; return start; }
        r->at += 4;
        if (code >= 0xD800 && code < 0xDC00 && r->at[0] == '\\' && r->at[1] == 'u') {
            int low = hex(r->at + 2);
            if (low >= 0xDC00 && low < 0xE000) { code = 0x10000 + ((code - 0xD800) << 10) + low - 0xDC00; r->at += 6; }
        }
        if ((code >= 0xD800 && code < 0xE000) || !code) code = 0xFFFD;
        to = utf8(to, (unsigned)code);
    }
}
static y2_json *value(reader *r, int depth);
static void children(reader *r, y2_json *in, char end, int depth) {
    y2_json **last = &in->first;
    if (is(r, end)) return;
    do {
        char *name = NULL;
        if (in->kind == OBJECT) {
            if (!is(r, '"')) { r->bad = true; return; }
            name = text(r);
            if (r->bad || !is(r, ':')) { r->bad = true; return; }
        }
        y2_json *one = *last = value(r, depth + 1);
        if (!one || r->bad) { r->bad = true; return; }
        one->name = name;
        last = &one->next;
    } while (is(r, ','));
    if (!is(r, end)) r->bad = true;
}
static y2_json *value(reader *r, int depth) {
    y2_json *j = depth > DEEPEST ? NULL : calloc(1, sizeof(*j));
    if (!j) { r->bad = true; return NULL; }
    if (is(r, '"')) { j->kind = TEXT; j->text = text(r); return j; }
    if (is(r, '{')) { j->kind = OBJECT; children(r, j, '}', depth); return j; }
    if (is(r, '[')) { j->kind = LIST; children(r, j, ']', depth); return j; }
    size_t length = strspn(r->at, "+-.0123456789abcdefghijklmnopqrstuvwxyzE");
    if (!length) { r->bad = true; return j; }
    /* Moved one to the left, over what stood before it, so that there is room for its end. */
    char *start = r->at - 1;
    memmove(start, r->at, length);
    start[length] = 0;
    r->at += length;
    j->text = start;
    j->kind = strcmp(start, "null") ? PLAIN : NOTHING;
    if (j->kind == PLAIN && strcmp(start, "true") && strcmp(start, "false") && !strchr("-0123456789", *start)) r->bad = true;
    return j;
}
static void let_go(y2_json *j) {
    while (j) {
        y2_json *next = j->next;
        let_go(j->first);
        free(j);
        j = next;
    }
}
void y2_json_free(y2_json *j) {
    if (!j) return;
    free(j->held);
    let_go(j);
}
y2_json *y2_json_read(const char *from) {
    size_t length = from ? strlen(from) : 0;
    char *held = malloc(length + 2);
    if (!held) return NULL;
    held[0] = ' ';                   /* a number may move one to the left */
    memcpy(held + 1, from ? from : "", length); held[length + 1] = 0;
    reader r = {.at = held + 1};
    if (length > 2 && !memcmp(r.at, "\xEF\xBB\xBF", 3)) r.at += 3;
    y2_json *j = value(&r, 0);
    skip(&r);
    if (!j || r.bad || *r.at) { let_go(j); free(held); return NULL; }
    j->held = held;
    return j;
}
const y2_json *y2_json_first(const y2_json *j) { return j ? j->first : NULL; }
const y2_json *y2_json_next(const y2_json *j) { return j ? j->next : NULL; }
const char *y2_json_name(const y2_json *j) { return j && j->name ? j->name : ""; }
const y2_json *y2_json_at(const y2_json *j, const char *path) {
    while (j && path && *path) {
        size_t length = strcspn(path, ".");
        const y2_json *one = j->kind == OBJECT ? j->first : NULL;
        while (one && (strncmp(one->name, path, length) || one->name[length])) one = one->next;
        j = one;
        path += length + (path[length] == '.');
    }
    return j;
}
const char *y2_json_text(const y2_json *j, const char *path) {
    j = y2_json_at(j, path);
    return j && (j->kind == TEXT || j->kind == PLAIN) ? j->text : "";
}
int64_t y2_json_number(const y2_json *j, const char *path) {
    const char *text = y2_json_text(j, path);
    return !strcmp(text, "true") ? 1 : strtoll(text, NULL, 10);
}
