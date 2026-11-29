// SPDX-License-Identifier: GPL-2.0-only
/* Innioasis Y2 24-bit stereo playback at 44.1/48 kHz: a second PCM on the headphone card for sources with more than 16 valid
 * bits. The AFE serializer sends 16 payload bits per LRCK half at 48 kHz and below, so 24 bits cannot go through it. This
 * component builds the I2S waveform in software instead: a SCHED_FIFO thread turns ALSA frames into 16-bit words, two per BCLK
 * cell (BCLK low, BCLK high, LRCK and DATA held), and two generic AP_DMA channels (G_DMA0/1) write them into GPIO_DOUT group 2
 * (0x10005420) while GPIO43 (BCLK), GPIO44 (LRCK) and GPIO46 (DATA) are in GPIO mode. The CS43131 reads 48 BCLK per frame
 * (two 24-bit channels), set up by its own driver through the machine driver (y2-cs43131.c).
 *
 * Background: docs/knowledge/hires-24bit-dac-research.md (rates, timings, the dropout, hang and pop causes).
 * What the numbers rest on:
 *  - The write rate is 26 MHz / 5 = 5.196 M writes/s with the bus DCM off (TOP_DCMCTL bit 0, held cleared while streaming);
 *    with it on the stream only reaches 33.8 kHz. A frame is 96 writes plus a few "BCLK high" hold writes that set the rate:
 *    96 + 12 + 4/16 writes = 48.000 kHz, 96 + 21 + 13/16 = 44.1 kHz.
 *  - Each channel plays buffer A, jumps to buffer B (WRAP_EN, JUMP_ADDR) and stops: 2 x 131072 writes = 50.4 ms. The thread
 *    sleeps until 350 us before the expected end, polls EN every 10 us (back-to-back reads slow the stream and the DAC mutes
 *    for 40 ms), starts the other channel at once, then refills and re-arms the finished one. The pads keep their last state
 *    for the restart gap. The buffers are cached pages mapped for streaming DMA (uncached writes by the CPU slow the DMA's
 *    reads and make the stream noisy).
 *  - Everything the lab guarded stays: refuse to start unless the DMA is idle and the pads are in their AFE modes; the read
 *    pointer is checked against the channel's buffers at each handover; a channel that does not finish within 5 ms of the
 *    wake-up, or 20 late restarts in a row, ends the stream with an xrun (the PCM returns -EPIPE; Reborn falls back to the
 *    AFE sink). On any end the pads go back to the AFE FIRST, then the DMA stops, then DOUT and the DCM bit are restored.
 *  - The RGU watchdog is stopped and left alone while the pads carry the stream (y2_pm_watchdog_quiet): every RGU
 *    access, read or write, holds the always-on bus for 125-150 us (its 32 kHz clock), the stream stalls that long
 *    and the DAC mutes for 4-7 ms. That was the pop at high output levels, one per watchdogd ping every 15.5 s. It is
 *    stopped before the pads leave the AFE and restarted after they are back, so a hard freeze during 24-bit playback
 *    needs a power-button reset instead of the watchdog's warm reset.
 *
 * The ALSA position is "played": frames pulled from the ring minus what the two DMA runs still hold, interpolated by the
 * arch timer inside the running run. So drain waits for the last sample to leave and xruns are real ones.
 */
#include <clocksource/arm_arch_timer.h>
#include <linux/clk.h>
#include <linux/delay.h>
#include <linux/dma-mapping.h>
#include <linux/io.h>
#include <linux/kthread.h>
#include <linux/math64.h>
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/sched.h>
#include <linux/slab.h>
#include <sound/pcm_params.h>
#include <sound/soc.h>
#include "y2-hires-gen.h"
#include "/project/kernel/platform/boot.h"
#include "/project/kernel/platform/charger-idle.h"
#include "/project/kernel/platform/pm-journal.h"

/* AP_DMA generic channels */
#define DMA_RUNNING	0x008
#define DMA_BASE(c)	(0x080 + 0x80 * (c))
#define DMA_FLAG	0x00
#define DMA_INTEN	0x04
#define DMA_EN		0x08
#define DMA_RST		0x0c
#define DMA_STOP	0x10
#define DMA_CON		0x18
#define DMA_SRC		0x1c
#define DMA_DST		0x20
#define DMA_LEN1	0x24
#define DMA_LEN2	0x28
#define DMA_JUMP	0x2c
#define DMA_CONNECT	0x34
#define DMA_AXI		0x38
/* WSIZE 2 bytes, WRAP_EN (read side), WADDR_FIX_EN */
#define DMA_CON_RUN	((1U << 24) | BIT(15) | BIT(3))
/* GPIO group 2 (GPIO32..47): GPIO43 = BCLK bit 11, GPIO44 = LRCK bit 12, GPIO46 = DATA bit 14 */
#define GPIO_DIR2	0x020
#define GPIO_DOUT2	0x420
#define GPIO_MODE9	0x680
#define GPIO_MODE10	0x690
#define M9_MASK		(GENMASK(11, 9) | GENMASK(14, 12))
#define M10_MASK	GENMASK(5, 3)
#define PAD_BITS	(BIT(11) | BIT(12) | BIT(14))
#define TOP_DCMCTL	0x010
/* AFE pad modes the stream must start from, and the word values that put the pads back */
#define M9_AFE		((4U << 9) | (4U << 12))
#define M10_AFE		(3U << 3)

#define DMA_PHYS_DOUT2	0x10005420
#define MAX_BUF_WORDS	131072
#define MIN_BUF_WORDS	16384
#define WRITES_PER_US	5196		/* 5.196 M/s with the bus DCM off, x 1000 */
#define TICKS_PER_US	13		/* arch counter 13 MHz */
#define WAKE_EARLY_US	350
#define POLL_US		10
#define PREROLL_MS	300
#define LATE_LIMIT	20

struct y2h {
	struct device *dev;
	void __iomem *dma, *gpio, *topck;
	struct clk *apdma;
	struct task_struct *task;
	wait_queue_head_t idle_wq;
	raw_spinlock_t lock;		/* hardware state: hw_on and every register write of a running stream */
	raw_spinlock_t pos_lock;	/* position snapshot */
	struct snd_pcm_substream *ss;
	struct snd_pcm_runtime *rt;

	/* control, set by trigger() (atomic) and read by the thread */
	bool go, stop, active;
	bool hw_on;			/* pads in GPIO mode, DMA channels running (lock) */
	bool wdt_quiet, chg_quiet;			/* the RGU watchdog is stopped for this stream (thread only) */
	const char *end;		/* why the last stream ended */

	/* buffers: 4 x buf_words 16-bit words, two per channel */
	u16 *buf[4];
	dma_addr_t bdma[4];
	unsigned int buf_words, buf_order;

	/* stream parameters (hw_params) */
	unsigned int rate, xtra, xq, xacc;
	int phase;

	/* generator */
	struct y2g g;
	struct y2g_tables tabs;
	u16 lut[8];
	u64 pulled;			/* frames taken from the ring since prepare */
	unsigned long pulled_mod, ridx;	/* the same modulo the ring boundary / buffer size */

	/* restore values */
	u32 orig_m9, orig_m10, orig_dir, orig_dout, orig_dcm;

	/* position: frames played before the running run, the running run's frames and start time, the armed run's frames */
	u64 played, play_frames, queued_frames, play_t0, run_ticks;
	u64 run_frames[2];

	/* statistics */
	u32 runs, late, guard, err, underruns, fill_max_us;
	u64 started, stopped;

	/* run timing diagnostics (test kernel): how much longer or shorter than usual each run was, and the worst ones */
	u64 ref_ticks, t_begin;
	u32 hist[9], ol_n, hand_max_ns, wake_max_us, poll_max;
	s32 def_last, def_min, def_max;
	struct { u32 ms; s32 dev_ns; u32 hand_ns; u32 wake_us; s32 def; } ol[64];
};

static unsigned int refill_gap_us;
module_param(refill_gap_us, uint, 0644);
MODULE_PARM_DESC(refill_gap_us, "test: refill in 16 KB pieces, each cleaned from the cache at once, with this many us of sleep between pieces (0 = one burst)");

static int phase = 1;
module_param(phase, int, 0644);
MODULE_PARM_DESC(phase, "data delay against LRCK in BCLK cells (-8..8); 1 = I2S as the codec driver programs it (FSD 2)");

static u64 tk_ns(u64 t)
{
	return div_u64(t * 1000ULL, TICKS_PER_US);
}

static void __iomem *ch(struct y2h *h, int c)
{
	return h->dma + DMA_BASE(c);
}

static void ch_stop(struct y2h *h, int c)
{
	writel(1, ch(h, c) + DMA_STOP);
	udelay(5);
	writel(0, ch(h, c) + DMA_STOP);
	writel(2, ch(h, c) + DMA_RST);
	writel(0, ch(h, c) + DMA_RST);
	writel(0, ch(h, c) + DMA_FLAG);
}

static int ch_arm(struct y2h *h, int c)
{
	void __iomem *g = ch(h, c);
	dma_addr_t a = h->bdma[2 * c], b = h->bdma[2 * c + 1];
	u32 bytes = 2 * h->buf_words;

	writel(0, g + DMA_FLAG);
	writel(0, g + DMA_INTEN);
	writel(0, g + DMA_CONNECT);
	writel(0, g + DMA_AXI);
	writel(a, g + DMA_SRC);
	writel(DMA_PHYS_DOUT2, g + DMA_DST);
	writel(bytes, g + DMA_LEN1);
	writel(bytes, g + DMA_LEN2);
	writel(b, g + DMA_JUMP);
	writel(DMA_CON_RUN, g + DMA_CON);
	if (readl(g + DMA_SRC) != (u32)a || readl(g + DMA_DST) != DMA_PHYS_DOUT2 || readl(g + DMA_LEN1) != bytes ||
	    readl(g + DMA_LEN2) != bytes || readl(g + DMA_JUMP) != (u32)b || readl(g + DMA_CON) != DMA_CON_RUN)
		return -EIO;
	return 0;
}

static bool src_ok(struct y2h *h, int c, u32 s)
{
	u32 a = h->bdma[2 * c], b = h->bdma[2 * c + 1], n = 2 * h->buf_words;

	return (s >= a && s <= a + n) || (s >= b && s <= b + n);
}

static void pads_to_gpio(struct y2h *h)
{
	writel(readl(h->gpio + GPIO_DIR2) | PAD_BITS, h->gpio + GPIO_DIR2);
	writel(M9_MASK, h->gpio + GPIO_MODE9 + 8);	/* CLR: GPIO43 and GPIO44 to mode 0 */
	writel(M10_MASK, h->gpio + GPIO_MODE10 + 8);	/* CLR: GPIO46 to mode 0 */
}

static void pads_back(struct y2h *h)
{
	writel(M9_MASK, h->gpio + GPIO_MODE9 + 8);
	writel(h->orig_m9 & M9_MASK, h->gpio + GPIO_MODE9 + 4);
	writel(M10_MASK, h->gpio + GPIO_MODE10 + 8);
	writel(h->orig_m10 & M10_MASK, h->gpio + GPIO_MODE10 + 4);
	writel((readl(h->gpio + GPIO_DIR2) & ~PAD_BITS) | (h->orig_dir & PAD_BITS), h->gpio + GPIO_DIR2);
}

/* Lock held. The order is the one the lab settled on: pads back to the AFE first, then the DMA, then DOUT and the DCM bit. */
static void hw_off(struct y2h *h)
{
	pads_back(h);
	ch_stop(h, 0);
	ch_stop(h, 1);
	writel((readl(h->gpio + GPIO_DOUT2) & ~0xffffU) | (h->orig_dout & 0xffff), h->gpio + GPIO_DOUT2);
	writel((readl(h->topck + TOP_DCMCTL) & ~1U) | (h->orig_dcm & 1U), h->topck + TOP_DCMCTL);
	h->hw_on = false;
}

/* ---- ring and generator ---- */

static u64 pull_frame(struct y2h *h)
{
	struct snd_pcm_runtime *rt = h->rt;
	const u32 *src = (const u32 *)rt->dma_area + 2 * h->ridx;
	snd_pcm_sframes_t d = (snd_pcm_sframes_t)READ_ONCE(rt->control->appl_ptr) - (snd_pcm_sframes_t)h->pulled_mod;
	u64 l = 0, r = 0;

	if (d < 0)
		d += rt->boundary;
	if (d > 0 && d <= (snd_pcm_sframes_t)rt->buffer_size) {
		l = src[0] & 0xffffff;
		r = src[1] & 0xffffff;
	} else {
		h->underruns++;	/* the ring is empty: silence keeps the DAC locked; ALSA sees the xrun from the position */
	}
	h->pulled++;
	if (++h->pulled_mod >= rt->boundary)
		h->pulled_mod = 0;
	if (++h->ridx >= rt->buffer_size)
		h->ridx = 0;
	return (l << 24) | r;
}

static int frame_extra(struct y2h *h)
{
	int extra = h->xtra;

	h->xacc += h->xq;	/* xq/16 more hold writes per frame on average */
	if (h->xacc >= 16) {
		h->xacc -= 16;
		extra++;
	}
	return extra;
}

static void gen_next(struct y2g *g, void *ctx)
{
	struct y2h *h = ctx;

	y2g_rotate(g, pull_frame(h));
	g->phase = clamp(READ_ONCE(phase), -8, 8);
	g->extra = frame_extra(h);
}

static void fill(struct y2h *h, u16 *dst, unsigned int n)
{
	unsigned int i = 0;

	while (i < n) {
		unsigned int c = min(n - i, 8192U);

		cond_resched();	/* PREEMPT_NONE kernel: let the watchdog and higher-priority work in */
		y2g_fill(&h->g, dst + i, c, gen_next, h);
		i += c;
	}
}

/* fill one channel's two buffers; returns the frames they hold */
static u64 refill(struct y2h *h, int c)
{
	u64 f0 = h->pulled, t0 = arch_timer_read_counter(), us;
	unsigned int gap = READ_ONCE(refill_gap_us), b, i;

	if (gap && h->hw_on) {
		/* spread the work and the cache clean over the run instead of one burst */
		for (b = 0; b < 2; b++)
			for (i = 0; i < h->buf_words; i += 8192) {
				fill(h, h->buf[2 * c + b] + i, 8192);
				dma_sync_single_range_for_device(h->dev, h->bdma[2 * c + b], 2 * i, 2 * 8192, DMA_TO_DEVICE);
				usleep_range(gap, gap + 20);
			}
	} else {
		fill(h, h->buf[2 * c], h->buf_words);
		fill(h, h->buf[2 * c + 1], h->buf_words);
		dma_sync_single_for_device(h->dev, h->bdma[2 * c], 2 * h->buf_words, DMA_TO_DEVICE);
		dma_sync_single_for_device(h->dev, h->bdma[2 * c + 1], 2 * h->buf_words, DMA_TO_DEVICE);
	}
	dma_wmb();
	us = div_u64(tk_ns(arch_timer_read_counter() - t0), 1000);
	if (us > h->fill_max_us)
		h->fill_max_us = us;
	return h->pulled - f0;
}

static void gen_reset(struct y2h *h)
{
	unsigned int i;

	for (i = 0; i < 8; i++)
		h->lut[i] = (h->orig_dout & 0xffff & ~PAD_BITS) | ((i & 1) ? BIT(11) : 0) | ((i & 2) ? BIT(12) : 0) |
			    ((i & 4) ? BIT(14) : 0);
	y2g_tables_init(&h->tabs, h->lut);
	memset(&h->g, 0, sizeof(h->g));
	h->g.t = &h->tabs;
	h->xacc = 0;
	h->g.phase = clamp(READ_ONCE(phase), -8, 8);
	h->g.cur = pull_frame(h);
	h->g.next = pull_frame(h);
	h->g.extra = h->xtra;
}

/* ---- position ---- */

static void pos_set(struct y2h *h, u64 played, u64 frames, u64 queued, u64 t0, u64 run)
{
	unsigned long flags;

	raw_spin_lock_irqsave(&h->pos_lock, flags);
	h->played = played;
	h->play_frames = frames;
	h->queued_frames = queued;
	h->play_t0 = t0;
	h->run_ticks = run;
	raw_spin_unlock_irqrestore(&h->pos_lock, flags);
}

/* frames played so far, and the frames still queued (running run's remainder plus the armed run) */
static u64 pos_get(struct y2h *h, u64 *queued)
{
	unsigned long flags;
	u64 played, frames, q, t0, run, part = 0, now;

	raw_spin_lock_irqsave(&h->pos_lock, flags);
	played = h->played;
	frames = h->play_frames;
	q = h->queued_frames;
	t0 = h->play_t0;
	run = h->run_ticks;
	raw_spin_unlock_irqrestore(&h->pos_lock, flags);
	if (frames && run) {
		now = arch_timer_read_counter();
		if (now >= t0 + run)
			part = frames;
		else if (now > t0)
			part = div64_u64(frames * (now - t0), run);
	}
	if (queued)
		*queued = q + frames - part;	/* what the DMA still has to play: the running run's rest plus the armed run */
	return played + part;
}

/* ---- the stream ---- */

static int hw_check_idle(struct y2h *h)
{
	u32 m9 = readl(h->gpio + GPIO_MODE9), m10 = readl(h->gpio + GPIO_MODE10);

	if ((m9 & M9_MASK) != M9_AFE || (m10 & M10_MASK) != M10_AFE)
		return -EBUSY;
	if ((readl(ch(h, 0) + DMA_EN) & 1) || (readl(ch(h, 1) + DMA_EN) & 1) || (readl(h->dma + DMA_RUNNING) & 3))
		return -EBUSY;
	return 0;
}

static void stream_fail(struct y2h *h, const char *why)
{
	unsigned long flags;

	raw_spin_lock_irqsave(&h->lock, flags);
	if (h->hw_on)
		hw_off(h);
	h->end = why;
	raw_spin_unlock_irqrestore(&h->lock, flags);
	snd_pcm_stop_xrun(h->ss);
}

static bool stopping(struct y2h *h)
{
	return READ_ONCE(h->stop) || kthread_should_stop();
}

/* one finished run: its length against the running reference, the handover delay and how late the thread woke */
static void run_note(struct y2h *h, u64 dur, u64 hand, s64 wake_late, unsigned int polls)
{
	static const u32 edge_us[8] = { 2, 5, 10, 20, 50, 100, 200, 400 };
	s64 dev_ns;
	u32 a, b;

	if (!h->ref_ticks)
		h->ref_ticks = dur;
	dev_ns = div_s64(((s64)dur - (s64)h->ref_ticks) * 1000, TICKS_PER_US);
	a = div_u64(dev_ns < 0 ? -dev_ns : dev_ns, 1000);
	for (b = 0; b < 8 && a >= edge_us[b]; b++)
		;
	h->hist[b]++;
	if (a < 20)
		h->ref_ticks += div_s64((s64)dur - (s64)h->ref_ticks, 32);
	if (a >= 20 && h->ol_n < ARRAY_SIZE(h->ol)) {
		h->ol[h->ol_n].ms = div_u64(tk_ns((arch_timer_read_counter() - h->t_begin)), 1000000);
		h->ol[h->ol_n].dev_ns = dev_ns;
		h->ol[h->ol_n].def = h->def_last;
		h->ol[h->ol_n].hand_ns = tk_ns(hand);
		h->ol[h->ol_n].wake_us = wake_late > 0 ? div_u64(tk_ns(wake_late), 1000) : 0;
		h->ol_n++;
	}
	if (tk_ns(hand) > h->hand_max_ns)
		h->hand_max_ns = tk_ns(hand);
	if (wake_late > 0 && div_u64(tk_ns(wake_late), 1000) > h->wake_max_us)
		h->wake_max_us = div_u64(tk_ns(wake_late), 1000);
	if (polls > h->poll_max)
		h->poll_max = polls;
}

static void run_stream(struct y2h *h)
{
	unsigned int need = 4 * h->buf_words / (96 + h->xtra) + 16, late_run = 0, waited = 0;
	u64 t_start, run_ticks, expect, now, ts, te, played = 0;
	unsigned long flags;
	int cur = 0, nxt = 1, ret;
	bool late;

	/* wait for the application to fill the ring (4 buffers' worth) before anything touches the pads */
	while (!stopping(h)) {
		snd_pcm_sframes_t d = (snd_pcm_sframes_t)READ_ONCE(h->rt->control->appl_ptr) - (snd_pcm_sframes_t)h->pulled_mod;

		if (d < 0)
			d += h->rt->boundary;
		if (d >= need || waited >= PREROLL_MS)
			break;
		msleep(2);
		waited += 2;
	}
	if (stopping(h))
		goto out;
	ret = clk_prepare_enable(h->apdma);
	if (ret) {
		stream_fail(h, "error: AP_DMA clock");
		goto out;
	}
	h->orig_m9 = readl(h->gpio + GPIO_MODE9);
	h->orig_m10 = readl(h->gpio + GPIO_MODE10);
	h->orig_dir = readl(h->gpio + GPIO_DIR2);
	h->orig_dout = readl(h->gpio + GPIO_DOUT2);
	h->orig_dcm = readl(h->topck + TOP_DCMCTL);
	if (hw_check_idle(h)) {
		stream_fail(h, "refused: DMA busy or the pads are not in their AFE modes");
		goto clk;
	}
	gen_reset(h);
	h->run_frames[0] = refill(h, 0);
	h->run_frames[1] = refill(h, 1);
	ch_stop(h, 0);
	ch_stop(h, 1);
	if (ch_arm(h, 0) || ch_arm(h, 1)) {
		ch_stop(h, 0);
		ch_stop(h, 1);
		stream_fail(h, "error: DMA registers do not read back");
		goto clk;
	}
	/* one run of 2 x buf_words writes at 5.196 M/s, in 13 MHz ticks */
	run_ticks = div_u64((u64)2 * h->buf_words * 1000 * TICKS_PER_US, WRITES_PER_US);
	/* The watchdog's ~140 us RGU accesses end before the pads leave the AFE (restarted at clk:, after they are back). */
	h->wdt_quiet = !y2_pm_watchdog_quiet(true);
	y2_charger_stream_quiet(true);
	h->chg_quiet = true;
	raw_spin_lock_irqsave(&h->lock, flags);
	if (stopping(h)) {
		ch_stop(h, 0);
		ch_stop(h, 1);
		raw_spin_unlock_irqrestore(&h->lock, flags);
		goto clk;
	}
	writel(h->orig_dcm & ~1U, h->topck + TOP_DCMCTL);	/* bus DCM off: 5 instead of 8 bus cycles per write */
	writel(1, ch(h, 0) + DMA_EN);
	t_start = arch_timer_read_counter();
	h->t_begin = t_start;
	h->ref_ticks = 0;
	h->ol_n = h->hand_max_ns = h->wake_max_us = h->poll_max = 0;
	h->def_min = h->def_max = 0;
	memset(h->hist, 0, sizeof(h->hist));
	pads_to_gpio(h);
	h->hw_on = true;
	raw_spin_unlock_irqrestore(&h->lock, flags);
	pos_set(h, 0, h->run_frames[0], h->run_frames[1], t_start, run_ticks);
	h->runs = h->late = h->guard = h->err = 0;
	h->end = "running";

	while (!stopping(h)) {
		s64 wait_ns;
		unsigned int polls = 0;
		u32 s;

		expect = t_start + run_ticks;
		now = arch_timer_read_counter();
		wait_ns = (s64)tk_ns(expect - now) - WAKE_EARLY_US * 1000LL;
		if (expect > now && wait_ns > 0)
			usleep_range(div_u64(wait_ns, 1000), div_u64(wait_ns, 1000) + 20);
		raw_spin_lock_irqsave(&h->lock, flags);
		if (!h->hw_on || stopping(h)) {	/* trigger(STOP) already switched the hardware off */
			raw_spin_unlock_irqrestore(&h->lock, flags);
			break;
		}
		ts = arch_timer_read_counter();
		late = !(readl(ch(h, cur) + DMA_EN) & 1);
		s = readl(ch(h, cur) + DMA_SRC);
		if (!src_ok(h, cur, s)) {
			h->guard++;
			raw_spin_unlock_irqrestore(&h->lock, flags);
			stream_fail(h, "guard: read pointer outside the channel buffers");
			goto clk;
		}
		while (readl(ch(h, cur) + DMA_EN) & 1) {
			if (arch_timer_read_counter() - ts > 5000ULL * TICKS_PER_US) {
				h->err++;
				raw_spin_unlock_irqrestore(&h->lock, flags);
				stream_fail(h, "error: channel did not finish 5 ms after the wake-up");
				goto clk;
			}
			polls++;
			udelay(POLL_US);	/* every CPU read takes a write slot from the stream */
		}
		te = arch_timer_read_counter();
		if (!late)
			run_ticks = te - t_start;	/* the next run takes as long as this one did (the rate drifts with bus load) */
		else
			run_ticks = ts - t_start - TICKS_PER_US * WAKE_EARLY_US / 2;
		writel(1, ch(h, nxt) + DMA_EN);
		now = arch_timer_read_counter();
		raw_spin_unlock_irqrestore(&h->lock, flags);
		if (!late)
			run_note(h, te - t_start, now - te, (s64)ts - (s64)(expect - TICKS_PER_US * WAKE_EARLY_US), polls);
		udelay(10);
		if (readl(ch(h, nxt) + DMA_DST) != DMA_PHYS_DOUT2 || readl(ch(h, cur) + DMA_DST) != DMA_PHYS_DOUT2) {
			h->guard++;
			stream_fail(h, "guard: a channel's destination moved off GPIO_DOUT2");
			goto clk;
		}
		if (late) {
			h->late++;
			if (++late_run > LATE_LIMIT) {
				h->err++;
				stream_fail(h, "error: 20 restarts in a row were late (refill slower than the stream)");
				goto clk;
			}
		} else {
			late_run = 0;
		}
		t_start = now;
		h->runs++;
		/* channel nxt is playing now; cur is finished: count it as played and re-arm it with the next 50 ms */
		played += h->run_frames[cur];
		pos_set(h, played, h->run_frames[nxt], 0, t_start, run_ticks);
		writel(2, ch(h, cur) + DMA_RST);	/* hard reset of the finished channel before re-arming it */
		writel(0, ch(h, cur) + DMA_RST);
		writel(0, ch(h, cur) + DMA_FLAG);
		h->run_frames[cur] = refill(h, cur);
		raw_spin_lock_irqsave(&h->lock, flags);
		if (h->hw_on && h->ref_ticks) {
			/* where the running run's read pointer is against where its start time and the usual run length put it */
			u32 src = readl(ch(h, nxt) + DMA_SRC);
			u64 el = arch_timer_read_counter() - t_start;
			u32 done, a = h->bdma[2 * nxt], bb = h->bdma[2 * nxt + 1];
			s64 want = div64_u64(el * 2 * h->buf_words, h->ref_ticks);

			if (src >= a && src < a + 2 * h->buf_words)
				done = (src - a) / 2;
			else if (src >= bb && src < bb + 2 * h->buf_words)
				done = h->buf_words + (src - bb) / 2;
			else
				done = 0;
			h->def_last = (s32)(want - done);
			h->def_min = min(h->def_min, h->def_last);
			h->def_max = max(h->def_max, h->def_last);
		}
		ret = h->hw_on ? ch_arm(h, cur) : 0;
		raw_spin_unlock_irqrestore(&h->lock, flags);
		if (ret) {
			h->err++;
			stream_fail(h, "error: re-arm read-back mismatch");
			goto clk;
		}
		pos_set(h, played, h->run_frames[nxt], h->run_frames[cur], t_start, run_ticks);
		if (h->ss)
			snd_pcm_period_elapsed(h->ss);
		swap(cur, nxt);
	}
	/* stopped from outside (trigger STOP did the hardware) or the thread was asked to end */
	raw_spin_lock_irqsave(&h->lock, flags);
	if (h->hw_on)
		hw_off(h);
	raw_spin_unlock_irqrestore(&h->lock, flags);
clk:
	if (h->wdt_quiet) {	/* every path here has the pads back on the AFE */
		y2_pm_watchdog_quiet(false);
		h->wdt_quiet = false;
	}
	if (h->chg_quiet) {
		y2_charger_stream_quiet(false);
		h->chg_quiet = false;
	}
	clk_disable_unprepare(h->apdma);
out:
	return;
}

static int y2h_thread(void *data)
{
	struct y2h *h = data;

	sched_set_fifo(current);
	for (;;) {
		set_current_state(TASK_IDLE);
		if (kthread_should_stop()) {
			__set_current_state(TASK_RUNNING);
			break;
		}
		if (!smp_load_acquire(&h->go)) {
			schedule();
			continue;
		}
		__set_current_state(TASK_RUNNING);
		run_stream(h);
		WRITE_ONCE(h->go, false);
		smp_store_release(&h->active, false);
		wake_up(&h->idle_wq);
	}
	return 0;
}

/* ---- ASoC ---- */

static const struct snd_pcm_hardware y2h_hw = {
	.info = SNDRV_PCM_INFO_INTERLEAVED | SNDRV_PCM_INFO_BLOCK_TRANSFER,
	.formats = SNDRV_PCM_FMTBIT_S24_LE,
	.rates = SNDRV_PCM_RATE_44100 | SNDRV_PCM_RATE_48000,
	.rate_min = 44100, .rate_max = 48000,
	.channels_min = 2, .channels_max = 2,
	/* the ring holds what the two armed runs took (about 100 ms, 4900 frames, until it has played) plus the next refill: 16384 frames */
	.buffer_bytes_max = 256 * 1024,
	.period_bytes_min = 4096, .period_bytes_max = 64 * 1024,
	.periods_min = 2, .periods_max = 64,
};

static int y2h_startup(struct snd_pcm_substream *ss, struct snd_soc_dai *dai)
{
	struct y2h *h = snd_soc_dai_get_drvdata(dai);
	int ret;

	snd_soc_set_runtime_hwparams(ss, &y2h_hw);
	ret = snd_pcm_hw_constraint_integer(ss->runtime, SNDRV_PCM_HW_PARAM_PERIODS);
	if (ret >= 0)	/* the ring must hold the armed runs, see y2h_hw */
		ret = snd_pcm_hw_constraint_minmax(ss->runtime, SNDRV_PCM_HW_PARAM_BUFFER_BYTES, 128 * 1024, 256 * 1024);
	if (ret < 0)
		return ret;
	h->ss = ss;
	h->rt = ss->runtime;
	return 0;
}

static void free_buffers(struct y2h *h)
{
	unsigned int i;

	for (i = 0; i < 4; i++) {
		if (!h->buf[i])
			continue;
		dma_unmap_single(h->dev, h->bdma[i], PAGE_SIZE << h->buf_order, DMA_TO_DEVICE);
		free_pages((unsigned long)h->buf[i], h->buf_order);
		h->buf[i] = NULL;
	}
}

/* 4 x 256 KB of contiguous cached pages; fewer words per buffer when memory is fragmented (more wake-ups, same stream) */
static int alloc_buffers(struct y2h *h)
{
	unsigned int words, i;

	for (words = MAX_BUF_WORDS; words >= MIN_BUF_WORDS; words /= 2) {
		h->buf_words = words;
		h->buf_order = get_order(2 * words);
		for (i = 0; i < 4; i++) {
			h->buf[i] = (u16 *)__get_free_pages(GFP_KERNEL | __GFP_ZERO | __GFP_NOWARN | __GFP_NORETRY, h->buf_order);
			if (!h->buf[i])
				break;
			h->bdma[i] = dma_map_single(h->dev, h->buf[i], PAGE_SIZE << h->buf_order, DMA_TO_DEVICE);
			if (dma_mapping_error(h->dev, h->bdma[i]) || (h->bdma[i] & 7)) {
				free_pages((unsigned long)h->buf[i], h->buf_order);
				h->buf[i] = NULL;
				break;
			}
		}
		if (i == 4)
			return 0;
		free_buffers(h);
	}
	return -ENOMEM;
}

static void wait_idle(struct y2h *h)
{
	wait_event(h->idle_wq, !smp_load_acquire(&h->active));
}

static void stop_thread(struct y2h *h)
{
	if (!h->task)
		return;
	WRITE_ONCE(h->stop, true);
	kthread_stop(h->task);
	h->task = NULL;
}

static int y2h_hw_free(struct snd_pcm_substream *ss, struct snd_soc_dai *dai)
{
	struct y2h *h = snd_soc_dai_get_drvdata(dai);

	stop_thread(h);
	free_buffers(h);
	return 0;
}

static void y2h_shutdown(struct snd_pcm_substream *ss, struct snd_soc_dai *dai)
{
	struct y2h *h = snd_soc_dai_get_drvdata(dai);

	y2h_hw_free(ss, dai);
	h->ss = NULL;
	h->rt = NULL;
}

static int y2h_hw_params(struct snd_pcm_substream *ss, struct snd_pcm_hw_params *params, struct snd_soc_dai *dai)
{
	struct y2h *h = snd_soc_dai_get_drvdata(dai);
	int ret;

	if (params_channels(params) != 2 || params_format(params) != SNDRV_PCM_FORMAT_S24_LE)
		return -EINVAL;
	switch (params_rate(params)) {
	case 44100:
		h->xtra = 21;
		h->xq = 13;
		break;
	case 48000:
		h->xtra = 12;
		h->xq = 4;
		break;
	default:
		return -EINVAL;
	}
	h->rate = params_rate(params);
	y2h_hw_free(ss, dai);
	ret = alloc_buffers(h);	/* the AP_DMA block needs its clock: the thread checks the hardware once that is on */
	if (ret)
		return ret;
	WRITE_ONCE(h->stop, false);
	WRITE_ONCE(h->go, false);
	h->active = false;
	h->task = kthread_run(y2h_thread, h, "y2-hires");
	if (IS_ERR(h->task)) {
		ret = PTR_ERR(h->task);
		h->task = NULL;
		free_buffers(h);
		return ret;
	}
	dev_info(h->dev, "%u Hz S24_LE stereo, 4 x %u words, %u+%u/16 hold writes per frame, phase %d\n", h->rate,
		 h->buf_words, h->xtra, h->xq, phase);
	return 0;
}

static int y2h_prepare(struct snd_pcm_substream *ss, struct snd_soc_dai *dai)
{
	struct y2h *h = snd_soc_dai_get_drvdata(dai);

	wait_idle(h);	/* the thread of the previous start has left the hardware */
	h->pulled = 0;
	h->pulled_mod = 0;
	h->ridx = 0;
	h->underruns = 0;
	WRITE_ONCE(h->stop, false);
	pos_set(h, 0, 0, 0, 0, 0);
	return 0;
}

static int y2h_trigger(struct snd_pcm_substream *ss, int cmd, struct snd_soc_dai *dai)
{
	struct y2h *h = snd_soc_dai_get_drvdata(dai);
	unsigned long flags;
	u64 played;

	switch (cmd) {
	case SNDRV_PCM_TRIGGER_START:
	case SNDRV_PCM_TRIGGER_RESUME:
		if (!h->task || smp_load_acquire(&h->active))
			return -EBUSY;
		WRITE_ONCE(h->stop, false);
		h->started++;
		smp_store_release(&h->active, true);
		smp_store_release(&h->go, true);
		wake_up_process(h->task);
		return 0;
	case SNDRV_PCM_TRIGGER_STOP:
	case SNDRV_PCM_TRIGGER_SUSPEND:
		/* Atomic context (ALSA calls this with the stream lock, also from our own period_elapsed): switch the hardware
		 * off here, MMIO only, and let the thread find out. */
		WRITE_ONCE(h->stop, true);
		played = pos_get(h, NULL);
		raw_spin_lock_irqsave(&h->lock, flags);
		if (h->hw_on)
			hw_off(h);
		raw_spin_unlock_irqrestore(&h->lock, flags);
		pos_set(h, played, 0, 0, 0, 0);
		h->stopped++;
		if (h->task)
			wake_up_process(h->task);
		return 0;
	}
	return -EINVAL;
}

static int y2h_set_fmt(struct snd_soc_dai *dai, unsigned int fmt)
{
	return fmt == (SND_SOC_DAIFMT_I2S | SND_SOC_DAIFMT_NB_NF | SND_SOC_DAIFMT_CBP_CFP) ? 0 : -EINVAL;
}

static const struct snd_soc_dai_ops y2h_ops = {
	.startup = y2h_startup, .shutdown = y2h_shutdown, .hw_params = y2h_hw_params, .hw_free = y2h_hw_free,
	.prepare = y2h_prepare, .trigger = y2h_trigger, .set_fmt = y2h_set_fmt,
};

static struct snd_soc_dai_driver y2h_dai = {
	.name = "y2-hires",
	.playback = {
		.stream_name = "Y2 HiRes Playback", .channels_min = 2, .channels_max = 2,
		.rates = SNDRV_PCM_RATE_44100 | SNDRV_PCM_RATE_48000, .formats = SNDRV_PCM_FMTBIT_S24_LE,
	},
	.ops = &y2h_ops,
};

static snd_pcm_uframes_t y2h_pointer(struct snd_soc_component *component, struct snd_pcm_substream *ss)
{
	struct y2h *h = snd_soc_component_get_drvdata(component);
	u32 rem;

	div_u64_rem(pos_get(h, NULL), ss->runtime->buffer_size, &rem);
	return rem;
}

static int y2h_pcm_new(struct snd_soc_component *component, struct snd_soc_pcm_runtime *rtd)
{
	/* The generator reads the ring with the CPU: ordinary cached pages, no DMA mapping of the ring. */
	return snd_pcm_set_managed_buffer_all(rtd->pcm, SNDRV_DMA_TYPE_VMALLOC, component->dev, 0, 256 * 1024);
}

static const struct snd_soc_component_driver y2h_component = {
	.name = "y2-hires", .pointer = y2h_pointer, .pcm_construct = y2h_pcm_new,
};

/* Bounded read-only diagnostics, no MMIO. */
static ssize_t state_show(struct device *dev, struct device_attribute *attr, char *buf)
{
	struct y2h *h = dev_get_drvdata(dev);
	u64 queued = 0, played = pos_get(h, &queued);

	return sysfs_emit(buf, "running=%u rate=%u buf_words=%u runs=%u late=%u guard=%u err=%u underruns=%u fill_max_us=%u "
			       "played=%llu queued=%llu starts=%llu stops=%llu wdt_quiet=%u end=\"%s\"\n",
			  h->active, h->rate, h->buf_words, h->runs, h->late, h->guard, h->err, h->underruns, h->fill_max_us,
			  played, queued, h->started, h->stopped, READ_ONCE(h->wdt_quiet), h->end ? h->end : "none");
}
static DEVICE_ATTR_RO(state);

/* Run timing (test kernel): histogram of |run length - reference| in us (<2 <5 <10 <20 <50 <100 <200 <400 >=400), then the runs
 * 20 us or more off: time since the stream start (ms), deviation (ns), handover delay (ns), how late the thread woke (us). */
static ssize_t runlog_show(struct device *dev, struct device_attribute *attr, char *buf)
{
	struct y2h *h = dev_get_drvdata(dev);
	unsigned int i, n = 0;

	n += sysfs_emit_at(buf, n, "runs=%u hist=%u,%u,%u,%u,%u,%u,%u,%u,%u hand_max_ns=%u wake_max_us=%u poll_max=%u ref_ns=%llu outliers=%u def_min=%d def_max=%d\n",
			   h->runs, h->hist[0], h->hist[1], h->hist[2], h->hist[3], h->hist[4], h->hist[5], h->hist[6], h->hist[7],
			   h->hist[8], h->hand_max_ns, h->wake_max_us, h->poll_max, tk_ns(h->ref_ticks), h->ol_n, h->def_min, h->def_max);
	for (i = 0; i < h->ol_n && n < PAGE_SIZE - 80; i++)
		n += sysfs_emit_at(buf, n, "%u %d %u %u %d\n", h->ol[i].ms, h->ol[i].dev_ns, h->ol[i].hand_ns, h->ol[i].wake_us, h->ol[i].def);
	return n;
}
static DEVICE_ATTR_RO(runlog);

/* Software contract (same schema as the AFE's pcm_contract): what this PCM accepts, no electrical capture behind it. */
static ssize_t pcm_contract_show(struct device *dev, struct device_attribute *attr, char *buf)
{
	struct y2h *h = dev_get_drvdata(dev);
	unsigned int rate = READ_ONCE(h->rate);
	bool running = READ_ONCE(h->active);

	return sysfs_emit(buf,
		"{\"schema\":\"org.y2linux.pcm-contract/v1\","
		"\"evidence\":\"driver_contract\",\"physical_bit_capture\":false,"
		"\"hardware_max_meaningful_bits\":null,"
		"\"supported_modes\":[{\"alsa_format\":\"S24_LE\","
		"\"container_bits\":32,\"meaningful_bits\":24,\"channels\":2,"
		"\"dma_format\":\"interleaved_s24_le_ring\",\"path\":\"gpio_dma_i2s\","
		"\"i2s_slot_bits\":24,\"i2s_payload_bits\":24,\"dac_input_word_bits\":24,"
		"\"rates_hz\":[44100,48000]}],"
		"\"current\":{\"configured\":%s,\"running\":%s,\"rate_hz\":%u}}\n",
		rate ? "true" : "false", running ? "true" : "false", rate);
}
static DEVICE_ATTR_RO(pcm_contract);
static struct attribute *y2h_attrs[] = { &dev_attr_state.attr, &dev_attr_runlog.attr, &dev_attr_pcm_contract.attr, NULL };
ATTRIBUTE_GROUPS(y2h);

static int y2h_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct resource *res;
	struct y2h *h;
	int ret;

	if (IS_ENABLED(CONFIG_Y2_POWER) && !y2_normal_boot_enabled())
		return -EPROBE_DEFER;
	ret = dma_set_mask_and_coherent(dev, DMA_BIT_MASK(32));
	if (ret)
		return ret;
	h = devm_kzalloc(dev, sizeof(*h), GFP_KERNEL);
	if (!h)
		return -ENOMEM;
	h->dev = dev;
	raw_spin_lock_init(&h->lock);
	raw_spin_lock_init(&h->pos_lock);
	init_waitqueue_head(&h->idle_wq);
	/* The GPIO and TOPCKGEN blocks belong to the pinctrl and clock drivers: mapped here without claiming them; only the
	 * pad mode/direction set and clear aliases, GPIO_DOUT2 and TOP_DCMCTL bit 0 are written, and only while streaming. */
	res = platform_get_resource(pdev, IORESOURCE_MEM, 0);
	if (!res)
		return -ENODEV;
	h->dma = devm_ioremap(dev, res->start, resource_size(res));
	res = platform_get_resource(pdev, IORESOURCE_MEM, 1);
	if (!res)
		return -ENODEV;
	h->gpio = devm_ioremap(dev, res->start, resource_size(res));
	res = platform_get_resource(pdev, IORESOURCE_MEM, 2);
	if (!res)
		return -ENODEV;
	h->topck = devm_ioremap(dev, res->start, resource_size(res));
	if (!h->dma || !h->gpio || !h->topck)
		return -ENOMEM;
	h->apdma = devm_clk_get(dev, NULL);
	if (IS_ERR(h->apdma))
		return dev_err_probe(dev, PTR_ERR(h->apdma), "AP_DMA clock\n");
	platform_set_drvdata(pdev, h);
	ret = devm_snd_soc_register_component(dev, &y2h_component, &y2h_dai, 1);
	if (ret)
		return ret;
	dev_info(dev, "24-bit stereo 44.1/48 kHz through GPIO-DMA, S24_LE; opt-in second PCM\n");
	return 0;
}

static const struct of_device_id y2h_match[] = { { .compatible = "innioasis,y2-hires" }, {} };
MODULE_DEVICE_TABLE(of, y2h_match);
static struct platform_driver y2h_driver = {
	.probe = y2h_probe,
	.driver = { .name = "y2-hires", .of_match_table = y2h_match, .dev_groups = y2h_groups },
};
module_platform_driver(y2h_driver);
MODULE_DESCRIPTION("Innioasis Y2 24-bit stereo playback through GPIO-DMA");
MODULE_LICENSE("GPL");
