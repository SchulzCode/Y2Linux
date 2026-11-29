// Host test and benchmark for y2_gen.h: the table-driven generator must emit exactly the words of the per-bit generator it
// replaces (copied here from y2_gstream.c). Build and run: cc -O2 -o test_gen test_gen.c && ./test_gen
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "y2_gen.h"

typedef int32_t s32;

/* ---- the per-bit reference (y2_gstream.c fill/next_frame/data_bit, rmode and xtra/xq policy) ---- */
struct ref {
	u64 prev, cur, next;
	int cell, sub, extra, phase;
	u32 acc, k, xacc;
};
struct pol {
	int rmode;
	unsigned int xtra, xq;
	int phase;
	const s32 *pcm;
	u32 frames;
};
static u16 lut[8];

static u64 frame_at(const struct pol *p, u32 k)
{
	u32 i = k % p->frames;
	u64 l = ((u32)p->pcm[2 * i] >> 8) & 0xffffff, r = ((u32)p->pcm[2 * i + 1] >> 8) & 0xffffff;

	return (l << 24) | r;
}

static int policy_extra(const struct pol *p, u32 *acc, u32 *xacc)
{
	int e;

	if (p->rmode == 0) {
		*acc += 130000;
		e = *acc / 1323 - 96;
		*acc %= 1323;
	} else {
		e = p->xtra;
		*xacc += p->xq;
		if (*xacc >= 16) {
			*xacc -= 16;
			e++;
		}
	}
	return e;
}

static void ref_next(struct ref *g, const struct pol *p)
{
	g->prev = g->cur;
	g->cur = g->next;
	g->next = frame_at(p, g->k++);
	g->phase = p->phase;
	g->cell = 0;
	g->sub = 0;
	g->extra = policy_extra(p, &g->acc, &g->xacc);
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
			unsigned int idx = g->sub | ((g->cell >= 24) << 1) | (ref_bit(g, g->cell) << 2);

			dst[i++] = lut[idx];
			if (g->sub) {
				g->sub = 0;
				g->cell++;
			} else {
				g->sub = 1;
			}
			continue;
		}
		if (g->extra > 0) {
			dst[i++] = lut[1 | (1 << 1) | (ref_bit(g, 47) << 2)];
			g->extra--;
			continue;
		}
		ref_next(g, p);
	}
}

/* ---- the table-driven generator with the same policy ---- */
struct tctx {
	const struct pol *p;
	u32 k, acc, xacc;
};

static void t_next(struct y2g *g, void *c)
{
	struct tctx *t = c;

	y2g_rotate(g, frame_at(t->p, t->k++));
	g->phase = t->p->phase;
	g->extra = policy_extra(t->p, &t->acc, &t->xacc);
}

static struct y2g_tables tables;

static int one(int rmode, unsigned int xtra, unsigned int xq, int phase, unsigned int bufw, int nbuf, u32 seed)
{
	enum { FR = 5000 };
	static s32 pcm[2 * FR];
	struct pol p = { rmode, xtra, xq, phase, pcm, FR };
	struct ref r;
	static struct y2g g;
	struct tctx t;
	u16 *a = malloc(bufw * 2), *b = malloc(bufw * 2);
	int bad = 0;
	u32 s = seed ? seed : 1;
	int i;

	for (i = 0; i < 2 * FR; i++) {
		s = s * 1664525 + 1013904223;
		pcm[i] = (s32)(s & 0xffffff00);
	}
	memset(&r, 0, sizeof(r));
	r.phase = phase;
	r.cur = frame_at(&p, 0);
	r.next = frame_at(&p, 1);
	r.k = 2;
	r.extra = rmode ? (int)xtra : 2;
	memset(&g, 0, sizeof(g));
	g.t = &tables;
	g.phase = phase;
	g.cur = frame_at(&p, 0);
	g.next = frame_at(&p, 1);
	g.extra = r.extra;
	t.p = &p;
	t.k = 2;
	t.acc = t.xacc = 0;
	for (i = 0; i < nbuf && !bad; i++) {
		unsigned int n = bufw - (i % 3) * (unsigned int)(i & 1);	/* uneven lengths too */

		ref_fill(&r, &p, a, n);
		y2g_fill(&g, b, n, t_next, &t);
		if (memcmp(a, b, n * 2)) {
			unsigned int j;

			for (j = 0; j < n && a[j] == b[j]; j++)
				;
			printf("MISMATCH rmode %d xtra %u xq %u phase %d buf %u #%d at word %u: ref %04x got %04x\n", rmode, xtra, xq, phase, bufw, i, j,
			       a[j], b[j]);
			bad = 1;
		}
	}
	free(a);
	free(b);
	return bad;
}

static double now(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return ts.tv_sec + ts.tv_nsec * 1e-9;
}

int main(void)
{
	u16 base = 0x0a35;	/* arbitrary non-pad bits */
	int bad = 0, ph, i;
	unsigned int sizes[] = { 131072, 131040, 4096, 1000, 97, 31 };
	enum { N = 131072 };

	for (i = 0; i < 8; i++)
		lut[i] = (base & ~(1 << 11 | 1 << 12 | 1 << 14)) | ((i & 1) ? 1 << 11 : 0) | ((i & 2) ? 1 << 12 : 0) | ((i & 4) ? 1 << 14 : 0);
	y2g_tables_init(&tables, lut);
	for (ph = -8; ph <= 8; ph++) {
		for (i = 0; i < 6; i++) {
			bad |= one(1, 12, 0, ph, sizes[i], 6, 7 + ph);
			bad |= one(1, 12, 5, ph, sizes[i], 6, 9 + ph);
			bad |= one(1, 11, 15, ph, sizes[i], 6, 11);
			bad |= one(1, 0, 0, ph, sizes[i], 6, 13);
			bad |= one(0, 0, 0, ph, sizes[i], 6, 17);
		}
		bad |= one(1, 200, 9, ph, 4096, 6, 19);
	}
	printf("equivalence: %s\n", bad ? "FAILED" : "ok (17 phases x 6 buffer sizes x 5 rate policies, bit-identical)");

	{	/* speed, 48 kHz-style: 98.25 words a frame */
		enum { FR = 5000 };
		static s32 pcm[2 * FR];
		struct pol p = { 1, 12, 4, 0, pcm, FR };
		struct ref r;
		static struct y2g g;
		struct tctx t = { &p, 2, 0, 0 };
		u16 *a = malloc(N * 2);
		double t0, tr, tt;
		int rep = 300;
		u32 s = 1;

		for (i = 0; i < 2 * FR; i++) {
			s = s * 1664525 + 1013904223;
			pcm[i] = (s32)(s & 0xffffff00);
		}
		memset(&r, 0, sizeof(r));
		r.cur = frame_at(&p, 0);
		r.next = frame_at(&p, 1);
		r.k = 2;
		r.extra = 12;
		memset(&g, 0, sizeof(g));
		g.t = &tables;
		g.cur = r.cur;
		g.next = r.next;
		g.extra = 12;
		t0 = now();
		for (i = 0; i < rep; i++)
			ref_fill(&r, &p, a, N);
		tr = now() - t0;
		t0 = now();
		for (i = 0; i < rep; i++)
			y2g_fill(&g, a, N, t_next, &t);
		tt = now() - t0;
		printf("host speed (not the player): per-bit %.1f ns/word, table %.1f ns/word, %.1fx\n", tr * 1e9 / rep / N, tt * 1e9 / rep / N, tr / tt);
		free(a);
	}
	return bad;
}
