// SPDX-License-Identifier: GPL-2.0
/*
 * y2_gdma: lab-only probe (never product code). Question: can the MT6582 generic DMA (AP_DMA G_DMA0, 0x11000080) act as
 * a hardware-paced bit-banger on the DAC's pads (GPIO43 BCLK, GPIO44 LRCK, GPIO46 DATA, all in GPIO_DOUT group 2 at
 * 0x10005420), i.e. a serial-audio transmitter that is not limited to the AFE's 16 bits x 48 kHz?
 *
 * Stage 1 (this file, "run"): silent. The DMA writes the DOUT group-2 register with fixed destination address
 * (WADDR_FIX_EN), toggling only bit 11 (GPIO43) while GPIO43 is NOT in GPIO mode, so the pad never changes. Every other
 * bit is the register's current value (GPIO39 is a GPIO output in this group and stays as it is). Measures: write rate
 * per SLOW_CNT, regularity of progress (LEN1 sampled against the 13 MHz arch counter), whether LEN1 can be topped up while
 * the channel runs (continuous streaming), and whether WRAP_EN makes the read pointer cycle a ring.
 *
 * debugfs y2_gdma/{cmd,out}:
 *   show
 *   run <slow|-1> <len> <ws 2|4> [burst 0..7] [wrap 0|1] [jump_off] [len2] [rearm 0|1]
 *       slow -1 = SLOW_EN off; len = LEN1 bytes; wrap sets WRAP_EN (read side), JUMP_ADDR = buf + jump_off, LEN2 = len2.
 *       (Writing LEN1 while running was tried once and made the channel run past its buffer: not offered.)
 *       Guard: if the read pointer leaves the buffer the channel is hard-reset at once.
 *   dump [n]   decimated (t_ns, bytes_done, src offset) of the last run
 *   peek <phys> [n]   read-only, 0x10000000..0x10003fff (topckgen, infracfg, pericfg)
 *   poke <phys> <v>   only the bus DCM registers in poke_ok[]; first original kept; unpoke restores all
 * CONFIG_MODULE_UNLOAD=n on the player: stays resident until reboot.
 */
#include <clocksource/arm_arch_timer.h>
#include <linux/clk.h>
#include <linux/debugfs.h>
#include <linux/delay.h>
#include <linux/dma-mapping.h>
#include <linux/math.h>
#include <linux/io.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/slab.h>
#include <linux/uaccess.h>
#include <linux/utsname.h>
#include <linux/vmalloc.h>

#define KNOWN_KERNEL	"6.18.56-y2linux-1.0.0-beta.9.3.39"
#define APDMA_PHYS	0x11000000
#define G_RUNNING	0x008
#define G0_SEC		0x020
#define G0		0x080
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
#define G_INTBUF	0x30
#define G_CONNECT	0x34
#define G_AXI		0x38
#define G_DBG		0x50
#define CON_WRAP_SEL	BIT(20)
#define CON_WRAP_EN	BIT(15)
#define CON_WFIX	BIT(3)
#define CON_SLOW_EN	BIT(2)
#define GPIO_PHYS	0x10005000
#define DIR2		0x020
#define DOUT2		0x420
#define DOUT2_PHYS	(GPIO_PHYS + DOUT2)
#define MODE9		0x680
#define MODE10		0x690
#define BUF_MAX		(256 * 1024)
#define OUT_MAX		16384
#define SMP_MAX		200000
#define RUN_NS_MAX	400000000ULL

struct smp { u32 t; u32 done; u32 src; u32 len2; };

static void __iomem *dma, *gpio, *infra_ao;	/* infra_ao: 0x10000000..0x10003fff (topckgen, infracfg, pericfg) */
/* DCM registers poke may change; originals kept for unpoke */
static const u32 poke_ok[] = { 0x10000004, 0x10001010, 0x10001014, 0x10001050, 0x10001054, 0x10001058, 0x10003050,
			       0x10003054, 0x10003058 };
static u32 poke_orig[ARRAY_SIZE(poke_ok)];
static bool poke_saved[ARRAY_SIZE(poke_ok)];
static struct device *dev;
static struct clk *dma_clk;
static void *buf;
static dma_addr_t buf_dma;
static size_t buf_len;
static struct dentry *dir;
static DEFINE_MUTEX(lock);
static char *out;
static size_t out_len;
static struct smp *smp;
static unsigned int nsmp;

static __printf(1, 2) void emit(const char *fmt, ...)
{
	va_list ap;

	if (out_len >= OUT_MAX - 1)
		return;
	va_start(ap, fmt);
	out_len += vscnprintf(out + out_len, OUT_MAX - out_len, fmt, ap);
	va_end(ap);
}

static u64 ticks_ns(u64 t)
{
	return div_u64(t * 1000ULL, 13);	/* 13 MHz arch counter */
}

static void show(void)
{
	void __iomem *g = dma + G0;
	u32 m9 = readl(gpio + MODE9), m10 = readl(gpio + MODE10);

	emit("G_DMA0: flag %08x inten %08x en %08x con %08x src %08x dst %08x len1 %08x len2 %08x jump %08x intbuf %08x connect %08x axi %08x dbg %08x\n",
	     readl(g + G_FLAG), readl(g + G_INTEN), readl(g + G_EN), readl(g + G_CON), readl(g + G_SRC), readl(g + G_DST),
	     readl(g + G_LEN1), readl(g + G_LEN2), readl(g + G_JUMP), readl(g + G_INTBUF), readl(g + G_CONNECT),
	     readl(g + G_AXI), readl(g + G_DBG));
	emit("AP_DMA running %08x gdma0_sec %08x; dma clk %lu Hz\n", readl(dma + G_RUNNING), readl(dma + G0_SEC),
	     clk_get_rate(dma_clk));
	emit("GPIO group 2: DIR %04x DOUT %04x; GPIO43 mode %u GPIO44 mode %u GPIO46 mode %u\n", readl(gpio + DIR2) & 0xffff,
	     readl(gpio + DOUT2) & 0xffff, (m9 >> 9) & 7, (m9 >> 12) & 7, (m10 >> 3) & 7);
	emit("buffer %zu bytes at dma %pad\n", buf_len, &buf_dma);
}

static bool g0_idle(void)
{
	return !(readl(dma + G0 + G_EN) & 1);
}

static void g0_reset(void)
{
	writel(1, dma + G0 + G_STOP);
	udelay(5);
	writel(0, dma + G0 + G_STOP);
	writel(2, dma + G0 + G_RST);	/* hard reset: set then clear */
	writel(0, dma + G0 + G_RST);
	writel(0, dma + G0 + G_FLAG);
}

static void do_run(const char *args)
{
	int slow = -1;
	unsigned int len = 0, ws = 2, burst = 0, wrap = 0, jump = 0, len2 = 0, rearm = 0, rearmed = 0, i, words, wsz;
	void __iomem *g = dma + G0;
	u32 base, m9, con, len0, l, l2, src, topped = 0, skipped = 0;
	u64 t0, ta, tb, tend = 0, deadline;
	u16 *p16 = buf;
	u32 *p32 = buf;

	if (sscanf(args, "%d %u %u %u %u %u %u %u", &slow, &len, &ws, &burst, &wrap, &jump, &len2, &rearm) < 3 ||
	    slow > 1023 || rearm > 1 ||
	    (ws != 2 && ws != 4) || burst > 7 || wrap > 1 || len < 64 || len > buf_len || len % ws || jump % 8 ||
	    len2 % ws || jump + len > buf_len || jump + len2 > buf_len) {
		emit("usage: run <slow -1..1023> <len 64..%zu> <ws 2|4> [burst] [wrap 0|1] [jump_off] [len2]\n", buf_len);
		return;
	}
	m9 = readl(gpio + MODE9);
	if (((m9 >> 9) & 7) == 0) {
		emit("refused: GPIO43 is in GPIO mode, the writes would reach the pad\n");
		return;
	}
	if (!g0_idle()) {
		emit("refused: G_DMA0 busy (en %08x)\n", readl(g + G_EN));
		return;
	}
	base = readl(gpio + DOUT2) & 0xffff;
	/* the whole buffer holds the safe pattern, so a read past the expected range still only toggles bit 11 */
	wsz = ws;
	words = buf_len / wsz;
	for (i = 0; i < words; i++) {
		u32 v = (i & 1) ? (base ^ BIT(11)) : base;

		if (wsz == 2)
			p16[i] = v;
		else
			p32[i] = v;
	}
	/* last word of the run and of the ring = base, so the register ends unchanged */
	if (wsz == 2) {
		p16[len / 2 - 1] = base;
		p16[words - 1] = base;
	} else {
		p32[len / 4 - 1] = base;
		p32[words - 1] = base;
	}
	if (len2) {
		if (wsz == 2)
			p16[(jump + len2) / 2 - 1] = base;
		else
			p32[(jump + len2) / 4 - 1] = base;
	}
	dma_wmb();
	g0_reset();
	con = ((ws == 4 ? 2U : 1U) << 24) | (burst << 16) | CON_WFIX;
	if (slow >= 0)
		con |= CON_SLOW_EN | ((u32)slow << 5);
	if (wrap)
		con |= CON_WRAP_EN;	/* WRAP_SEL = 0: read pointer */
	writel(0, g + G_INTEN);
	writel(0, g + G_CONNECT);
	writel(0, g + G_AXI);
	writel(buf_dma, g + G_SRC);
	writel(DOUT2_PHYS, g + G_DST);
	writel(len, g + G_LEN1);
	writel(len2, g + G_LEN2);
	writel(wrap ? buf_dma + jump : 0, g + G_JUMP);
	writel(con, g + G_CON);
	emit("run: base DOUT %04x con %08x src %pad dst %08x len %u len2 %u jump %08x wrap %u slow %d ws %u burst %u\n", base,
	     readl(g + G_CON), &buf_dma, readl(g + G_DST), len, readl(g + G_LEN2), readl(g + G_JUMP), wrap, slow, ws, burst);
	if (readl(g + G_DST) != DOUT2_PHYS || readl(g + G_SRC) != (u32)buf_dma || readl(g + G_LEN1) != len ||
	    readl(g + G_CON) != con) {
		emit("refused: programmed registers do not read back (dst %08x src %08x len1 %08x con %08x)\n",
		     readl(g + G_DST), readl(g + G_SRC), readl(g + G_LEN1), readl(g + G_CON));
		return;
	}
	len0 = len;
	nsmp = 0;
	t0 = arch_timer_read_counter();
	writel(1, g + G_EN);
	deadline = t0 + div_u64(RUN_NS_MAX * 13, 1000);
	for (;;) {
		ta = arch_timer_read_counter();
		l = readl(g + G_LEN1);
		src = readl(g + G_SRC);
		l2 = readl(g + G_LEN2);
		tb = arch_timer_read_counter();
		if (src < (u32)buf_dma || src > (u32)buf_dma + buf_len) {
			g0_reset();
			emit("GUARD: read pointer %08x left the buffer at t=%llu ns; channel reset\n", src, ticks_ns(tb - t0));
			break;
		}
		if (tb - ta > 26) {	/* > 2 us between the two counter reads: interrupted, sample unusable */
			skipped++;
		} else if (nsmp < SMP_MAX) {
			smp[nsmp].t = (u32)(ta - t0);
			smp[nsmp].done = len0 + topped - l;
			smp[nsmp].src = src - buf_dma;
			smp[nsmp].len2 = l2;
			nsmp++;
		}
		/* second half running and LEN1 spent: arm the first half again (LEN1, JUMP back to the buffer start) */
		if (rearm && !rearmed && !l && l2 && src >= (u32)buf_dma + jump) {
			writel(len, g + G_LEN1);
			writel(buf_dma, g + G_JUMP);
			rearmed = 1;
			emit("rearm at t=%llu ns (len2 left %u): LEN1 %08x JUMP %08x\n", ticks_ns(arch_timer_read_counter() - t0),
			     l2, readl(g + G_LEN1), readl(g + G_JUMP));
		}
		if (g0_idle()) {
			tend = arch_timer_read_counter();
			break;
		}
		if (tb > deadline) {
			emit("timeout: stopping\n");
			break;
		}
	}
	if (!g0_idle())
		g0_reset();
	emit("end: t=%llu ns en %u flag %u len1 %u src_off %u intbuf %u dbg %08x DOUT %04x (base %04x) samples %u skipped %u\n",
	     tend ? ticks_ns(tend - t0) : 0ULL, readl(g + G_EN) & 1, readl(g + G_FLAG) & 1, readl(g + G_LEN1),
	     readl(g + G_SRC) - (u32)buf_dma, readl(g + G_INTBUF), readl(g + G_DBG), readl(gpio + DOUT2) & 0xffff, base,
	     nsmp, skipped);
	if ((readl(gpio + DOUT2) & 0xffff) != base) {
		writel(base, gpio + DOUT2);
		emit("DOUT rewritten to base: %04x\n", readl(gpio + DOUT2) & 0xffff);
	}
	writel(0, g + G_FLAG);
	if (tend && nsmp > 100) {
		/* line through the samples at 10% and 90% of the total; residual of every sample in between, in ns */
		u32 total = len0 + topped, lo = total / 10, hi = total - total / 10, step_max = 0;
		unsigned int i1 = nsmp, i2 = 0, n = 0;
		s64 x1, y1, slope_e6, maxr = 0, ssr = 0;

		for (i = 0; i < nsmp; i++) {
			if (i1 == nsmp && smp[i].done >= lo)
				i1 = i;
			if (smp[i].done <= hi)
				i2 = i;
		}
		if (i1 < i2 && smp[i2].t > smp[i1].t) {
			x1 = ticks_ns(smp[i1].t);
			y1 = smp[i1].done;
			slope_e6 = div64_s64(((s64)smp[i2].done - y1) * 1000000LL, (s64)ticks_ns(smp[i2].t) - x1);
			for (i = i1; slope_e6 > 0 && i <= i2; i++) {
				s64 r = div64_s64(((s64)smp[i].done - y1) * 1000000LL, slope_e6) - ((s64)ticks_ns(smp[i].t) - x1);

				if (abs(r) > maxr)
					maxr = abs(r);
				ssr += r * r;
				n++;
				if (i > i1 && smp[i].done - smp[i - 1].done > step_max)
					step_max = smp[i].done - smp[i - 1].done;
			}
			if (slope_e6 > 0 && n)
				emit("fit: %u samples, rate %lld writes/s (%lld ps per write), residual max %lld ns rms %lu ns, largest LEN1 step %u bytes\n",
				     n, div64_s64(slope_e6 * 1000, ws), div64_s64((s64)ws * 1000000000LL, slope_e6), maxr,
				     int_sqrt((unsigned long)div64_s64(ssr, n)), step_max);
		}
		emit("overall: %u writes in %llu ns = %llu writes/s\n", total / ws, ticks_ns(tend - t0),
		     div64_u64((u64)(total / ws) * 1000000000ULL, ticks_ns(tend - t0) ? ticks_ns(tend - t0) : 1));
	}
}

static void do_peek(u32 a, unsigned int n)
{
	unsigned int i;

	if (a < 0x10000000 || a + 4 * n > 0x10004000 || (a & 3) || n < 1 || n > 64) {
		emit("usage: peek <0x10000000..0x10003ffc> [n <= 64]\n");
		return;
	}
	for (i = 0; i < n; i++)
		emit("%08x %08x\n", a + 4 * i, readl(infra_ao + (a - 0x10000000) + 4 * i));
}

static void do_poke(u32 a, u32 v)
{
	unsigned int i;

	for (i = 0; i < ARRAY_SIZE(poke_ok); i++)
		if (poke_ok[i] == a)
			break;
	if (i == ARRAY_SIZE(poke_ok)) {
		emit("refused: %08x is not a DCM register on the list\n", a);
		return;
	}
	if (!poke_saved[i]) {
		poke_orig[i] = readl(infra_ao + (a - 0x10000000));
		poke_saved[i] = true;
	}
	writel(v, infra_ao + (a - 0x10000000));
	emit("%08x: %08x (orig %08x)\n", a, readl(infra_ao + (a - 0x10000000)), poke_orig[i]);
}

static void do_unpoke(void)
{
	unsigned int i;

	for (i = 0; i < ARRAY_SIZE(poke_ok); i++) {
		if (!poke_saved[i])
			continue;
		writel(poke_orig[i], infra_ao + (poke_ok[i] - 0x10000000));
		emit("%08x restored %08x (orig %08x)\n", poke_ok[i], readl(infra_ao + (poke_ok[i] - 0x10000000)),
		     poke_orig[i]);
		poke_saved[i] = false;
	}
}

/*
 * aoprobe <dcm_off 0|1> <len> <delay_us> <target>: one DMA run of <len> bytes (2-byte writes, unpaced, bit 11 toggles
 * with GPIO43 not in GPIO mode) and, <delay_us> after EN, ONE timed CPU read of the target with IRQs off:
 * 0 GPIO DOUT2 (0x10005420), 1 TOPCKGEN CLK_CFG_0 (0x10000040), 2 PERICFG PDN0_STA (0x10003018), 3 G_DMA0 LEN1 (peri APB).
 * Question: does a CPU access to the always-on bus wait for the DMA, interleave, or never complete?
 */
static void do_aoprobe(const char *args)
{
	unsigned int dcm_off, len, delay_us, target, i;
	void __iomem *g = dma + G0, *t;
	u32 base, dcm0 = 0, v, con, lrem;
	u64 t0, t1, t2, t3 = 0;
	unsigned long flags;
	u16 *p16 = buf;

	if (sscanf(args, "%u %u %u %u", &dcm_off, &len, &delay_us, &target) != 4 || dcm_off > 1 || len < 64 ||
	    len > 65536 || len % 2 || delay_us > 2000 || target > 3) {
		emit("usage: aoprobe <dcm_off 0|1> <len 64..65536> <delay_us 0..2000> <target 0..3>\n");
		return;
	}
	if (((readl(gpio + MODE9) >> 9) & 7) == 0 || !g0_idle()) {
		emit("refused: GPIO43 in GPIO mode or G_DMA0 busy\n");
		return;
	}
	t = target == 0 ? gpio + DOUT2 : target == 1 ? infra_ao + 0x40 : target == 2 ? infra_ao + 0x3018 : g + G_LEN1;
	base = readl(gpio + DOUT2) & 0xffff;
	for (i = 0; i < buf_len / 2; i++)
		p16[i] = (i & 1) ? (base ^ BIT(11)) : base;
	p16[len / 2 - 1] = base;
	dma_wmb();
	g0_reset();
	con = (1U << 24) | CON_WFIX;
	writel(0, g + G_INTEN);
	writel(0, g + G_CONNECT);
	writel(0, g + G_AXI);
	writel(buf_dma, g + G_SRC);
	writel(DOUT2_PHYS, g + G_DST);
	writel(len, g + G_LEN1);
	writel(0, g + G_LEN2);
	writel(0, g + G_JUMP);
	writel(con, g + G_CON);
	if (readl(g + G_DST) != DOUT2_PHYS || readl(g + G_SRC) != (u32)buf_dma || readl(g + G_LEN1) != len ||
	    readl(g + G_CON) != con) {
		emit("refused: registers do not read back\n");
		return;
	}
	if (dcm_off) {
		dcm0 = readl(infra_ao + 0x1010);
		writel(dcm0 & ~1U, infra_ao + 0x1010);
	}
	local_irq_save(flags);
	t0 = arch_timer_read_counter();
	writel(1, g + G_EN);
	while (arch_timer_read_counter() - t0 < (u64)delay_us * 13)
		;
	lrem = readl(g + G_LEN1);
	t1 = arch_timer_read_counter();
	v = readl(t);
	t2 = arch_timer_read_counter();
	while (arch_timer_read_counter() - t0 < 13 * 50000) {	/* 50 ms */
		if (g0_idle()) {
			t3 = arch_timer_read_counter();
			break;
		}
	}
	local_irq_restore(flags);
	if (dcm_off)
		writel(dcm0, infra_ao + 0x1010);
	if (!g0_idle())
		g0_reset();
	writel(0, g + G_FLAG);
	if ((readl(gpio + DOUT2) & 0xffff) != base)
		writel(base, gpio + DOUT2);
	emit("aoprobe dcm_off %u len %u delay %u us target %u: LEN1 left before the read %u; read %08x took %llu ns (issued at %llu ns); run ended at %llu ns; DCM %08x\n",
	     dcm_off, len, delay_us, target, lrem, v, ticks_ns(t2 - t1), ticks_ns(t1 - t0), t3 ? ticks_ns(t3 - t0) : 0ULL,
	     readl(infra_ao + 0x1010));
}

/*
 * tiny <ch 0|1> <bytes 2..8> <reset 0|1> <prewrap 0|1>: diagnose the fixed-destination write on a channel.
 * prewrap 1 first runs (after a full reset) a small double-buffer run on G_DMA0 only (64 + 64 bytes, the pattern the
 * silent stage proved); then the tiny run (2-byte writes, fixed destination GPIO_DOUT2, no wrap), with or without the
 * full reset before programming it. Reports DST/SRC/LEN1 after. At most 4 writes: if the destination is not held, they
 * land in DOUT2 and its SET/CLR aliases only, with values that change only bit 5 (GPIO37, not in GPIO mode) and
 * bit 11 (GPIO43, not in GPIO mode).
 */
static int ch_wait_idle(void __iomem *g, unsigned int us)
{
	while (us--) {
		if (!(readl(g + G_EN) & 1))
			return 0;
		udelay(1);
	}
	return -ETIMEDOUT;
}

static void ch_full_reset(void __iomem *g)
{
	writel(1, g + G_STOP);
	udelay(5);
	writel(0, g + G_STOP);
	writel(2, g + G_RST);
	writel(0, g + G_RST);
	writel(0, g + G_FLAG);
}

static void do_tiny(const char *args)
{
	unsigned int c, bytes, reset, prewrap, i;
	void __iomem *g;
	u16 *p16 = buf;
	u32 base;

	if (sscanf(args, "%u %u %u %u", &c, &bytes, &reset, &prewrap) != 4 || c > 1 || bytes < 2 || bytes > 8 ||
	    bytes % 2 || reset > 1 || prewrap > 1 || (prewrap && c != 0)) {
		emit("usage: tiny <ch 0|1> <bytes 2..8 even> <reset 0|1> <prewrap 0|1 (ch 0 only)>\n");
		return;
	}
	g = dma + G0 + 0x80 * c;
	if (((readl(gpio + MODE9) >> 9) & 7) == 0 || (readl(g + G_EN) & 1)) {
		emit("refused: GPIO43 in GPIO mode or channel busy\n");
		return;
	}
	base = readl(gpio + DOUT2) & 0xffff;
	for (i = 0; i < 256; i++)
		p16[i] = (i & 1) ? (base ^ BIT(11)) : base;
	p16[bytes / 2 - 1] = base;
	p16[63] = base;
	p16[127] = base;
	dma_wmb();
	if (prewrap) {
		ch_full_reset(g);
		writel(0, g + G_INTEN);
		writel(0, g + G_CONNECT);
		writel(0, g + G_AXI);
		writel(buf_dma, g + G_SRC);
		writel(DOUT2_PHYS, g + G_DST);
		writel(64, g + G_LEN1);
		writel(64, g + G_LEN2);
		writel(buf_dma + 64, g + G_JUMP);
		writel((1U << 24) | CON_WRAP_EN | CON_WFIX, g + G_CON);
		writel(1, g + G_EN);
		emit("prewrap: %s; after: dst %08x src +%x len1 %x len2 %x flag %x\n",
		     ch_wait_idle(g, 2000) ? "TIMEOUT" : "done", readl(g + G_DST), readl(g + G_SRC) - (u32)buf_dma,
		     readl(g + G_LEN1), readl(g + G_LEN2), readl(g + G_FLAG));
		if (readl(g + G_EN) & 1) {
			ch_full_reset(g);
			return;
		}
	}
	if (reset || !prewrap)
		ch_full_reset(g);
	writel(0, g + G_FLAG);
	writel(0, g + G_INTEN);
	writel(0, g + G_CONNECT);
	writel(0, g + G_AXI);
	writel(buf_dma, g + G_SRC);
	writel(DOUT2_PHYS, g + G_DST);
	writel(bytes, g + G_LEN1);
	writel(0, g + G_LEN2);
	writel(0, g + G_JUMP);
	writel((1U << 24) | CON_WFIX, g + G_CON);
	emit("tiny ch%u: programmed dst %08x src +%x len1 %x con %08x; ", c, readl(g + G_DST),
	     readl(g + G_SRC) - (u32)buf_dma, readl(g + G_LEN1), readl(g + G_CON));
	writel(1, g + G_EN);
	emit("%s; after: dst %08x src +%x len1 %x flag %x; DOUT2 %04x SET2-readback %04x (base %04x)\n",
	     ch_wait_idle(g, 2000) ? "TIMEOUT" : "done", readl(g + G_DST), readl(g + G_SRC) - (u32)buf_dma,
	     readl(g + G_LEN1), readl(g + G_FLAG), readl(gpio + DOUT2) & 0xffff, readl(gpio + DOUT2 + 4) & 0xffff, base);
	if (readl(g + G_EN) & 1)
		ch_full_reset(g);
	writel(0, g + G_FLAG);
	if ((readl(gpio + DOUT2) & 0xffff) != base)
		writel(base, gpio + DOUT2);
}

/*
 * seq <len1_words> <len2_words>: write-order check on G_DMA0. Word i of buffer A (LEN1) carries the counter i+1 in
 * DOUT bits 15..8, word j of buffer B (at buf + 64 KB, LEN2 after the jump) carries 0x80 + j + 1; bits 7..0 keep the
 * register's own low byte (GPIO39 is the only GPIO-mode output in the group, bit 7). Bits 15..8 are GPIO40-47: inputs
 * in GPIO mode or pins in a function mode, so the writes reach no pad. After the run DOUT bits 15..8 must hold the
 * counter of the last word written. Requires GPIO43/44/46 not in GPIO mode.
 */
static void do_seq(const char *args)
{
	unsigned int n1, n2, i;
	void __iomem *g = dma + G0;
	u16 *p16 = buf;
	u32 base, lo, m9 = readl(gpio + MODE9), m10 = readl(gpio + MODE10), con;

	if (sscanf(args, "%u %u", &n1, &n2) != 2 || n1 < 1 || n1 > 64 || n2 > 64) {
		emit("usage: seq <len1_words 1..64> <len2_words 0..64>\n");
		return;
	}
	if (((m9 >> 9) & 7) == 0 || ((m9 >> 12) & 7) == 0 || ((m10 >> 3) & 7) == 0 || (readl(g + G_EN) & 1)) {
		emit("refused: a DAC pad in GPIO mode or channel busy\n");
		return;
	}
	base = readl(gpio + DOUT2) & 0xffff;
	lo = base & 0xff;
	for (i = 0; i < buf_len / 2; i++)
		p16[i] = base;
	for (i = 0; i < 64; i++) {
		p16[i] = lo | ((i + 1) << 8);
		p16[32768 + i] = lo | ((0x80 + i + 1) << 8);
	}
	dma_wmb();
	ch_full_reset(g);
	con = (1U << 24) | CON_WFIX | (n2 ? CON_WRAP_EN : 0);
	writel(0, g + G_INTEN);
	writel(0, g + G_CONNECT);
	writel(0, g + G_AXI);
	writel(buf_dma, g + G_SRC);
	writel(DOUT2_PHYS, g + G_DST);
	writel(2 * n1, g + G_LEN1);
	writel(2 * n2, g + G_LEN2);
	writel(n2 ? buf_dma + 65536 : 0, g + G_JUMP);
	writel(con, g + G_CON);
	writel(1, g + G_EN);
	emit("seq %u+%u: %s; DOUT bits 15..8 = %02x (expected %02x); src +%x dst %08x\n", n1, n2,
	     ch_wait_idle(g, 2000) ? "TIMEOUT" : "done", (readl(gpio + DOUT2) >> 8) & 0xff, n2 ? 0x80 + n2 : n1,
	     readl(g + G_SRC) - (u32)buf_dma, readl(g + G_DST));
	if (readl(g + G_EN) & 1)
		ch_full_reset(g);
	writel(0, g + G_FLAG);
	writel(base, gpio + DOUT2);
}

/*
 * seqclr <n1> <n2> [wrap 0|1]: which words of each phase get written? Destination = DOUT2_CLR (0x10005428, 8-byte
 * aligned): every write clears the bits it carries. DOUT2 bits 15..8 (GPIO40-47, none a GPIO-mode output) are set to 1
 * first; word i of buffer A carries bit 8 + (i % 4), word j of buffer B (LEN2, after the jump) bit 12 + (j % 4); the low
 * byte of every word is 0 (no other bit is cleared). Afterwards a bit still set marks a word position never written.
 */
static void do_seqclr(const char *args)
{
	unsigned int n1, n2, wrap = 1, i;
	void __iomem *g = dma + G0;
	u16 *p16 = buf;
	u32 base, m9 = readl(gpio + MODE9), m10 = readl(gpio + MODE10), con, after;

	if (sscanf(args, "%u %u %u", &n1, &n2, &wrap) < 2 || n1 < 1 || n1 > 64 || n2 > 64 || wrap > 1 || (n2 && !wrap)) {
		emit("usage: seqclr <n1 1..64> <n2 0..64> [wrap 0|1]\n");
		return;
	}
	if (((m9 >> 9) & 7) == 0 || ((m9 >> 12) & 7) == 0 || ((m10 >> 3) & 7) == 0 || (readl(g + G_EN) & 1)) {
		emit("refused: a DAC pad in GPIO mode or channel busy\n");
		return;
	}
	base = readl(gpio + DOUT2) & 0xffff;
	for (i = 0; i < buf_len / 2; i++)
		p16[i] = 0;
	for (i = 0; i < 64; i++) {
		p16[i] = BIT(8 + (i & 3));
		p16[32768 + i] = BIT(12 + (i & 3));
	}
	dma_wmb();
	ch_full_reset(g);
	con = (1U << 24) | CON_WFIX | (wrap ? CON_WRAP_EN : 0);
	writel(0, g + G_INTEN);
	writel(0, g + G_CONNECT);
	writel(0, g + G_AXI);
	writel(buf_dma, g + G_SRC);
	writel(DOUT2_PHYS + 8, g + G_DST);
	writel(2 * n1, g + G_LEN1);
	writel(2 * n2, g + G_LEN2);
	writel(wrap ? buf_dma + 65536 : 0, g + G_JUMP);
	writel(con, g + G_CON);
	if (readl(g + G_DST) != DOUT2_PHYS + 8) {
		emit("refused: dst read back %08x\n", readl(g + G_DST));
		return;
	}
	writel(base | 0xff00, gpio + DOUT2);
	writel(1, g + G_EN);
	i = ch_wait_idle(g, 2000);
	after = readl(gpio + DOUT2) & 0xffff;
	writel(base, gpio + DOUT2);
	emit("seqclr %u+%u wrap %u: %s; DOUT bits 15..8 left set = %02x (A words: bits 8-11, B words: 12-15); src +%x dst %08x\n",
	     n1, n2, wrap, i ? "TIMEOUT" : "done", (after >> 8) & 0xff, readl(g + G_SRC) - (u32)buf_dma, readl(g + G_DST));
	if (readl(g + G_EN) & 1)
		ch_full_reset(g);
	writel(0, g + G_FLAG);
}

static void do_dump(unsigned int n)
{
	unsigned int i, stepn;

	if (!nsmp)
		return;
	if (n < 2 || n > 400)
		n = 100;
	stepn = nsmp / n ? nsmp / n : 1;
	for (i = 0; i < nsmp; i += stepn)
		emit("%llu %u %u %u\n", ticks_ns(smp[i].t), smp[i].done, smp[i].src, smp[i].len2);
}

static ssize_t cmd_write(struct file *f, const char __user *ubuf, size_t n, loff_t *pos)
{
	char line[96];
	unsigned int a, b;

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
	else if (!strncmp(line, "run ", 4))
		do_run(line + 4);
	else if (sscanf(line, "peek %x %u", &a, &b) >= 1)
		do_peek(a, sscanf(line, "peek %x %u", &a, &b) == 2 ? b : 1);
	else if (sscanf(line, "poke %x %x", &a, &b) == 2)
		do_poke(a, b);
	else if (!strncmp(line, "unpoke", 6))
		do_unpoke();
	else if (!strncmp(line, "aoprobe ", 8))
		do_aoprobe(line + 8);
	else if (!strncmp(line, "seqclr ", 7))
		do_seqclr(line + 7);
	else if (!strncmp(line, "seq ", 4))
		do_seq(line + 4);
	else if (!strncmp(line, "tiny ", 5))
		do_tiny(line + 5);
	else if (!strncmp(line, "dump", 4))
		do_dump(sscanf(line, "dump %u", &a) == 1 ? a : 100);
	else
		emit("bad command\n");
	mutex_unlock(&lock);
	return n;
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

static int __init m_init(void)
{
	struct device_node *np;
	int ret;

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
	for (buf_len = BUF_MAX; buf_len >= 16384; buf_len /= 2) {
		buf = dma_alloc_coherent(dev, buf_len, &buf_dma, GFP_KERNEL);
		if (buf)
			break;
	}
	dma = ioremap(APDMA_PHYS, 0x100);
	gpio = ioremap(GPIO_PHYS, 0x800);
	infra_ao = ioremap(0x10000000, 0x4000);
	out = kzalloc(OUT_MAX, GFP_KERNEL);
	smp = vmalloc(SMP_MAX * sizeof(*smp));
	if (!buf || !dma || !gpio || !infra_ao || !out || !smp)
		return -ENOMEM;
	if (buf_dma & 7)
		return -EINVAL;
	dir = debugfs_create_dir(KBUILD_MODNAME, NULL);
	debugfs_create_file("cmd", 0200, dir, NULL, &cmd_fops);
	debugfs_create_file("out", 0400, dir, NULL, &out_fops);
	return 0;
}
module_init(m_init);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("lab: AP_DMA G_DMA0 as a paced writer of GPIO DOUT group 2 (silent stage), v8 peek/poke DCM, LEN2, rearm, aoprobe, tiny, seq, seqclr");
