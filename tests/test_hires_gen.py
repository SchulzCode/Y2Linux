"""y2-hires-gen.h: the table-driven I2S waveform generator must emit exactly the words of the per-bit generator."""
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]

# The per-bit reference is the generator the lab module (scripts/gpio-dma/y2_gstream.c) started with: one word at a time,
# data_bit() picking the bit for the cell, the hold words after the last cell. The policy (hold words per frame) is shared.
C_TEST = r'''
#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include "y2-hires-gen.h"

typedef int32_t s32;
enum { FR = 5000 };
static s32 pcm[2 * FR];
static u16 lut[8];
static struct y2g_tables tables;

struct pol { int rmode; unsigned int xtra, xq; int phase; };
struct ref { u64 prev, cur, next; int cell, sub, extra, phase; u32 acc, k, xacc; };
struct tctx { const struct pol *p; u32 k, acc, xacc; };

static u64 frame_at(u32 k)
{
	u32 i = k % FR;
	u64 l = ((u32)pcm[2 * i] >> 8) & 0xffffff, r = ((u32)pcm[2 * i + 1] >> 8) & 0xffffff;
	return (l << 24) | r;
}

static int policy_extra(const struct pol *p, u32 *acc, u32 *xacc)
{
	int e;
	if (p->rmode == 0) {
		*acc += 130000;
		e = (int)(*acc / 1323) - 96;
		*acc %= 1323;
	} else {
		e = (int)p->xtra;
		*xacc += p->xq;
		if (*xacc >= 16) {
			*xacc -= 16;
			e++;
		}
	}
	return e;
}

static unsigned int ref_bit(const struct ref *g, int c)
{
	int s = c - g->phase;
	if (s < 0)
		return (g->prev >> (47 - (48 + s))) & 1;
	if (s >= 48)
		return (g->next >> (47 - (s - 48))) & 1;
	return (g->cur >> (47 - s)) & 1;
}

static void ref_fill(struct ref *g, const struct pol *p, u16 *dst, unsigned int n)
{
	unsigned int i = 0;
	while (i < n) {
		if (g->cell < 48) {
			unsigned int idx = (unsigned)g->sub | ((g->cell >= 24) << 1) | (ref_bit(g, g->cell) << 2);
			dst[i++] = lut[idx];
			if (g->sub) { g->sub = 0; g->cell++; } else { g->sub = 1; }
			continue;
		}
		if (g->extra > 0) {
			dst[i++] = lut[1 | (1 << 1) | (ref_bit(g, 47) << 2)];
			g->extra--;
			continue;
		}
		g->prev = g->cur; g->cur = g->next; g->next = frame_at(g->k++);
		g->phase = p->phase; g->cell = 0; g->sub = 0;
		g->extra = policy_extra(p, &g->acc, &g->xacc);
	}
}

static void t_next(struct y2g *g, void *c)
{
	struct tctx *t = c;
	y2g_rotate(g, frame_at(t->k++));
	g->phase = t->p->phase;
	g->extra = policy_extra(t->p, &t->acc, &t->xacc);
}

static void one(int rmode, unsigned int xtra, unsigned int xq, int phase, unsigned int bufw, u32 seed)
{
	struct pol p = { rmode, xtra, xq, phase };
	struct ref r = { 0 };
	static struct y2g g;
	struct tctx t = { &p, 2, 0, 0 };
	u16 *a = malloc(bufw * 2), *b = malloc(bufw * 2);
	u32 s = seed;
	unsigned int i, n;

	for (i = 0; i < 2 * FR; i++) { s = s * 1664525 + 1013904223; pcm[i] = (s32)(s & 0xffffff00); }
	r.phase = phase; r.cur = frame_at(0); r.next = frame_at(1); r.k = 2; r.extra = rmode ? (int)xtra : 2;
	memset(&g, 0, sizeof(g));
	g.t = &tables; g.phase = phase; g.cur = r.cur; g.next = r.next; g.extra = r.extra;
	for (i = 0; i < 6; i++) {
		n = bufw - (i % 3) * (i & 1);	/* uneven lengths: frames split across buffers */
		ref_fill(&r, &p, a, n);
		y2g_fill(&g, b, n, t_next, &t);
		assert(!memcmp(a, b, n * 2));
	}
	free(a); free(b);
}

int main(void)
{
	static const unsigned int sizes[] = { 131072, 131040, 4096, 1000, 97, 31 };
	int i, ph;
	unsigned int k;

	for (i = 0; i < 8; i++)
		lut[i] = (u16)((0x0a35 & ~(1 << 11 | 1 << 12 | 1 << 14)) | ((i & 1) ? 1 << 11 : 0) | ((i & 2) ? 1 << 12 : 0) |
			       ((i & 4) ? 1 << 14 : 0));
	y2g_tables_init(&tables, lut);
	for (ph = -8; ph <= 8; ph++) {
		for (k = 0; k < sizeof(sizes) / sizeof(sizes[0]); k++) {
			one(1, 12, 0, ph, sizes[k], 7 + (u32)ph);
			one(1, 12, 5, ph, sizes[k], 9 + (u32)ph);
			one(1, 11, 15, ph, sizes[k], 11);
			one(1, 0, 0, ph, sizes[k], 13);
			one(0, 0, 0, ph, sizes[k], 17);
		}
		one(1, 200, 15, ph, 4096, 19);	/* the longest hold the lab allows (200) plus the fractional word */
	}
	return 0;
}
'''


class HiresGen(unittest.TestCase):
    def test_table_generator_is_bit_identical_to_the_per_bit_generator(self):
        with tempfile.TemporaryDirectory() as directory:
            p = Path(directory)
            (p / 'test.c').write_text(C_TEST)
            cmd = ['clang', '-O2', '-Wall', '-Wextra', '-Werror', '-I' + str(ROOT / 'kernel/audio'), str(p / 'test.c'),
                   '-o', str(p / 'test')]
            # the sanitizers catch an out-of-bounds frame buffer; some toolchains (the container's clang) lack their runtime
            if subprocess.run(cmd + ['-fsanitize=address,undefined'], capture_output=True).returncode:
                subprocess.run(cmd, check=True)
            subprocess.run([str(p / 'test')], check=True)


if __name__ == '__main__':
    unittest.main()
