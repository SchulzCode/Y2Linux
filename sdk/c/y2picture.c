/* PNG and JPEG pictures, read by stb_image.h (public domain). SPDX-License-Identifier: MIT */
#include "y2program.h"
#include <errno.h>
#include <limits.h>
#include <stdlib.h>

#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#define STBI_MAX_DIMENSIONS 8192
#ifdef __ARM_NEON
#define STBI_NEON
#endif
#pragma GCC diagnostic ignored "-Wunused-function"   /* to the end of the file: GCC tells it there */
#include "stb_image.h"

#define PIXELS_MAX (16 << 20)        /* 64 MB while it is read */

uint32_t *y2_picture(const void *data, size_t size, int *w, int *h) {
    int parts;
    if (size > INT_MAX || !stbi_info_from_memory(data, (int)size, w, h, &parts)) { errno = EINVAL; return NULL; }
    if (*w < 1 || *h < 1 || *w > PIXELS_MAX / *h) { errno = EFBIG; return NULL; }
    unsigned char *bytes = stbi_load_from_memory(data, (int)size, w, h, &parts, 4);
    if (!bytes) { errno = EINVAL; return NULL; }
    uint32_t *pixels = (uint32_t *)(void *)bytes;
    for (size_t i = 0, count = (size_t)*w * (size_t)*h; i < count; i++) {
        const unsigned char *b = bytes + 4 * i;
        pixels[i] = (uint32_t)b[3] << 24 | (uint32_t)b[0] << 16 | (uint32_t)b[1] << 8 | b[2];
    }
    return pixels;
}

/* The mean of a part of the picture; clear pixels don't count for the colour. */
static uint32_t mean(const uint32_t *pixels, int across, int left, int top, int right, int bottom) {
    uint64_t alpha = 0, sum[3] = {0};
    for (int y = top; y < bottom; y++) {
        for (int x = left; x < right; x++) {
            uint32_t c = pixels[(size_t)y * (size_t)across + (size_t)x], a = c >> 24;
            alpha += a;
            for (int i = 0; i < 3; i++) sum[i] += (uint64_t)(c >> (8 * i) & 255) * a;
        }
    }
    if (!alpha) return 0;
    uint64_t count = (uint64_t)(right - left) * (uint64_t)(bottom - top);
    uint32_t out = (uint32_t)((alpha + count / 2) / count) << 24;
    for (int i = 0; i < 3; i++) out |= (uint32_t)((sum[i] + alpha / 2) / alpha) << (8 * i);
    return out;
}
uint32_t *y2_resize(const uint32_t *pixels, int w, int h, int to_w, int to_h) {
    if (w < 1 || h < 1 || to_w < 1 || to_h < 1 || to_w > PIXELS_MAX / to_h) { errno = EINVAL; return NULL; }
    uint32_t *out = malloc((size_t)to_w * (size_t)to_h * sizeof(*out));
    if (!out) return NULL;
    for (int y = 0; y < to_h; y++) {
        int top = (int)((int64_t)y * h / to_h), bottom = (int)((int64_t)(y + 1) * h / to_h);
        for (int x = 0; x < to_w; x++) {
            int left = (int)((int64_t)x * w / to_w), right = (int)((int64_t)(x + 1) * w / to_w);
            out[(size_t)y * (size_t)to_w + (size_t)x] =
                mean(pixels, w, left, top, right > left ? right : left + 1, bottom > top ? bottom : top + 1);
        }
    }
    return out;
}
