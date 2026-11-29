/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Table-driven I2S waveform generator for the GPIO-DMA output (24-bit stereo, 48 BCLK per frame).
 *
 * The DMA writes 16-bit words into GPIO_DOUT2; one BCLK cell is two words (BCLK low, BCLK high) with LRCK and DATA held, so a
 * cell is a fixed pair of words per (lrck, data bit). A byte of the 48-bit frame is therefore eight cells = 16 words = 32 bytes
 * taken from a 2 x 256 entry table (16 KB, built once from the pad bit pattern); a frame is six table copies (LRCK low for the
 * three bytes of the left word, high for the right) plus the "hold BCLK high" words that trim the frame rate.
 *
 * Output is bit-identical to the per-bit generator it replaces (the lab module; tests/test_hires_gen.py compares them).
 * Portable: no kernel includes beyond the integer types and memcpy, so the same file is built by the host test.
 *
 * The caller supplies next_frame(): it rotates the three-frame window with y2g_rotate(), sets g->extra (hold words after the
 * frame that follows) and g->phase (data delayed by that many BCLK cells against LRCK, -8..8).
 */
#ifndef Y2_HIRES_GEN_H
#define Y2_HIRES_GEN_H

#ifndef __KERNEL__
#include <stdint.h>
#include <string.h>
typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
#endif

#define Y2G_FRAME_WORDS 96		/* 48 cells x 2 words */
#define Y2G_MAX_EXTRA 202		/* hold words after a frame the generator can stage (lab limit 200, +1 fractional) */
#define Y2G_MASK48 0xffffffffffffULL

struct y2g;
typedef void (*y2g_next_fn)(struct y2g *g, void *ctx);

struct y2g_tables {
	u32 cell[2][256][8];		/* [lrck][byte][cell pair]: low word | high word << 16 (little endian words) */
	u16 hold[2];			/* the word that holds BCLK high with LRCK high, per data bit */
};

struct y2g {
	u64 prev, cur, next;		/* 48-bit frames, bit 47 = first bit sent (L MSB) */
	int phase;
	int extra;			/* hold words after the frame being sent (>= 0) */
	/* a frame that did not fit at the end of a buffer: the rest waits here */
	u32 stage[(Y2G_FRAME_WORDS + Y2G_MAX_EXTRA + 1) / 2];
	unsigned int stage_pos, stage_len;	/* in words */
	const struct y2g_tables *t;
};

/* lut[i]: pad word for i = sclk | lrck << 1 | data << 2 (the caller's base value with the three pad bits) */
static inline void y2g_tables_init(struct y2g_tables *t, const u16 lut[8])
{
	unsigned int l, b, k;

	for (l = 0; l < 2; l++)
		for (b = 0; b < 256; b++)
			for (k = 0; k < 8; k++) {
				unsigned int d = (b >> (7 - k)) & 1;
				u32 lo = lut[(l << 1) | (d << 2)], hi = lut[1 | (l << 1) | (d << 2)];

				t->cell[l][b][k] = lo | (hi << 16);
			}
	t->hold[0] = lut[1 | (1 << 1)];
	t->hold[1] = lut[1 | (1 << 1) | (1 << 2)];
}

static inline void y2g_rotate(struct y2g *g, u64 frame)
{
	g->prev = g->cur;
	g->cur = g->next;
	g->next = frame & Y2G_MASK48;
}

static inline u64 y2g_window(const struct y2g *g)
{
	int p = g->phase;

	if (p > 0)
		return ((g->prev & ((1ULL << p) - 1)) << (48 - p)) | (g->cur >> p);
	if (p < 0)
		return ((g->cur << -p) & Y2G_MASK48) | (g->next >> (48 + p));
	return g->cur;
}

/* one whole frame (96 + extra words) into out[], which must be 4-byte aligned; returns the word count */
static inline unsigned int y2g_frame(const struct y2g *g, u32 *out)
{
	u64 w = y2g_window(g);
	const struct y2g_tables *t = g->t;
	u32 *o = out;
	int i, n;
	u32 h;

	memcpy(o, t->cell[0][(w >> 40) & 255], 32);
	memcpy(o + 8, t->cell[0][(w >> 32) & 255], 32);
	memcpy(o + 16, t->cell[0][(w >> 24) & 255], 32);
	memcpy(o + 24, t->cell[1][(w >> 16) & 255], 32);
	memcpy(o + 32, t->cell[1][(w >> 8) & 255], 32);
	memcpy(o + 40, t->cell[1][w & 255], 32);
	o += 48;
	n = g->extra;
	h = t->hold[w & 1];
	h |= h << 16;
	for (i = 0; i + 1 < n; i += 2)
		*o++ = h;
	if (n & 1) {
		/* a half word: the frame is Y2G_FRAME_WORDS + n words, the last one stays in the low half */
		*o = h;
	}
	return Y2G_FRAME_WORDS + n;
}

/* fill dst[0..n) with the stream, continuing wherever the last call stopped */
static inline void y2g_fill(struct y2g *g, u16 *dst, unsigned int n, y2g_next_fn next, void *ctx)
{
	unsigned int i = 0;
	u32 frame[(Y2G_FRAME_WORDS + Y2G_MAX_EXTRA + 1) / 2];

	while (i < n) {
		unsigned int len, take;

		if (g->stage_pos < g->stage_len) {
			take = g->stage_len - g->stage_pos;
			if (take > n - i)
				take = n - i;
			memcpy(dst + i, (const u16 *)g->stage + g->stage_pos, take * sizeof(u16));
			g->stage_pos += take;
			i += take;
			if (g->stage_pos < g->stage_len)
				break;
			next(g, ctx);
			continue;
		}
		len = y2g_frame(g, frame);
		if (len <= n - i) {
			memcpy(dst + i, frame, len * sizeof(u16));
			i += len;
			next(g, ctx);
		} else {
			memcpy(g->stage, frame, len * sizeof(u16));
			g->stage_pos = 0;
			g->stage_len = len;
		}
	}
}

#endif
