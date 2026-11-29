// SPDX-License-Identifier: GPL-2.0
/* Lab only: read and write the MT6582 DCM registers (the ones in Y2Linux kernel/platform/dcm-policy.h) through debugfs, to find
 * which DCM bit slows the GPIO-DMA stream and which one makes a Wi-Fi hang. Whitelisted addresses only.
 *   echo "r <hexaddr>" > /sys/kernel/debug/y2_dcmpoke/cmd ; cat .../out
 *   echo "w <hexaddr> <hexvalue>" > cmd          (read-modify-write is the caller's job)
 *   echo "m <hexaddr> <hexclear> <hexset>" > cmd (value = (value & ~clear) | set)
 *   echo "all" > cmd                             (read every whitelisted register)
 */
#include <linux/debugfs.h>
#include <linux/io.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/uaccess.h>

static const u32 wl[] = { 0x10001008, 0x10001010, 0x10001014, 0x10001050, 0x10001054, 0x10001058, 0x10003050, 0x10003054,
			  0x10003058, 0x10000200, 0x10000204, 0x100041dc, 0x10208000, 0x1020005c, 0x10003300, 0x10003304, 0x10003308, 0x1000330c,
			  0x10003310, 0x10003314, 0x10003320, 0x10003324, 0x10003328, 0x1000332c };
static char out[2048];
static size_t out_len;
static DEFINE_MUTEX(lock);
static struct dentry *dir;

static bool ok(u32 a)
{
	int i;

	for (i = 0; i < ARRAY_SIZE(wl); i++)
		if (wl[i] == a)
			return true;
	return false;
}

static void emit(const char *fmt, u32 a, u32 b)
{
	if (out_len < sizeof(out) - 64)
		out_len += scnprintf(out + out_len, sizeof(out) - out_len, fmt, a, b);
}

static u32 rd(u32 a)
{
	void __iomem *p = ioremap(a, 4);
	u32 v = 0xdeadbeef;

	if (p) {
		v = readl(p);
		iounmap(p);
	}
	return v;
}

static void wr(u32 a, u32 v)
{
	void __iomem *p = ioremap(a, 4);

	if (p) {
		writel(v, p);
		iounmap(p);
	}
}

static ssize_t cmd_write(struct file *f, const char __user *ubuf, size_t n, loff_t *pos)
{
	char line[96];
	u32 a, b, c;
	int i;

	if (n >= sizeof(line) || copy_from_user(line, ubuf, n))
		return -EINVAL;
	line[n] = 0;
	mutex_lock(&lock);
	out_len = 0;
	out[0] = 0;
	if (!strncmp(line, "all", 3)) {
		for (i = 0; i < ARRAY_SIZE(wl); i++)
			emit("%08x = %08x\n", wl[i], rd(wl[i]));
	} else if (sscanf(line, "r %x", &a) == 1 && ok(a)) {
		emit("%08x = %08x\n", a, rd(a));
	} else if (sscanf(line, "w %x %x", &a, &b) == 2 && ok(a)) {
		wr(a, b);
		emit("%08x = %08x\n", a, rd(a));
	} else if (sscanf(line, "m %x %x %x", &a, &b, &c) == 3 && ok(a)) {
		wr(a, (rd(a) & ~b) | c);
		emit("%08x = %08x\n", a, rd(a));
	} else {
		emit("bad command (%x)\n", 0, 0);
	}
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
	dir = debugfs_create_dir(KBUILD_MODNAME, NULL);
	debugfs_create_file("cmd", 0200, dir, NULL, &cmd_fops);
	debugfs_create_file("out", 0400, dir, NULL, &out_fops);
	return 0;
}
module_init(m_init);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("lab: DCM register peek/poke (whitelist)");
