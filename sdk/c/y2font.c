/* Text in a font of the app's own and in any size, drawn by stb_truetype.h (public domain).
 * SPDX-License-Identifier: MIT */
#include "y2internal.h"
#include <errno.h>
#include <math.h>
#include <stdlib.h>

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "stb_truetype.h"
#pragma GCC diagnostic pop

#define KEPT 512                     /* letters kept as pictures */
typedef struct { unsigned code; int w, h, x, y; unsigned char *level; } letter;
struct y2_font {
    stbtt_fontinfo info;
    float scale;
    int height, base;
    bool whole;                      /* each letter a whole number of pixels wide */
    letter kept[KEPT];               /* code 0: empty */
};

static y2_font *font(const void *data, size_t size, int height, int em) {
    const unsigned char *bytes = data;
    int up, down, gap, start = size < 64 ? -1 : stbtt_GetFontOffsetForIndex(bytes, 0);
    if (start < 0 || (size_t)start > size - 64 || height < 4 || height > 400) { errno = EINVAL; return NULL; }
    y2_font *f = calloc(1, sizeof(*f));
    if (!f) return NULL;
    if (!stbtt_InitFont(&f->info, bytes, start)) { free(f); errno = EINVAL; return NULL; }
    f->scale = em ? stbtt_ScaleForMappingEmToPixels(&f->info, (float)em) : stbtt_ScaleForPixelHeight(&f->info, (float)height);
    f->whole = !em;
    stbtt_GetFontVMetrics(&f->info, &up, &down, &gap);
    f->base = (int)lroundf((float)up * f->scale);
    f->height = em ? (int)lroundf((float)(up - down) * f->scale) : height;
    return f;
}
y2_font *y2_font_open(const void *data, size_t size, int height) { return font(data, size, height, 0); }
y2_font *y2i_font_open(const void *data, size_t size, int em) { return font(data, size, em, em); }
void y2_font_close(y2_font *f) {
    if (!f) return;
    for (int i = 0; i < KEPT; i++) stbtt_FreeBitmap(f->kept[i].level, NULL);
    free(f);
}
int y2_font_height(const y2_font *f) { return f->height; }

/* In 1/64 pixels. */
static int advance(const void *font, unsigned code) {
    const y2_font *f = font;
    int wide, left;
    stbtt_GetCodepointHMetrics(&f->info, (int)code, &wide, &left);
    return f->whole ? 64 * (int)lroundf((float)wide * f->scale) : (int)lroundf((float)wide * f->scale * 64);
}
int y2_font_width(const y2_font *f, const char *text) {
    int width = 0;
    while (*text) width += advance(f, y2i_next(&text));
    return (width + 63) / 64;
}
size_t y2_font_fit(const y2_font *f, const char *text, int width) { return y2i_fit(text, width * 64, advance, f); }

static const letter *find(y2_font *f, unsigned code) {
    letter *l = &f->kept[code % KEPT];
    if (l->code != code) {
        stbtt_FreeBitmap(l->level, NULL);
        *l = (letter){.code = code};
        l->level = stbtt_GetCodepointBitmap(&f->info, f->scale, f->scale, (int)code, &l->w, &l->h, &l->x, &l->y);
    }
    return l;
}
int y2_font_text(y2_program *p, y2_font *f, int x, int y, const char *text, uint32_t colour) {
    for (int pen = x * 64 + 32; *text; x = pen >> 6) {
        unsigned code = y2i_next(&text);
        const letter *l = find(f, code);
        for (int row = 0; l->level && row < l->h; row++) {
            int py = y + f->base + l->y + row;
            if (py < 0 || py >= p->height) continue;
            for (int col = 0; col < l->w; col++) {
                int px = x + l->x + col;
                if (px < 0 || px >= p->width) continue;
                uint32_t *to = &p->picture[py * p->width + px];
                *to = y2i_mix(*to, colour, l->level[row * l->w + col]);
            }
        }
        pen += advance(f, code);
    }
    return x;
}
