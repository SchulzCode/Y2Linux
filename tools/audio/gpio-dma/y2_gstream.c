// SPDX-License-Identifier: GPL-2.0
/*
 * y2_gstream: lab-only probe (never product code). Stage 2 of the GPIO-DMA route.
 *
 * The MT6582 generic DMA (AP_DMA G_DMA0 and G_DMA1) streams a software-built serial-audio waveform into GPIO_DOUT group 2
 * (0x10005420). With GPIO43 (BCLK), GPIO44 (LRCK) and GPIO46 (DATA) switched to GPIO mode the CS43131 receives what the
 * buffer holds: here 24-bit stereo I2S-style frames of 48 BCLK (50/50 LRCK), which the AFE (16 payload bits per slot,
 * 48 kHz frames at most) cannot send. Stage 1 (y2_gdma.c) measured the write side: 26 MHz / 6 = 4.333 M writes/s with the
 * TOPCKGEN bus DCM off (TOP_DCMCTL bit 0), 2.6 M/s with it on; one write = 3 ticks of the 13 MHz arch counter.
 * Two writes per BCLK (low, high) give 2.167 Mbit/s: enough for 48-bit frames at 44.1 kHz (2.117 Mbit/s).
 *
 * Rate: rmode 0 inserts extra "hold BCLK high" writes after the last bit of a frame so that 1323 frames take exactly
 * 130000 writes (26e6 / 6 / 44100 = 98.26 writes per frame, 96 + 2 or 3): LRCK = 44.1 kHz if the write rate is exact.
 * rmode 1: no extras, 96 writes per frame = 45.139 kHz.
 *
 * Continuity: each channel runs LEN1 from buffer A, jumps (WRAP_EN, JUMP_ADDR) to buffer B for LEN2, then stops
 * (2 x 256 KB = 262144 writes = 60.49 ms). A SCHED_FIFO kthread sleeps until shortly before the end, spins with IRQs off
 * until EN drops, starts the other pre-armed channel at once, then refills and re-arms the finished one. The pads hold
 * their last state for the restart gap (a stretched BCLK phase; the DAC counts edges).
 *
 * debugfs y2_gstream/{cmd,out,pcm}. pcm: write raw stereo S32_LE (24-bit audio in bits 31..8), appended; cmd:
 *   show | pcmclear | stat | filltest | gencheck | tgen 0|1 | padscan <reads>
 *        tgen 1: the table-driven generator (y2_gen.h) instead of the per-bit one; gencheck: both, every phase and rate policy, compared
 *   start <phase -8..8> <secs 1..300> <rmode 0|1> <src_start> <src_len> [pads 1|0]
 *        pads 0: the pads stay in their AFE modes (the DMA writes have no effect): machinery test only.
 *        [maxruns n] stop after n restarts (0 = time only); [rst 1|0] hard-reset a finished channel before re-arming
 *        (v2 without the reset hung the player within a second, all restarts "late").
 *        [busy 0|1] 1 = the kthread polls instead of sleeping (CPU never in WFI); [wcyc 4..12] expected 26 MHz
 *        cycles per write (5 measured with the CPU not polling); [dcm hex] TOP_DCMCTL value while streaming
 *        (default: original with bit 0 cleared; bit 1 = Cortex-A7 DCM in WFI).
 *        [norefill 0|1] 1 = fill the four buffers once and replay them (the source must be periodic over
 *        4 x buf_words); [buf_words] words per buffer (default 131072; 131040 = 1365 whole 96-word frames);
 *        [gap_us] deliberate extra pause at each handover (test of the DAC's reaction to a stretched frame).
 *        [xtra] rmode 1: extra BCLK-high hold writes per frame (96 + xtra writes per frame; 3.24 M writes/s: 5 -> 32.1 kHz).
 *        [hx] rmode 1: the last frame of every channel run has hx hold writes fewer (the CPU handover pause takes their
 *        place); needs 2 * buf_words to be a multiple of 96 + xtra.
 *        [norearm] test: one run of each channel only, no re-arm; [scan] pad samples around the first 8 handovers (stat);
 *        [wake_us] wake this long before the expected end of a run (default 700); [poll_us] > 0: poll EN every poll_us
 *        (udelay) instead of reading it back to back, and predict the next run from the length of the last one.
 *        [xq 0..15] rmode 1: further xq/16 hold writes per frame on average (fractional frame length).
 *        phase: data delayed by that many BCLK cells against LRCK (sign as written); the source loops over
 *        pcm[src_start, src_start + src_len).
 *   phase <n> | src <start> <len>   live, applied at the next frame
 *   stop
 * Safety: refuses unless G_DMA0/1 are idle and GPIO43/44/46 are in their AFE modes (4/4/3); only DOUT bits 11/12/14 change,
 * every other bit of the group stays at its value at start (GPIO39 is a GPIO output there); the read pointer is checked
 * against the channel's buffers at every restart; the end (or any error) puts the pad modes and directions back first,
 * then stops both channels, rewrites DOUT and the DCM register. CONFIG_MODULE_UNLOAD=n: stays resident until reboot.
 */
#include <clocksource/arm_arch_timer.h>
#include <linux/clk.h>
#include <linux/debugfs.h>
#include <linux/delay.h>
#include <linux/dma-mapping.h>
#include <linux/io.h>
#include <linux/kthread.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/sched.h>
#include <linux/slab.h>
#include <linux/uaccess.h>
#include <linux/utsname.h>
#include <linux/vmalloc.h>

#include "y2_gen.h"

#define KNOWN_KERNEL	"6.18.56-y2linux-1.0.0-beta.9.3.39"
#define APDMA_PHYS	0x11000000
#define G_RUNNING	0x008
#define G_SEC(c)	(0x020 + 4 * (c))
#define G_BASE(c)	(0x080 + 0x80 * (c))
#define G_FLAG		0x00
#define G_INTEN		0x04
#define G_EN		0x08
#define G_RST		0x0c
#define G_STOP		0x10
#define G_CON		0x18
#define G_SRC		0x1c
#define G_DST		0x20
#define G_LEN1		0x24
#define G_LEN2		0x28
#define G_JUMP		0x2c
#define G_CONNECT	0x34
#define G_AXI		0x38
#define CON_RUN		((1U << 24) | BIT(15) | BIT(3))	/* WSIZE 2 bytes, WRAP_EN (read side), WADDR_FIX_EN */
#define GPIO_PHYS	0x10005000
#define DIR2		0x020
#define DOUT2		0x420
#define DOUT2_PHYS	(GPIO_PHYS + DOUT2)
#define MODE9		0x680
#define MODE10		0x690
#define M9_MASK		((7U << 9) | (7U << 12))
#define M10_MASK	(7U << 3)
#define PAD_BITS	(BIT(11) | BIT(12) | BIT(14))
#define TOPCK_PHYS	0x10001000
#define TOP_DCMCTL	0x010
#define BUFSZ		(256 * 1024)
#define BUF_WORDS	buf_words	/* words used per buffer (<= BUFSZ / 2; a multiple of 96 = whole frames if wanted) */
#define RUN_TICKS	(2 * BUF_WORDS * wcyc / 2ULL)	/* 13 MHz ticks per channel run at wcyc 26 MHz cycles per write */
#define WAKE_EARLY_US	700
#define PCM_MAX		(44100 * 30)
#define OUT_MAX		16384

struct gen {
	u64 prev, cur, next;	/* 48-bit frames, bit 47 = first bit sent (L MSB) */
	int cell, sub, extra;
	u32 acc, k, fn;
	int phase;
};

static void __iomem *dma, *gpio, *topck;
static struct device *dev;
static struct clk *dma_clk;
static u16 *buf[4];
static dma_addr_t bdma[4];
static s32 *pcm;
static u32 pcm_frames;
static struct dentry *dir;
static DEFINE_MUTEX(lock);
static char *out;
static size_t out_len;
static struct task_struct *task;
static struct gen gen;
static u16 lut[8];	/* index: sclk | lrck << 1 | data << 2 */
static u32 orig_dout, orig_dir, orig_m9, orig_m10, orig_dcm;
static int rmode, use_pads;
static u32 secs;
static volatile int req_phase, req_src_set;
static volatile u32 req_src_start, req_src_len;
static u32 src_start, src_len;

/* statistics, written by the kthread only */
static u32 st_runs, st_late, st_guard, st_err;
static volatile int st_stage;
/* per-restart register log: at the wake-up (w) and 40 us after starting the next channel (s) */
struct rlog { u32 t_us, late, cur, w_en, w_src, w_l1, w_l2, w_flag, w_dst, s_en, s_src, s_l1, s_l2, s_dst; };
#define RLOG_N 32
static struct rlog rlog[RLOG_N];
static unsigned int nrlog, maxruns, rst_rearm, busy_wait, wcyc = 5, norefill, buf_words = BUFSZ / 2, gap_us, xtra, hx, bx, frames_run, norearm, scan, nsc, wake_us = 700, poll_us, xq;
static u32 xacc;
static struct y2g tg;	/* table-driven generator state (tgen 1) */
static struct y2g_tables tabs;
static unsigned int tgen;
static u64 st_fillc_sum, st_fillc_n, st_fillc_max;	/* ticks spent in fill() per refill (both buffers) */
static u32 runlog[256], nrun;
static u64 run_ticks, st_run_min = ~0ULL, st_run_max;
/* pad samples around the first handovers: 64 before and 64 after the EN write of the next channel; digit = BCLK | LRCK << 1 | DATA << 2 */
static u8 sc_v[8][128];
static s16 sc_dt[8][128];
static u8 sc_ring[64];
static u32 sc_rt[64];
static u32 dcm_run;
static u64 st_late_max, st_spin_max, st_spin_min = ~0ULL, st_fill_max, st_frames;
static const char *st_end = "not started";

static __printf(1, 2) void emit(const char *fmt, ...)
{
	va_list ap;

	if (out_len >= OUT_MAX - 1)
		return;
	va_start(ap, fmt);
	out_len += vscnprintf(out + out_len, OUT_MAX - out_len, fmt, ap);
	va_end(ap);
}

static u64 tk_ns(u64 t)
{
	return div_u64(t * 1000ULL, 13);
}

static u64 frame_at(u32 k)
{
	u32 i = src_start + (k % src_len);
	u64 l = ((u32)pcm[2 * i] >> 8) & 0xffffff, r = ((u32)pcm[2 * i + 1] >> 8) & 0xffffff;

	return (l << 24) | r;
}

static u64 pull_frame(void)
{
	if (req_src_set) {
		src_start = req_src_start;
		src_len = req_src_len;
		req_src_set = 0;
	}
	return frame_at(gen.k++);
}

static int calc_extra(void)
{
	int extra;

	if (rmode == 0) {
		gen.acc += 130000;
		extra = gen.acc / 1323 - 96;
		gen.acc %= 1323;
	} else {
		extra = xtra;
		xacc += xq;	/* fractional hold: xq/16 writes more per frame on average */
		if (xacc >= 16) {
			xacc -= 16;
			extra++;
		}
		/* the last frame of a channel run holds hx writes less: the CPU handover pause takes their place */
		if (frames_run > 1) {
			u32 f = ++gen.fn % frames_run;

			if (hx && f == frames_run - 1)
				extra = xtra - hx;
			if (bx && f == frames_run * 3 / 4)	/* test: one stretched frame in the middle of buffer B of every channel run */
				extra = xtra + bx;
		}
	}
	st_frames++;
	return extra;
}

static void next_frame(void)
{
	gen.prev = gen.cur;
	gen.cur = gen.next;
	gen.next = pull_frame();
	gen.phase = req_phase;
	gen.cell = 0;
	gen.sub = 0;
	gen.extra = calc_extra();
}

static void t_next(struct y2g *g, void *unused)
{
	y2g_rotate(g, pull_frame());
	g->phase = req_phase;
	g->extra = calc_extra();
}

static inline unsigned int data_bit(int c)
{
	int s = c - gen.phase;

	if (s < 0)
		return (gen.prev >> (47 - (48 + s))) & 1;
	if (s >= 48)
		return (gen.next >> (47 - (s - 48))) & 1;
	return (gen.cur >> (47 - s)) & 1;
}

static void fill(u16 *dst, unsigned int n)
{
	unsigned int i = 0;

	if (tgen) {
		while (i < n) {
			unsigned int c = min(n - i, 8192U);

			cond_resched();	/* PREEMPT_NONE kernel: let the watchdog and higher-priority work in */
			y2g_fill(&tg, dst + i, c, t_next, NULL);
			i += c;
		}
		return;
	}
	while (i < n) {
		if (!(i & 8191))
			cond_resched();	/* PREEMPT_NONE kernel: let the watchdog and higher-priority work in */
		if (gen.cell < 48) {
			unsigned int idx = gen.sub | ((gen.cell >= 24) << 1) | (data_bit(gen.cell) << 2);

			dst[i++] = lut[idx];
			if (gen.sub) {
				gen.sub = 0;
				gen.cell++;
			} else {
				gen.sub = 1;
			}
			continue;
		}
		if (gen.extra > 0) {	/* hold BCLK high after the last bit of the frame */
			dst[i++] = lut[1 | (1 << 1) | (data_bit(47) << 2)];
			gen.extra--;
			continue;
		}
		next_frame();
	}
}

static void bsync(int i)
{
	dma_sync_single_for_device(dev, bdma[i], 2 * BUF_WORDS, DMA_TO_DEVICE);
}

static void __iomem *ch(int c)
{
	return dma + G_BASE(c);
}

static void ch_stop(int c)
{
	writel(1, ch(c) + G_STOP);
	udelay(5);
	writel(0, ch(c) + G_STOP);
	writel(2, ch(c) + G_RST);
	writel(0, ch(c) + G_RST);
	writel(0, ch(c) + G_FLAG);
}

static int ch_arm(int c)
{
	void __iomem *g = ch(c);
	dma_addr_t a = bdma[2 * c], b = bdma[2 * c + 1];

	writel(0, g + G_FLAG);
	writel(0, g + G_INTEN);
	writel(0, g + G_CONNECT);
	writel(0, g + G_AXI);
	writel(a, g + G_SRC);
	writel(DOUT2_PHYS, g + G_DST);
	writel(2 * BUF_WORDS, g + G_LEN1);
	writel(2 * BUF_WORDS, g + G_LEN2);
	writel(b, g + G_JUMP);
	writel(CON_RUN, g + G_CON);
	if (readl(g + G_SRC) != (u32)a || readl(g + G_DST) != DOUT2_PHYS || readl(g + G_LEN1) != 2 * BUF_WORDS ||
	    readl(g + G_LEN2) != 2 * BUF_WORDS || readl(g + G_JUMP) != (u32)b || readl(g + G_CON) != CON_RUN)
		return -EIO;
	return 0;
}

static bool src_ok(int c, u32 s)
{
	u32 a = bdma[2 * c], b = bdma[2 * c + 1];

	return (s >= a && s <= a + BUFSZ) || (s >= b && s <= b + BUFSZ);
}

static void pads_to_gpio(void)
{
	writel(readl(gpio + DIR2) | PAD_BITS, gpio + DIR2);
	writel(M9_MASK, gpio + MODE9 + 8);	/* CLR: GPIO43 and GPIO44 mode 0 */
	writel(M10_MASK, gpio + MODE10 + 8);	/* CLR: GPIO46 mode 0 */
}

static void pads_back(void)
{
	writel(M9_MASK, gpio + MODE9 + 8);
	writel(orig_m9 & M9_MASK, gpio + MODE9 + 4);
	writel(M10_MASK, gpio + MODE10 + 8);
	writel(orig_m10 & M10_MASK, gpio + MODE10 + 4);
	writel((readl(gpio + DIR2) & ~PAD_BITS) | (orig_dir & PAD_BITS), gpio + DIR2);
}

static void finish(const char *why)
{
	st_stage = 3;
	if (use_pads)
		pads_back();
	ch_stop(0);
	ch_stop(1);
	writel((readl(gpio + DOUT2) & ~0xffffU) | (orig_dout & 0xffff), gpio + DOUT2);
	writel(orig_dcm, topck + TOP_DCMCTL);
	st_end = why;
	st_stage = 4;
}

static int streamer(void *unused)
{
	int cur = 0, nxt = 1, late_run = 0;
	unsigned int ring_n = 0;
	u64 t_start, t_end_limit, t0, t_en;
	unsigned long flags;

	sched_set_fifo(current);
	t0 = arch_timer_read_counter();
	t_end_limit = t0 + (u64)secs * 13000000ULL;
	writel(dcm_run, topck + TOP_DCMCTL);	/* bit 0 (bus DCM) off: 5-6 instead of 8-10 bus cycles per write */
	local_irq_save(flags);
	writel(1, ch(0) + G_EN);
	t_start = arch_timer_read_counter();
	run_ticks = RUN_TICKS;
	if (use_pads)
		pads_to_gpio();
	local_irq_restore(flags);
	st_stage = 1;
	while (!kthread_should_stop()) {
		u64 expect = t_start + run_ticks, now, ts, tf, te;
		s64 wait_ns;
		u32 s;
		bool late;

		now = arch_timer_read_counter();
		wait_ns = (s64)tk_ns(expect - now) - wake_us * 1000LL;
		if (busy_wait) {
			/* no WFI: poll EN every 20 us (CPU-local delay between polls), IRQs on */
			while ((readl(ch(cur) + G_EN) & 1) && arch_timer_read_counter() - t_start < 2 * run_ticks) {
				udelay(20);
				cond_resched();
			}
		} else if (expect > now && wait_ns > 0) {
			usleep_range(div_u64(wait_ns, 1000), div_u64(wait_ns, 1000) + 20);
		}
		local_irq_save(flags);
		ts = arch_timer_read_counter();
		late = !(readl(ch(cur) + G_EN) & 1);
		s = readl(ch(cur) + G_SRC);
		if (!src_ok(cur, s)) {
			local_irq_restore(flags);
			st_guard++;
			finish("guard: read pointer outside the channel buffers");
			goto out;
		}
		while (({
			u32 en_;

			if (scan && nsc < 8) {
				u32 raw = readl(gpio + 0x520);

				sc_ring[ring_n & 63] = ((raw >> 11) & 3) | (((raw >> 14) & 1) << 2);
				sc_rt[ring_n & 63] = arch_timer_read_counter();
				ring_n++;
			}
			en_ = readl(ch(cur) + G_EN) & 1;
			en_;
		})) {
			if (arch_timer_read_counter() - ts > 13 * 5000) {	/* 5 ms */
				local_irq_restore(flags);
				st_err++;
				finish("error: channel did not finish 5 ms after the wake-up");
				goto out;
			}
			if (poll_us)
				udelay(poll_us);	/* few bus reads: every CPU access takes a write slot from the stream */
		}
		te = arch_timer_read_counter();
		if (poll_us) {
			if (!late) {
				runlog[nrun++ & 255] = (u32)(te - t_start);
				run_ticks = te - t_start;	/* the next run takes as long as this one did (the rate drifts with bus load) */
				if (te - t_start < st_run_min)
					st_run_min = te - t_start;
				if (te - t_start > st_run_max)
					st_run_max = te - t_start;
			} else {
				/* it ended before the wake-up: the next wake-up comes earlier */
				run_ticks = ts - t_start - 13ULL * wake_us / 2;
			}
		}
		if (arch_timer_read_counter() >= t_end_limit) {
			local_irq_restore(flags);
			finish("time limit");
			goto out;
		}
		if (norearm && st_runs >= 1) {
			local_irq_restore(flags);
			finish("norearm: both channels ran once");
			goto out;
		}
		{
			struct rlog *r = nrlog < RLOG_N ? &rlog[nrlog] : NULL;

			if (r) {
				r->t_us = div_u64(tk_ns(ts - t0), 1000);
				r->late = late;
				r->cur = cur;
				r->w_en = readl(ch(cur) + G_EN);
				r->w_src = readl(ch(cur) + G_SRC) - (u32)bdma[2 * cur];
				r->w_l1 = readl(ch(cur) + G_LEN1);
				r->w_l2 = readl(ch(cur) + G_LEN2);
				r->w_flag = readl(ch(cur) + G_FLAG);
				r->w_dst = readl(ch(cur) + G_DST);
			}
			if (gap_us)
				udelay(gap_us);	/* deliberate pause at the handover (test) */
			t_en = arch_timer_read_counter();
			writel(1, ch(nxt) + G_EN);
			now = arch_timer_read_counter();
			if (scan && nsc < 8) {
				unsigned int k, j;

				for (k = 0; k < 64; k++) {
					u32 raw = readl(gpio + 0x520);

					sc_v[nsc][64 + k] = ((raw >> 11) & 3) | (((raw >> 14) & 1) << 2);
					sc_dt[nsc][64 + k] = (s16)(arch_timer_read_counter() - t_en);
				}
				for (k = 0; k < 64; k++) {
					j = (ring_n - 64 + k) & 63;
					sc_v[nsc][k] = ring_n >= 64 ? sc_ring[j] : 0;
					sc_dt[nsc][k] = (s16)(sc_rt[j] - t_en);
				}
				nsc++;
				ring_n = 0;
			}
			local_irq_restore(flags);
			if (r) {
				udelay(40);
				r->s_en = readl(ch(nxt) + G_EN);
				r->s_src = readl(ch(nxt) + G_SRC) - (u32)bdma[2 * nxt];
				r->s_l1 = readl(ch(nxt) + G_LEN1);
				r->s_l2 = readl(ch(nxt) + G_LEN2);
				r->s_dst = readl(ch(nxt) + G_DST);
				nrlog++;
			}
			udelay(10);
			if (readl(ch(nxt) + G_DST) != DOUT2_PHYS || readl(ch(cur) + G_DST) != DOUT2_PHYS) {
				st_guard++;
				finish("guard: a channel's destination moved off GPIO_DOUT2 (fixed-address write not honoured)");
				goto out;
			}
		}
		st_stage = 2;
		if (late) {
			st_late++;
			if (++late_run > 20) {
				st_err++;
				finish("error: 20 restarts in a row were late (refill slower than the stream)");
				goto out;
			}
			if (now - expect > st_late_max && now > expect)
				st_late_max = now - expect;
		} else {
			late_run = 0;
			if (now - ts > st_spin_max)
				st_spin_max = now - ts;
			if (now - ts < st_spin_min)
				st_spin_min = now - ts;
		}
		t_start = now;
		st_runs++;
		if (maxruns && st_runs >= maxruns) {
			finish("run limit");
			goto out;
		}
		if (norearm) {	/* test: leave the finished channel alone, so no CPU register writes happen during the next run */
			swap(cur, nxt);
			continue;
		}
		tf = arch_timer_read_counter();
		if (rst_rearm) {
			writel(2, ch(cur) + G_RST);	/* hard reset of the finished channel before re-arming it */
			writel(0, ch(cur) + G_RST);
		}
		writel(0, ch(cur) + G_FLAG);
		if (!norefill) {
			{
				u64 f0 = arch_timer_read_counter(), f1;

				fill(buf[2 * cur], BUF_WORDS);
				fill(buf[2 * cur + 1], BUF_WORDS);
				f1 = arch_timer_read_counter() - f0;
				st_fillc_sum += f1;
				st_fillc_n++;
				if (f1 > st_fillc_max)
					st_fillc_max = f1;
			}
			bsync(2 * cur);
			bsync(2 * cur + 1);
		}
		dma_wmb();
		if (ch_arm(cur)) {
			st_err++;
			finish("error: re-arm read-back mismatch");
			goto out;
		}
		if (arch_timer_read_counter() - tf > st_fill_max)
			st_fill_max = arch_timer_read_counter() - tf;
		swap(cur, nxt);
	}
	finish("stopped");
out:
	while (!kthread_should_stop())
		msleep(20);
	return 0;
}

static void show(void)
{
	u32 m9 = readl(gpio + MODE9), m10 = readl(gpio + MODE10);
	int c;

	for (c = 0; c < 2; c++)
		emit("G_DMA%d: en %08x con %08x src %08x len1 %08x len2 %08x jump %08x sec %08x\n", c,
		     readl(ch(c) + G_EN), readl(ch(c) + G_CON), readl(ch(c) + G_SRC), readl(ch(c) + G_LEN1),
		     readl(ch(c) + G_LEN2), readl(ch(c) + G_JUMP), readl(dma + G_SEC(c)));
	emit("AP_DMA running %08x; GPIO group 2 DIR %04x DOUT %04x; GPIO43 mode %u GPIO44 mode %u GPIO46 mode %u; TOP_DCMCTL %08x\n",
	     readl(dma + G_RUNNING), readl(gpio + DIR2) & 0xffff, readl(gpio + DOUT2) & 0xffff, (m9 >> 9) & 7,
	     (m9 >> 12) & 7, (m10 >> 3) & 7, readl(topck + TOP_DCMCTL));
	emit("pcm frames %u (max %u); buffers %pad %pad %pad %pad\n", pcm_frames, PCM_MAX, &bdma[0], &bdma[1], &bdma[2],
	     &bdma[3]);
}

static void stat(void)
{
	emit("state: %s; runs %u late %u (max %llu ns) guard %u err %u; spin min %llu max %llu ns; fill max %llu ns; frames %llu; phase %d src %u+%u\n",
	     task ? "running or finished" : "idle", st_runs, st_late, tk_ns(st_late_max), st_guard, st_err,
	     st_spin_min == ~0ULL ? 0ULL : tk_ns(st_spin_min), tk_ns(st_spin_max), tk_ns(st_fill_max), st_frames,
	     gen.phase, src_start, src_len);
	{
		u32 prem;
		u64 pct = st_fillc_n ? div_u64(st_fillc_sum * 10000, st_fillc_n * (u64)RUN_TICKS) : 0;	/* percent x 100 of one core */

		emit("generator: %s; refill (2 buffers = %u words) avg %llu us max %llu us over %llu refills = %llu.%02u%% of one core\n",
		     tgen ? "table" : "per-bit", 2 * BUF_WORDS, st_fillc_n ? div_u64(tk_ns(div64_u64(st_fillc_sum, st_fillc_n)), 1000) : 0ULL,
		     div_u64(tk_ns(st_fillc_max), 1000), st_fillc_n, div_u64_rem(pct, 100, &prem), prem);
	}
	{
		unsigned int i, n = nrun < 256 ? nrun : 256;

		emit("runlog (last %u, us):", n);
		for (i = 0; i < n && i < 120; i++)
			emit(" %u", (u32)div_u64(tk_ns(runlog[(nrun - n + i) & 255]), 1000));
		emit("\n");
	}
	emit("end: %s; stage %d; run length (unlate) min %llu max %llu ns\n", st_end, st_stage,
	     st_run_min == ~0ULL ? 0ULL : tk_ns(st_run_min), tk_ns(st_run_max));
	{
		unsigned int i, k;

		for (i = 0; i < nsc; i++) {
			emit("s%u dt(first pre %d, last pre %d, last post %d) 13MHz ticks: ", i, sc_dt[i][0], sc_dt[i][63], sc_dt[i][127]);
			for (k = 0; k < 128; k++)
				emit("%x%s", sc_v[i][k], k == 63 ? "|" : "");
			emit("\n");
		}
	}
	{
		unsigned int i;

		for (i = 0; i < nrlog && i < RLOG_N; i++)
			emit("r%02u t=%uus late=%u ch%u wake: en %x src+%x len1 %x len2 %x flag %x dst %08x | next 40us: en %x src+%x len1 %x len2 %x dst %08x\n",
			     i, rlog[i].t_us, rlog[i].late, rlog[i].cur, rlog[i].w_en, rlog[i].w_src, rlog[i].w_l1,
			     rlog[i].w_l2, rlog[i].w_flag, rlog[i].w_dst, rlog[i].s_en, rlog[i].s_src, rlog[i].s_l1,
			     rlog[i].s_l2, rlog[i].s_dst);
	}
}

static void do_start(const char *args)
{
	int phase, i;
	u32 m9, m10, base;

	if (task) {
		emit("refused: a stream was started already (stop it first)\n");
		return;
	}
	use_pads = 1;
	maxruns = 0;
	rst_rearm = 1;
	busy_wait = 0;
	wcyc = 5;
	dcm_run = 0x100;	/* marker: default = original with bit 0 cleared */
	norefill = 0;
	buf_words = BUFSZ / 2;
	gap_us = 0;
	xtra = 0;
	hx = 0;
	bx = 0;
	norearm = 0;
	scan = 0;
	nsc = 0;
	wake_us = 700;
	poll_us = 0;
	xq = 0;
	xacc = 0;
	if (sscanf(args, "%d %u %d %u %u %d %u %u %u %u %x %u %u %u %u %u %u %u %u %u %u %u", &phase, &secs, &rmode, &src_start, &src_len,
		   &use_pads, &maxruns, &rst_rearm, &busy_wait, &wcyc, &dcm_run, &norefill, &buf_words, &gap_us, &xtra, &hx, &bx, &norearm, &scan, &wake_us, &poll_us, &xq) < 5 || xq > 15 || wake_us > 5000 || poll_us > 100 || norearm > 1 || scan > 1 || bx > 400 ||
	    norefill > 1 || xtra > 200 || hx > xtra || ((hx || bx) && (rmode != 1 || (2 * buf_words) % (96 + xtra))) || gap_us > 2000 || buf_words < 4096 || buf_words > BUFSZ / 2 || rst_rearm > 1 || busy_wait > 1 ||
	    wcyc < 4 || wcyc > 12 || dcm_run > 0x100 ||
	    use_pads < 0 || use_pads > 1 || phase < -8 || phase > 8 ||
	    secs < 1 || secs > 300 || rmode < 0 || rmode > 1 || !src_len || src_start + src_len > pcm_frames) {
		emit("usage: start <phase -8..8> <secs 1..300> <rmode 0|1> <src_start> <src_len> (pcm frames %u)\n",
		     pcm_frames);
		return;
	}
	m9 = readl(gpio + MODE9);
	m10 = readl(gpio + MODE10);
	if (((m9 >> 9) & 7) != 4 || ((m9 >> 12) & 7) != 4 || ((m10 >> 3) & 7) != 3) {
		emit("refused: pads not in their AFE modes (GPIO43 %u GPIO44 %u GPIO46 %u)\n", (m9 >> 9) & 7, (m9 >> 12) & 7,
		     (m10 >> 3) & 7);
		return;
	}
	if ((readl(ch(0) + G_EN) & 1) || (readl(ch(1) + G_EN) & 1) || (readl(dma + G_RUNNING) & 3)) {
		emit("refused: G_DMA0/1 busy\n");
		return;
	}
	orig_m9 = m9;
	orig_m10 = m10;
	orig_dir = readl(gpio + DIR2);
	orig_dout = readl(gpio + DOUT2);
	orig_dcm = readl(topck + TOP_DCMCTL);
	if (dcm_run == 0x100)
		dcm_run = orig_dcm & ~1U;
	dcm_run &= 7;
	base = orig_dout & 0xffff & ~PAD_BITS;
	for (i = 0; i < 8; i++)
		lut[i] = base | ((i & 1) ? BIT(11) : 0) | ((i & 2) ? BIT(12) : 0) | ((i & 4) ? BIT(14) : 0);
	memset(&gen, 0, sizeof(gen));
	req_phase = phase;
	req_src_set = 0;
	gen.phase = phase;
	gen.cur = frame_at(0);
	gen.next = frame_at(1);
	gen.k = 2;
	gen.extra = rmode ? xtra : 2;
	y2g_tables_init(&tabs, lut);
	memset(&tg, 0, sizeof(tg));
	tg.t = &tabs;
	tg.phase = phase;
	tg.cur = gen.cur;
	tg.next = gen.next;
	tg.extra = gen.extra;
	frames_run = (hx || bx) ? 2 * buf_words / (96 + xtra) : 1;
	st_runs = st_late = st_guard = st_err = 0;
	st_late_max = st_spin_max = st_fill_max = st_frames = 0;
	st_fillc_sum = st_fillc_n = st_fillc_max = 0;
	st_spin_min = ~0ULL;
	st_run_min = ~0ULL;
	st_run_max = 0;
	nrun = 0;
	nrlog = 0;
	for (i = 0; i < 4; i++)
		fill(buf[i], BUF_WORDS);
	for (i = 0; i < 4; i++)
		bsync(i);
	dma_wmb();
	ch_stop(0);
	ch_stop(1);
	if (ch_arm(0) || ch_arm(1)) {
		emit("refused: DMA registers do not read back\n");
		ch_stop(0);
		ch_stop(1);
		return;
	}
	st_end = "running";
	task = kthread_run(streamer, NULL, "y2_gstream");
	if (IS_ERR(task)) {
		task = NULL;
		emit("kthread failed\n");
		return;
	}
	emit("started: phase %d secs %u rmode %d src %u+%u pads %d maxruns %u rst %u busy %u wcyc %u dcm_run %x norefill %u buf_words %u base %04x orig DIR %04x DOUT %04x DCM %08x\n",
	     phase, secs, rmode, src_start, src_len, use_pads, maxruns, rst_rearm, busy_wait, wcyc, dcm_run, norefill,
	     buf_words, base,
	     orig_dir & 0xffff, orig_dout & 0xffff, orig_dcm);
}

/* on-device check: the table generator must emit the same words as the per-bit one, for every phase and rate policy */
static void gencheck(void)
{
	static const struct { int rm; unsigned int xt, xqq; } pol[] = { { 1, 12, 0 }, { 1, 12, 4 }, { 1, 11, 15 }, { 0, 0, 0 } };
	unsigned int p, i, bad = 0, runs = 0;
	int ph, i2;
	u32 words = 4 * 1024 + 37;	/* odd length: also checks a frame split across two buffers */

	if (task || !pcm_frames) {
		emit("refused: running or no pcm\n");
		return;
	}
	for (i2 = 0; i2 < 8; i2++)
		lut[i2] = (0x0a35 & ~(BIT(11) | BIT(12) | BIT(14))) | ((i2 & 1) ? BIT(11) : 0) | ((i2 & 2) ? BIT(12) : 0) | ((i2 & 4) ? BIT(14) : 0);
	y2g_tables_init(&tabs, lut);
	src_start = 0;
	src_len = pcm_frames;
	req_src_set = 0;
	for (p = 0; p < ARRAY_SIZE(pol); p++)
		for (ph = -8; ph <= 8; ph++) {
			rmode = pol[p].rm;
			xtra = pol[p].xt;
			xq = pol[p].xqq;
			frames_run = 1;
			hx = bx = 0;
			req_phase = ph;
			for (i = 0; i < 2; i++) {	/* i = 0 per-bit into buf[0], i = 1 table into buf[1] */
				unsigned int k;

				xacc = 0;
				memset(&gen, 0, sizeof(gen));
				gen.phase = ph;
				gen.cur = frame_at(0);
				gen.next = frame_at(1);
				gen.k = 2;
				gen.extra = rmode ? xtra : 2;
				memset(&tg, 0, sizeof(tg));
				tg.t = &tabs;
				tg.phase = ph;
				tg.cur = gen.cur;
				tg.next = gen.next;
				tg.extra = gen.extra;
				tgen = i;
				for (k = 0; k < 3; k++)
					fill(buf[i] + k * words, words);
			}
			tgen = 0;
			runs++;
			if (memcmp(buf[0], buf[1], 3 * words * 2)) {
				bad++;
				emit("MISMATCH policy %u phase %d\n", p, ph);
			}
		}
	emit("gencheck: %u combinations (4 rate policies x 17 phases, %u words each, odd split), %u mismatches\n", runs, 3 * words, bad);
}

static void do_stop(void)
{
	if (!task) {
		emit("not running\n");
		return;
	}
	kthread_stop(task);
	task = NULL;
	stat();
	show();
}

#define SCAN_MAX	131072
static u16 *scan_buf;
static u32 *scan_t;

/*
 * padscan <reads>: read GPIO DIN group 2 back to back with IRQs off (one read about 0.4-0.6 us, it steals one AO-bus
 * slot from the DMA each), timestamp every 32nd read with the 13 MHz counter, then report the LRCK (GPIO44, bit 12)
 * half-periods: median, min, max, how many exceed 1.5 x median, and the BCLK/DATA bits' activity (aliased).
 */
static void do_padscan(unsigned int n)
{
	unsigned long flags;
	unsigned int i, edges = 0, longc = 0, prev_i = 0, bclk_t = 0, data_t = 0;
	u64 t0, t1;
	u32 *hp;
	unsigned int nhp = 0, j;
	u32 med, mn = ~0U, mx = 0, m100;
	u64 sum = 0;

	if (n < 1000 || n > SCAN_MAX) {
		emit("usage: padscan <1000..%u>\n", SCAN_MAX);
		return;
	}
	hp = kmalloc_array(4096, sizeof(*hp), GFP_KERNEL);
	if (!hp)
		return;
	local_irq_save(flags);
	t0 = arch_timer_read_counter();
	for (i = 0; i < n; i++) {
		scan_buf[i] = readl(gpio + 0x520);
		if (!(i & 31))
			scan_t[i >> 5] = (u32)(arch_timer_read_counter() - t0);
	}
	t1 = arch_timer_read_counter();
	local_irq_restore(flags);
	for (i = 1; i < n; i++) {
		if ((scan_buf[i] ^ scan_buf[i - 1]) & BIT(11))
			bclk_t++;
		if ((scan_buf[i] ^ scan_buf[i - 1]) & BIT(14))
			data_t++;
		if (!((scan_buf[i] ^ scan_buf[i - 1]) & BIT(12)))
			continue;
		if (edges++ && nhp < 4096)
			hp[nhp++] = i - prev_i;
		prev_i = i;
	}
	for (j = 0; j < nhp; j++) {
		sum += hp[j];
		mn = min(mn, hp[j]);
		mx = max(mx, hp[j]);
	}
	/* median by counting (half-periods are small integers of reads) */
	{
		unsigned int cnt[256] = { 0 }, acc = 0, v;

		for (j = 0; j < nhp; j++)
			cnt[min(hp[j], 255U)]++;
		for (v = 0, med = 0; v < 256; v++) {
			acc += cnt[v];
			if (acc * 2 >= nhp) {
				med = v;
				break;
			}
		}
	}
	for (j = 0; j < nhp; j++)
		if (hp[j] * 2 > med * 3)
			longc++;
	m100 = nhp ? (u32)div_u64(sum * 100, nhp) : 0;
	emit("padscan %u reads in %llu ns (%llu ns/read): LRCK edges %u, half-periods (reads) median %u min %u max %u mean %u.%02u, longer than 1.5x median: %u; BCLK toggles %u DATA toggles %u\n",
	     n, tk_ns(t1 - t0), div_u64(tk_ns(t1 - t0), n), edges, med, mn, mx, m100 / 100, m100 % 100, longc, bclk_t,
	     data_t);
	if (longc) {
		unsigned int shown = 0;

		emit("long half-periods (index: reads):");
		for (j = 0; j < nhp && shown < 24; j++)
			if (hp[j] * 2 > med * 3) {
				emit(" %u:%u", j, hp[j]);
				shown++;
			}
		emit("\n");
	}
	kfree(hp);
}

/*
 * progscan <interval_us> <samples>: every interval (udelay, IRQs on, only these reads touch the bus) read EN, LEN1 and
 * LEN2 of both channels with the 13 MHz counter; then per channel run phase report the byte rate: LEN1 phase
 * (buffer A) and LEN2 phase (buffer B), as writes/s, from the first and last sample inside each phase.
 */
static void do_progscan(unsigned int us, unsigned int n)
{
	struct ps { u32 t, en0, l10, l20, en1, l11, l21; } *v;
	unsigned int i, c;
	u64 t0;

	if (us < 20 || us > 5000 || n < 10 || n > 4000) {
		emit("usage: progscan <20..5000 us> <10..4000>\n");
		return;
	}
	v = vmalloc(n * sizeof(*v));
	if (!v)
		return;
	t0 = arch_timer_read_counter();
	for (i = 0; i < n; i++) {
		v[i].t = (u32)(arch_timer_read_counter() - t0);
		v[i].en0 = readl(ch(0) + G_EN) & 1;
		v[i].l10 = readl(ch(0) + G_LEN1);
		v[i].l20 = readl(ch(0) + G_LEN2);
		v[i].en1 = readl(ch(1) + G_EN) & 1;
		v[i].l11 = readl(ch(1) + G_LEN1);
		v[i].l21 = readl(ch(1) + G_LEN2);
		udelay(us);
		cond_resched();	/* PREEMPT_NONE: let the FIFO streamer thread do its restarts */
	}
	for (c = 0; c < 2; c++) {
		/* walk the samples; a phase is a maximal stretch where the channel runs and the same LEN register counts */
		unsigned int a = 0, shown = 0;

		while (a < n && shown < 6) {
			u32 en = c ? v[a].en1 : v[a].en0, l1 = c ? v[a].l11 : v[a].l10, l2 = c ? v[a].l21 : v[a].l20;
			unsigned int b = a, ph;
			u32 lb1, lb2;

			if (!en) {
				a++;
				continue;
			}
			ph = l1 ? 1 : 2;
			while (b + 1 < n) {
				u32 e2 = c ? v[b + 1].en1 : v[b + 1].en0;
				u32 m1 = c ? v[b + 1].l11 : v[b + 1].l10;

				if (!e2 || (ph == 1 && !m1) || (ph == 2 && m1))
					break;
				b++;
			}
			lb1 = c ? v[b].l11 : v[b].l10;
			lb2 = c ? v[b].l21 : v[b].l20;
			if (b > a + 2) {
				u32 dbytes = ph == 1 ? l1 - lb1 : l2 - lb2;
				u64 dt = tk_ns(v[b].t - v[a].t);

				emit("ch%u LEN%u phase: t %llu..%llu us, %u bytes in %llu us = %llu writes/s\n", c, ph,
				     div_u64(tk_ns(v[a].t), 1000), div_u64(tk_ns(v[b].t), 1000), dbytes, div_u64(dt, 1000),
				     dt ? div64_u64((u64)dbytes / 2 * 1000000000ULL, dt) : 0);
				shown++;
			}
			a = b + 1;
		}
	}
	vfree(v);
}

static ssize_t cmd_write(struct file *f, const char __user *ubuf, size_t n, loff_t *pos)
{
	char line[96];
	int a;
	unsigned int b, c;

	if (n >= sizeof(line))
		return -EINVAL;
	if (copy_from_user(line, ubuf, n))
		return -EFAULT;
	line[n] = 0;
	mutex_lock(&lock);
	out_len = 0;
	out[0] = 0;
	if (strcmp(utsname()->release, KNOWN_KERNEL))
		emit("refused: kernel %s\n", utsname()->release);
	else if (!strncmp(line, "show", 4))
		show();
	else if (!strncmp(line, "stat", 4))
		stat();
	else if (!strncmp(line, "gencheck", 8))
		gencheck();
	else if (sscanf(line, "tgen %u", &b) == 1 && b <= 1 && !task) {
		tgen = b;
		emit("generator -> %s\n", b ? "table" : "per-bit");
	} else if (!strncmp(line, "pcmclear", 8))
		pcm_frames = task ? pcm_frames : 0;
	else if (!strncmp(line, "start ", 6))
		do_start(line + 6);
	else if (!strncmp(line, "filltest", 8)) {
		u64 t;

		if (task || !pcm_frames) {
			emit("refused: running or no pcm\n");
		} else {
			memset(&gen, 0, sizeof(gen));
			src_start = 0;
			src_len = pcm_frames;
			gen.cur = frame_at(0);
			gen.next = frame_at(1);
			gen.k = 2;
			y2g_tables_init(&tabs, lut);
			memset(&tg, 0, sizeof(tg));
			tg.t = &tabs;
			tg.cur = gen.cur;
			tg.next = gen.next;
			t = arch_timer_read_counter();
			fill(buf[0], BUF_WORDS);
			fill(buf[1], BUF_WORDS);
			emit("fill of 2 x %u words took %llu ns (a run lasts 60494769 ns)\n", BUF_WORDS,
			     tk_ns(arch_timer_read_counter() - t));
		}
	} else if (!strncmp(line, "stop", 4))
		do_stop();
	else if (sscanf(line, "padscan %u", &b) == 1)
		do_padscan(b);
	else if (sscanf(line, "progscan %u %u", &b, &c) == 2)
		do_progscan(b, c);
	else if (sscanf(line, "phase %d", &a) == 1 && a >= -8 && a <= 8) {
		req_phase = a;
		emit("phase -> %d\n", a);
	} else if (sscanf(line, "src %u %u", &b, &c) == 2 && c && b + c <= pcm_frames) {
		req_src_start = b;
		req_src_len = c;
		req_src_set = 1;
		emit("src -> %u+%u\n", b, c);
	} else
		emit("bad command\n");
	mutex_unlock(&lock);
	return n;
}

static ssize_t pcm_write(struct file *f, const char __user *ubuf, size_t n, loff_t *pos)
{
	size_t have = (size_t)pcm_frames * 8, room = (size_t)PCM_MAX * 8 - have;
	ssize_t r;

	mutex_lock(&lock);
	if (task) {
		r = -EBUSY;
		goto out;
	}
	if (n > room)
		n = room;
	n &= ~7UL;
	if (!n) {
		r = -ENOSPC;
		goto out;
	}
	if (copy_from_user((u8 *)pcm + have, ubuf, n)) {
		r = -EFAULT;
		goto out;
	}
	pcm_frames += n / 8;
	r = n;
out:
	mutex_unlock(&lock);
	return r;
}

static ssize_t out_read(struct file *f, char __user *ubuf, size_t n, loff_t *pos)
{
	ssize_t r;

	mutex_lock(&lock);
	r = simple_read_from_buffer(ubuf, n, pos, out, out_len);
	mutex_unlock(&lock);
	return r;
}

static const struct file_operations cmd_fops = { .owner = THIS_MODULE, .write = cmd_write };
static const struct file_operations out_fops = { .owner = THIS_MODULE, .read = out_read };
static const struct file_operations pcm_fops = { .owner = THIS_MODULE, .write = pcm_write };

static int __init m_init(void)
{
	struct device_node *np;
	int i, ret;

	np = of_find_node_by_path("/i2c@11007000");
	if (!np)
		return -ENODEV;
	dma_clk = of_clk_get_by_name(np, "dma");
	of_node_put(np);
	if (IS_ERR(dma_clk))
		return PTR_ERR(dma_clk);
	ret = clk_prepare_enable(dma_clk);
	if (ret)
		return ret;
	dev = bus_find_device_by_name(&platform_bus_type, NULL, "11220000.audio-controller");
	if (!dev)
		return -ENODEV;
	for (i = 0; i < 4; i++) {
		/* cached pages + streaming mapping: the generator writes cache lines, not one uncached half-word at a time
		 * (uncached DRAM writes by the CPU slowed the DMA's source reads and made the stream noisy) */
		buf[i] = (u16 *)__get_free_pages(GFP_KERNEL | __GFP_ZERO, get_order(BUFSZ));
		if (!buf[i])
			return -ENOMEM;
		bdma[i] = dma_map_single(dev, buf[i], BUFSZ, DMA_TO_DEVICE);
		if (dma_mapping_error(dev, bdma[i]) || (bdma[i] & 7))
			return -ENOMEM;
	}
	dma = ioremap(APDMA_PHYS, 0x200);
	gpio = ioremap(GPIO_PHYS, 0x800);
	topck = ioremap(TOPCK_PHYS, 0x100);
	out = kzalloc(OUT_MAX, GFP_KERNEL);
	pcm = vmalloc((size_t)PCM_MAX * 8);
	scan_buf = vmalloc(SCAN_MAX * sizeof(*scan_buf));
	scan_t = vmalloc(SCAN_MAX / 32 * sizeof(*scan_t) + 4);
	if (!scan_buf || !scan_t)
		return -ENOMEM;
	if (!dma || !gpio || !topck || !out || !pcm)
		return -ENOMEM;
	dir = debugfs_create_dir(KBUILD_MODNAME, NULL);
	debugfs_create_file("cmd", 0200, dir, NULL, &cmd_fops);
	debugfs_create_file("out", 0400, dir, NULL, &out_fops);
	debugfs_create_file("pcm", 0200, dir, NULL, &pcm_fops);
	return 0;
}
module_init(m_init);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("lab: GPIO-DMA serial-audio stream (24-bit stereo, 48 BCLK frames) on the CS43131 pads");
