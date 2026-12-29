/* Drawing into the picture. SPDX-License-Identifier: MIT */
#include "y2internal.h"
#include "font.h"
#include <math.h>
#include <string.h>

int y2_width(const y2_program *p) { return p->width; }
int y2_height(const y2_program *p) { return p->height; }
uint32_t *y2_pixels(y2_program *p) { return p->picture; }
bool y2_lit(const y2_program *p) { return p->lit; }

void y2_fill(y2_program *p, int x, int y, int w, int h, uint32_t colour) {
    int right = x + w < p->width ? x + w : p->width, bottom = y + h < p->height ? y + h : p->height;
    for (int row = y < 0 ? 0 : y; row < bottom; row++)
        for (int col = x < 0 ? 0 : x; col < right; col++) p->picture[row * p->width + col] = colour;
}

static void put(uint32_t *to, uint32_t from) {
    unsigned level = from >> 24;
    if (level == 255) *to = from & 0xFFFFFF;
    else if (level) *to = y2i_mix(*to, from, level);
}
void y2_shade(y2_program *p, int x, int y, int w, int h, uint32_t colour) {
    int right = x + w < p->width ? x + w : p->width, bottom = y + h < p->height ? y + h : p->height;
    for (int row = y < 0 ? 0 : y; row < bottom; row++)
        for (int col = x < 0 ? 0 : x; col < right; col++) put(&p->picture[row * p->width + col], colour);
}
void y2_image_part(y2_program *p, int x, int y, const uint32_t *pixels, int across, int px, int py, int w, int h) {
    int first = x < 0 ? -x : 0, last = x + w > p->width ? p->width - x : w;
    int top = y < 0 ? -y : 0, bottom = y + h > p->height ? p->height - y : h;
    for (int row = top; row < bottom; row++) {
        const uint32_t *from = pixels + (size_t)(py + row) * (size_t)across + px;
        uint32_t *to = p->picture + (y + row) * p->width + x;
        for (int col = first; col < last; col++) put(&to[col], from[col]);
    }
}
void y2_image(y2_program *p, int x, int y, int w, int h, const uint32_t *pixels) {
    y2_image_part(p, x, y, pixels, w, 0, 0, w, h);
}

/* ---- Shapes with smooth edges ---- */

/* How far a pixel is inside, in pixels, as a level; its edge is one pixel wide. */
static void edge(y2_program *p, int x, int y, float inside, uint32_t colour) {
    uint32_t *to = &p->picture[y * p->width + x];
    if (inside >= 1) *to = colour & 0xFFFFFF;
    else if (inside > 0) *to = y2i_mix(*to, colour, (unsigned)(inside * 255));
}
typedef struct { int left, top, right, bottom; } box;
/* The pixels a shape can touch; numbers far outside or not numbers end up in the picture too. */
static int within(float at, int most) { return at > 0 ? at < (float)most ? (int)at : most : 0; }
static box around(const y2_program *p, float left, float top, float right, float bottom) {
    return (box){within(left - 1, p->width), within(top - 1, p->height),
                 within(right + 2, p->width), within(bottom + 2, p->height)};
}
void y2_line(y2_program *p, float x0, float y0, float x1, float y1, float width, uint32_t colour) {
    float dx = x1 - x0, dy = y1 - y0, length = dx * dx + dy * dy, half = width / 2;
    box b = around(p, fminf(x0, x1) - half, fminf(y0, y1) - half, fmaxf(x0, x1) + half, fmaxf(y0, y1) + half);
    for (int y = b.top; y < b.bottom; y++) {
        for (int x = b.left; x < b.right; x++) {
            float ax = (float)x + 0.5f - x0, ay = (float)y + 0.5f - y0;
            float along = length > 0 ? fminf(fmaxf((ax * dx + ay * dy) / length, 0), 1) : 0;
            float ox = ax - along * dx, oy = ay - along * dy;
            edge(p, x, y, half + 0.5f - sqrtf(ox * ox + oy * oy), colour);
        }
    }
}
/* All that is between `inner` and `outer` pixels away from the middle. */
static void circle(y2_program *p, float cx, float cy, float inner, float outer, uint32_t colour) {
    box b = around(p, cx - outer, cy - outer, cx + outer, cy + outer);
    for (int y = b.top; y < b.bottom; y++) {
        for (int x = b.left; x < b.right; x++) {
            float ox = (float)x + 0.5f - cx, oy = (float)y + 0.5f - cy;
            float away = sqrtf(ox * ox + oy * oy);
            edge(p, x, y, fminf(outer - away, inner > 0 ? away - inner : 1) + 0.5f, colour);
        }
    }
}
void y2_ring(y2_program *p, float cx, float cy, float radius, float width, uint32_t colour) {
    circle(p, cx, cy, radius - width / 2, radius + width / 2, colour);
}
void y2_disc(y2_program *p, float cx, float cy, float radius, uint32_t colour) {
    circle(p, cx, cy, 0, radius, colour);
}

/* ---- Text ---- */

/* The next character of UTF-8 text; what is no UTF-8 is U+FFFD, one byte at a time. */
unsigned y2i_next(const char **text) {
    const unsigned char *s = (const unsigned char *)*text;
    unsigned code = *s, more = code < 0x80 ? 0 : code >> 5 == 6 ? 1 : code >> 4 == 14 ? 2 : code >> 3 == 30 ? 3 : 9;
    if (more == 9) { *text += 1; return 0xFFFD; }
    if (more) code &= 0x3Fu >> more;
    for (unsigned i = 1; i <= more; i++) {
        if ((s[i] & 0xC0) != 0x80) { *text += 1; return 0xFFFD; }
        code = code << 6 | (s[i] & 0x3F);
    }
    *text += more + 1;
    return code;
}

static int glyph(unsigned code) {
    int low = 0, high = Y2_GLYPHS - 1;
    while (low <= high) {
        int middle = (low + high) / 2;
        if (y2_glyph_codes[middle] == code) return middle;
        if (y2_glyph_codes[middle] < code) low = middle + 1; else high = middle - 1;
    }
    return code == 0xFFFD ? 0 : glyph(0xFFFD);
}

int y2_line_height(y2_size size) { return y2_fonts[size].height; }
int y2_text_height(void) { return y2_line_height(Y2_NORMAL); }

int y2_text_width(const char *text, y2_size size) {
    int width = 0;
    while (*text) width += y2_fonts[size].widths[glyph(y2i_next(&text))];
    return width;
}

size_t y2i_fit(const char *text, int width, int (*wide)(const void *with, unsigned code), const void *with) {
    const char *at = text, *space = NULL;
    int used = 0;
    while (*at && *at != '\n') {
        const char *before = at;
        unsigned code = y2i_next(&at);
        used += wide(with, code);
        if (code == ' ') space = before;
        if (used > width) {
            if (space && space > text) return (size_t)(space - text);
            return (size_t)((before > text ? before : at) - text);
        }
    }
    return (size_t)(at - text);
}
static int glyph_width(const void *size, unsigned code) { return y2_fonts[*(const y2_size *)size].widths[glyph(code)]; }
size_t y2_text_fit(const char *text, int width, y2_size size) { return y2i_fit(text, width, glyph_width, &size); }

int y2_text_sized(y2_program *p, int x, int y, const char *text, uint32_t colour, y2_size size) {
    int height = y2_fonts[size].height;
    while (*text) {
        int which = glyph(y2i_next(&text)), width = y2_fonts[size].widths[which];
        const unsigned char *bits = y2_fonts[size].bits + y2_fonts[size].at[which];
        for (int i = 0; i < width * height; i++) {
            unsigned level = bits[i / 4] >> (i % 4 * 2) & 3;
            int px = x + i % width, py = y + i / width;
            if (!level || px < 0 || py < 0 || px >= p->width || py >= p->height) continue;
            uint32_t *pixel = &p->picture[py * p->width + px];
            *pixel = y2i_mix(*pixel, colour, level * 85);
        }
        x += width;
    }
    return x;
}
int y2_text(y2_program *p, int x, int y, const char *text, uint32_t colour) {
    return y2_text_sized(p, x, y, text, colour, Y2_NORMAL);
}
