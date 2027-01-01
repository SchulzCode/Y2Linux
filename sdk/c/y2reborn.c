/* Reborn's own look: text, shapes, icons and the parts of pages. SPDX-License-Identifier: MIT */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "y2internal.h"
#include "y2reborn.h"
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- Text ---- */

static const struct { bool semibold; int size; } sizes[Y2_FACES] = {{false, 11}, {false, 13}, {false, 15}, {true, 13}, {true, 15}, {true, 17}, {true, 20}, {true, 46}};
static y2_font *faces[Y2_FACES];
static bool on;

bool y2i_reborn(void) { return on; }
bool y2_reborn(y2_program *p) {
    (void)p;
    size_t size[2];
    char *data[2] = {y2_asset("OpenSans-Regular.ttf", &size[0]), y2_asset("OpenSans-SemiBold.ttf", &size[1])};
    bool good = data[0] && data[1];
    for (int i = 0; i < Y2_FACES && good; i++)
        good = (faces[i] = y2i_font_open(data[sizes[i].semibold], size[sizes[i].semibold], sizes[i].size));
    if (good) return on = true;          /* the fonts stay until the app ends */
    int error = errno;
    for (int i = 0; i < Y2_FACES; i++) { y2_font_close(faces[i]); faces[i] = NULL; }
    free(data[0]); free(data[1]);
    errno = error;
    return false;
}
int y2_face_width(y2_face face, const char *text) { return y2_font_width(faces[face], text); }
int y2_face_height(y2_face face) { return y2_font_height(faces[face]); }

static int start_of(int x, int w, int wide, y2_side side) { return side == Y2_LEFT ? x : side == Y2_RIGHT ? x + w - wide : x + (w - wide) / 2; }
void y2_write(y2_program *p, int x, int y, int w, const char *text, y2_face face, uint32_t colour, y2_side side) {
    char cut[256];
    int wide = y2_face_width(face, text);
    if (wide > w) {
        size_t length = strnlen(text, sizeof(cut) - 4);
        int dots = y2_face_width(face, "…");
        do {
            while (length && (text[--length] & 0xC0) == 0x80) {}
            memcpy(cut, text, length); cut[length] = 0;
            wide = y2_face_width(face, cut) + dots;
        } while (length && wide > w);
        while (length && cut[length - 1] == ' ') length--;
        memcpy(cut + length, "…", sizeof("…"));
        text = cut;
        wide = y2_face_width(face, text);
    }
    y2_font_text(p, faces[face], start_of(x, w, wide, side), y, text, colour);
}
/* The lines of a text; with `p` NULL only counted. */
static int lines(y2_program *p, int x, int y, int w, int from, int most, const char *text, y2_face face, uint32_t colour, y2_side side) {
    int count = 0, tall = y2_face_height(face) + 1;
    for (; *text; count++) {
        char part[512];
        size_t length = y2_font_fit(faces[face], text, w);
        if (p && count >= from && count < from + most) {
            snprintf(part, sizeof(part), "%.*s", (int)length, text);
            y2_write(p, x, y + (count - from) * tall, w, part, face, colour, side);
        }
        text += length;
        if (*text == ' ' || *text == '\n') text++;
    }
    return count;
}
int y2_write_lines(y2_program *p, int x, int y, int w, int most, const char *text, y2_face face, uint32_t colour, y2_side side) {
    int count = lines(p, x, y, w, 0, most, text, face, colour, side);
    return y + (count < most ? count : most) * (y2_face_height(face) + 1);
}

/* ---- Shapes ---- */

/* How much of a pixel is inside a box with round corners, 0 to 255. */
static unsigned inside(int col, int row, int w, int h, int radius) {
    float cx = col < radius ? (float)radius : (float)(w - radius), cy = row < radius ? (float)radius : (float)(h - radius);
    if ((col >= radius && col < w - radius) || (row >= radius && row < h - radius)) return 255;
    float dx = (float)col + 0.5f - cx, dy = (float)row + 0.5f - cy, in = (float)radius + 0.5f - sqrtf(dx * dx + dy * dy);
    return in >= 1 ? 255 : in <= 0 ? 0 : (unsigned)(in * 255);
}
static void rounded(y2_program *p, int x, int y, int w, int h, int radius, uint32_t colour, const uint32_t *pixels) {
    if (radius > w / 2) radius = w / 2;
    if (radius > h / 2) radius = h / 2;
    for (int row = y < 0 ? -y : 0; row < h && y + row < p->height; row++)
        for (int col = x < 0 ? -x : 0; col < w && x + col < p->width; col++) {
            uint32_t from = pixels ? pixels[(size_t)row * (size_t)w + (size_t)col] : colour, *to = &p->picture[(y + row) * p->width + x + col];
            unsigned level = (from >> 24) * inside(col, row, w, h, radius) / 255;
            if (level) *to = y2i_mix(*to, from, level);
        }
}
void y2_round(y2_program *p, int x, int y, int w, int h, int radius, uint32_t colour) { rounded(p, x, y, w, h, radius, colour, NULL); }
void y2_round_image(y2_program *p, int x, int y, int w, int h, const uint32_t *pixels, int radius) { rounded(p, x, y, w, h, radius, 0, pixels); }
#define SOLID 0xFF000000u

/* Icons on a field of 24 x 24. "L x y x y…": a line through these; "O x y r": a ring; "D x y r": a disc;
 * "A x y r from to": a part of a ring, in degrees, 0 at the right and on with the clock. */
static const char *const icons[Y2_ICONS] = {
    [Y2_ICON_BACK] = "L15 5 8 12 15 19", [Y2_ICON_OPENS] = "L9 6 15 12 9 18", [Y2_ICON_CHECK] = "L5 12.5 9.5 17 19 7.5",
    [Y2_ICON_SYNC] = "A12 12 8 180 325 L20 4 20 9 15 9 A12 12 8 0 145 L4 20 4 15 9 15",
    [Y2_ICON_SERVER] = "L5 4 19 4 20 5 20 10 19 11 5 11 4 10 4 5 5 4 L5 13 19 13 20 14 20 19 19 20 5 20 4 19 4 14 5 13 D8 7.5 1 D8 16.5 1",
    [Y2_ICON_PLUS] = "L12 5 12 19 L5 12 19 12", [Y2_ICON_SETTINGS] = "L4 7 20 7 L4 12 20 12 L4 17 20 17 D9 7 2.6 D15 12 2.6 D8 17 2.6",
    [Y2_ICON_SONG] = "L9 18 9 6 19 4 19 16 D6.5 18 2.8 D16.5 16 2.8", [Y2_ICON_PLAYLIST] = "L4 6 14 6 L4 11 14 11 L4 16 9 16 L18 17 18 8 21 9 D15.800 17.500 2.4",
    [Y2_ICON_PERSON] = "O12 8 4 A12 21 8 190 350", [Y2_ICON_ALBUM] = "O12 12 8 D12 12 2.400",
    [Y2_ICON_VIDEO] = "L4 6 15 6 16 7 16 17 15 18 4 18 3 17 3 7 4 6 L16 11 21 8 21 16 16 13", [Y2_ICON_CARD] = "L7 3 14 3 18 7 18 21 7 21 7 3 L10.500 7 10.500 9.500 L13.500 7 13.500 9.500",
    [Y2_ICON_REMOVE] = "L5 7 19 7 L9 7 9 4 15 4 15 7 L7 7 8 20 16 20 17 7", [Y2_ICON_SEARCH] = "O11 11 6 L15.500 15.500 20 20",
    [Y2_ICON_WARNING] = "L12 4 21 19 3 19 12 4 L12 10 12 13.500 D12 16.300 1.100", [Y2_ICON_MORE] = "L6 9.500 12 15.500 18 9.500",
    [Y2_ICON_HEART] = "A8 9 4 155 330 A16 9 4 210 385 L4.400 10.700 12 19 19.600 10.700"};

void y2_draw_icon(y2_program *p, y2_icon icon, int x, int y, int size, uint32_t colour) {
    const char *at = icon > Y2_NO_ICON && icon < Y2_ICONS ? icons[icon] : "";
    float scale = (float)size / 24, width = 2 * scale > 1.5f ? 2 * scale : 1.5f;
    while (*at) {
        char kind = *at++, *end;
        float v[24];
        int n = 0;
        for (; n < 24; n++, at = end) { v[n] = strtof(at, &end); if (end == at) break; }
        while (*at == ' ') at++;
        for (int i = 0; kind != 'L' && i < 2; i++) v[i] = v[i] * scale + (float)(i ? y : x);
        if (kind == 'O') y2_ring(p, v[0], v[1], v[2] * scale, width, colour);
        if (kind == 'D') y2_disc(p, v[0], v[1], v[2] * scale, colour);
        for (int i = 0; kind == 'L' && i + 3 < n; i += 2)
            y2_line(p, (float)x + v[i] * scale, (float)y + v[i + 1] * scale, (float)x + v[i + 2] * scale, (float)y + v[i + 3] * scale, width, colour);
        for (int i = 0; kind == 'A' && i < 16; i++) {
            float one = (v[3] + (v[4] - v[3]) * (float)i / 16) * 0.0174533f, two = (v[3] + (v[4] - v[3]) * (float)(i + 1) / 16) * 0.0174533f, r = v[2] * scale;
            y2_line(p, v[0] + r * cosf(one), v[1] + r * sinf(one), v[0] + r * cosf(two), v[1] + r * sinf(two), width, colour);
        }
    }
}
void y2_tile(y2_program *p, y2_icon icon, int x, int y, int size, int radius, uint32_t colour) {
    int in = size < 40 ? size * 18 / 28 : size / 2;
    y2_round(p, x, y, size, size, radius, SOLID | colour);
    y2_draw_icon(p, icon, x + (size - in) / 2, y + (size - in) / 2, in, 0xFFFFFF);
}

/* ---- Parts of a page ---- */

static void centred(y2_program *p, int x, int middle, int w, const char *text, y2_face face, uint32_t colour, y2_side side) {
    y2_write(p, x, middle - y2_face_height(face) / 2, w, text, face, colour, side);
}
void y2_page(y2_program *p, const char *title, bool back) {
    y2_fill(p, 0, 0, p->width, p->height, Y2_BACKGROUND);
    if (back) y2_draw_icon(p, Y2_ICON_BACK, 11, 7, 22, Y2_TEXT);
    centred(p, back ? 44 : 16, 18, p->width - (back ? 60 : 32), title, Y2_S15, Y2_TEXT, Y2_LEFT);
}
void y2_bar(y2_program *p, int x, int y, int w, int h, int part) {
    int wide = part < 0 ? 0 : part > 1000 ? w : w * part / 1000;
    y2_round(p, x, y, w, h, h / 2, Y2_GLASS_STRONG);
    if (wide) y2_round(p, x, y, wide < h ? h : wide, h, h / 2, SOLID | Y2_BLUE);
}
void y2_button(y2_program *p, int x, int y, int w, const char *label, bool focus) {
    y2_round(p, x, y, w, 34, 17, focus ? SOLID | Y2_TEXT : Y2_GLASS);
    centred(p, x + 8, y + 17, w - 16, label, Y2_S13, focus ? Y2_BACKGROUND : Y2_TEXT, Y2_MIDDLE);
}
void y2_mark(y2_program *p, int x, int y, bool chosen) {
    if (!chosen) { y2_ring(p, (float)x + 11, (float)y + 11, 10, 1.5f, Y2_DIM); return; }
    y2_disc(p, (float)x + 11, (float)y + 11, 11, Y2_BLUE);
    y2_draw_icon(p, Y2_ICON_CHECK, x + 3, y + 3, 16, 0xFFFFFF);
}
void y2_rail(y2_program *p, int x, int y, int h, int first, int shown, int count) {
    if (count <= shown) return;
    int size = h * shown / count < 24 ? 24 : h * shown / count;
    y2_round(p, x, y + (h - size) * first / (count - shown), 3, size, 1, 0x50FFFFFF);
}

/* ---- Two halves ---- */

enum { LIST_X = 10, LIST_Y = 42, LIST_END = 254, ROW = 45, ROWS = 7 };
static void draw_row(y2_program *p, const y2_row *r, int y, bool focus) {
    int x = r->icon ? 64 : 24, room = LIST_END - x - (r->opens ? 30 : 12);
    if (focus) y2_round(p, LIST_X, y + 1, LIST_END - LIST_X, ROW - 2, 12, Y2_GLASS);
    if (r->icon) y2_tile(p, r->icon, 22, y + 8, 28, 8, r->colour);
    centred(p, x, y + (r->note ? 15 : 22), room, r->label, focus ? Y2_S15 : Y2_R15, Y2_TEXT, Y2_LEFT);
    if (r->note) centred(p, x, y + 33, room, r->note, Y2_R11, Y2_MUTED, Y2_LEFT);
    if (r->opens) y2_draw_icon(p, Y2_ICON_OPENS, LIST_END - 26, y + 15, 15, Y2_DIM);
}
int y2_halves_menu(y2_program *p, const y2_halves *h, int start) {
    int at = start < 0 || start >= h->count ? 0 : start, first = 0;
    for (bool draw = true;;) {
        if (draw) {
            first = y2i_scrolled(first, at, ROWS);
            y2_page(p, h->title, !h->first_page);
            for (int i = first; i < h->count && i < first + ROWS; i++) draw_row(p, &h->rows[i], LIST_Y + (i - first) * ROW, i == at);
            y2_rail(p, LIST_END + 5, LIST_Y, ROWS * ROW - 7, first, ROWS, h->count);
            y2_round(p, 268, LIST_Y, 202, 308, 16, Y2_GLASS_FAINT);
            if (h->card) h->card(p, h->with, at);
            y2_present(p);
        }
        int said = y2i_choose(y2_wait(p, -1), &at, h->count, ROWS, &draw);
        if (said != Y2I_GO_ON) return said;
    }
}
int y2_fact(y2_program *p, int y, const char *label, const char *value) {
    int wide = y2_face_width(Y2_S13, value), room = Y2_CARD_W - y2_face_width(Y2_R13, label) - 8;
    if (wide > room) wide = room;
    y2_write(p, Y2_CARD_X, y, Y2_CARD_W - wide - 8, label, Y2_R13, Y2_MUTED, Y2_LEFT);
    y2_write(p, Y2_CARD_X + Y2_CARD_W - wide, y, wide, value, Y2_S13, Y2_TEXT, Y2_RIGHT);
    return y + 24;
}

/* ---- How the pages of y2ui.h and y2phone.h look ---- */

int y2i_menu_rows(void) { return ROWS; }
void y2i_draw_menu(y2_program *p, const char *title, const y2_item *items, int count, int first, int at) {
    y2_page(p, title, true);
    for (int i = first; i < count && i < first + ROWS; i++) {
        int y = LIST_Y + (i - first) * ROW, wide = items[i].note ? y2_face_width(Y2_R13, items[i].note) : 0;
        if (wide > 200) wide = 200;
        if (i == at) y2_round(p, LIST_X, y + 1, p->width - 2 * LIST_X, ROW - 2, 12, Y2_GLASS);
        centred(p, 24, y + 22, p->width - 60 - wide, items[i].label, i == at ? Y2_S15 : Y2_R15, Y2_TEXT, Y2_LEFT);
        if (wide) centred(p, p->width - 24 - wide, y + 22, wide, items[i].note, Y2_R13, Y2_MUTED, Y2_RIGHT);
    }
    y2_rail(p, p->width - 6, LIST_Y, ROWS * ROW - 7, first, ROWS, count);
}
/* A title, a few lines and a place for buttons, in the middle of the page. */
enum { FEW = 8, TEXT_X = 50 };
static void middle(y2_program *p, const char *title, const char *text) {
    int w = p->width - 2 * TEXT_X, count = lines(NULL, 0, 0, w, 0, 0, text, Y2_R13, 0, Y2_MIDDLE);
    int y = (p->height - 54 - (count < FEW ? count : FEW) * (y2_face_height(Y2_R13) + 1) - 36) / 2;
    y2_fill(p, 0, 0, p->width, p->height, Y2_BACKGROUND);
    y2_write(p, 24, y, p->width - 48, title, Y2_S20, Y2_TEXT, Y2_MIDDLE);
    y2_write_lines(p, TEXT_X, y + 36, w, FEW, text, Y2_R13, Y2_MUTED, Y2_MIDDLE);
}
int y2i_draw_message(y2_program *p, const char *title, const char *text, int first, int *shown) {
    int w = p->width - 48, count = lines(NULL, 0, 0, p->width - 2 * TEXT_X, 0, 0, text, Y2_R13, 0, Y2_LEFT);
    *shown = (p->height - LIST_Y - 12) / (y2_face_height(Y2_R13) + 1);
    if (count <= FEW) {
        middle(p, title, text);
        y2_button(p, (p->width - 130) / 2, p->height - 58, 130, "OK", true);
        return count;
    }
    y2_page(p, title, true);
    count = lines(p, 24, LIST_Y + 4, w, first, *shown, text, Y2_R13, Y2_MUTED, Y2_LEFT);
    y2_rail(p, p->width - 6, LIST_Y, p->height - LIST_Y - 12, first, *shown, count);
    return count;
}
void y2i_draw_question(y2_program *p, const char *title, const char *text, const char *const answers[2], int at) {
    int wide = y2_face_width(Y2_S13, answers[1]) + 40;
    if (wide < 130) wide = 130;
    int x = (p->width - 2 * wide - 14) / 2;
    middle(p, title, text);
    for (int i = 0; i < 2; i++) y2_button(p, x + i * (wide + 14), p->height - 58, wide, answers[i], i == at);
}
void y2i_draw_keys(y2_program *p, const char *title, const char *text, const char *keys, int count, int across, int at) {
    enum { X = 16, TOP = 92, TALL = 47 };
    int cell = (p->width - 2 * X) / across;
    const char *end = text;              /* its last part, where the writing goes on */
    y2_page(p, title, true);
    y2_round(p, X, LIST_Y, p->width - 2 * X, 40, 12, Y2_GLASS_FAINT);
    while (y2_face_width(Y2_R15, end) > p->width - 2 * X - 32) do end++; while ((*end & 0xC0) == 0x80);
    centred(p, X + 14, LIST_Y + 20, p->width - 2 * X - 28, end, Y2_R15, Y2_TEXT, Y2_LEFT);
    y2_fill(p, X + 15 + y2_face_width(Y2_R15, end), LIST_Y + 11, 2, 18, Y2_BLUE);
    for (int i = 0; i < count; i++) {
        char key[4] = {keys[i]};
        int x = X + i % across * cell, y = TOP + i / across * TALL;
        y2_round(p, x + 2, y + 2, cell - 4, TALL - 4, 10, i == at ? SOLID | Y2_TEXT : Y2_GLASS_FAINT);
        bool space = *key == ' ';
        centred(p, x, y + TALL / 2, cell, space ? "Space" : key, space ? Y2_R11 : i == at ? Y2_S17 : Y2_R15, i == at ? Y2_BACKGROUND : Y2_TEXT, Y2_MIDDLE);
    }
    /* These three do something else than anywhere else, so they are told. */
    centred(p, 0, p->height - 47, p->width, "Play: Done    Previous: Delete    Next: ABC !?", Y2_R11, Y2_DIM, Y2_MIDDLE);
}
void y2i_draw_working(y2_program *p, const char *text, int part) {
    y2_fill(p, 0, 0, p->width, p->height, Y2_BACKGROUND);
    centred(p, 24, p->height / 2 - (part < 0 ? 0 : 16), p->width - 48, text, Y2_S15, Y2_TEXT, Y2_MIDDLE);
    if (part >= 0) y2_bar(p, 90, p->height / 2 + 12, p->width - 180, 6, part * 10);
}
int y2i_draw_phone(y2_program *p, const char *title, const char *address) {
    y2_page(p, title, true);
    y2_round(p, 24, 56, 216, 216, 16, 0xFFFFFFFF);
    int y = y2_write_lines(p, 262, 62, 198, 2, "Scan with Your Phone", Y2_S17, Y2_TEXT, Y2_LEFT);
    y2_write_lines(p, 262, y + 6, 198, 5, "A form opens where you can type. The phone must be in the same Wi-Fi.", Y2_R13, Y2_MUTED, Y2_LEFT);
    y2_round(p, 252, 196, 216, 76, 12, Y2_GLASS_FAINT);
    y2_write(p, 264, 204, 194, "No camera? Open", Y2_R11, Y2_MUTED, Y2_LEFT);
    /* Without "http://", and broken before the path. */
    const char *host = strstr(address, "://") ? strstr(address, "://") + 3 : address, *path = strchrnul(host, '/');
    char first[80];
    snprintf(first, sizeof(first), "%.*s", (int)(path - host), host);
    y2_write(p, 264, 223, 194, first, Y2_S13, Y2_TEXT, Y2_LEFT);
    y2_write(p, 264, 242, 194, path, Y2_S13, Y2_TEXT, Y2_LEFT);
    y2_button(p, 24, 296, 216, "Use the Wheel Instead", true);
    y2_write_lines(p, 264, 296, 194, 2, "The form isn’t encrypted. Use it only in your own Wi-Fi.", Y2_R11, Y2_DIM, Y2_LEFT);
    return 24 + 108;                     /* the middle of the white field; it is as far from the top as 56 + 108 */
}
