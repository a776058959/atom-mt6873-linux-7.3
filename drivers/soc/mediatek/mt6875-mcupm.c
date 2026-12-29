// SPDX-License-Identifier: GPL-2.0-only
/*
 * MediaTek MT6875 MCUPM minimal mailbox transport.
 *
 * The MT6875 bootloader already loads and starts the MCUPM firmware.  This
 * driver only provides the first, explicitly triggered AP -> MCUPM alive
 * handshake.  It does not load firmware, map the shared-memory log, touch the
 * CPU clock/voltage controls, or send any DVFS command.
 *
 * The reference vendor driver sends CH_S_PLATFORM through rpmsg on mbox 0:
 *   TX: mbox0_base + 0x00, three 32-bit words (cmd = 0xDEAD, arg = 0, pad = 0)
 *   RX: mbox0_base + 0x50, one 32-bit acknowledgement
 *       (PIN_R_OFFSET_PLATFORM = 0x14 slots; MBOX_SLOT_SIZE = 4 bytes)
 * The shared set/clr/send/recv registers are at the addresses described by
 * the vendor DT node.  This driver uses polling first so the probe path needs
 * no AP-side IRQ handler; the eight DTS interrupts stay reserved for the
 * later IRQ-based transport and the CPU DVFS port.
 */

#include <linux/debugfs.h>
#include <linux/errno.h>
#include <linux/fs.h>
#include <linux/io.h>
#include <linux/iopoll.h>
#include <linux/kstrtox.h>
#include <linux/bits.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/of_reserved_mem.h>
#include <linux/platform_device.h>
#include <linux/seq_file.h>
#include <linux/sprintf.h>
#include <linux/time.h>
#include <linux/timekeeping.h>
#include <linux/uaccess.h>

#define MT6875_MCUPM_PLATFORM_PIN		0
#define MT6875_MCUPM_ALIVE_CMD			0xdead
#define MT6875_MCUPM_TX_CMD_OFFSET		0x00
#define MT6875_MCUPM_TX_ARG_OFFSET		0x04
#define MT6875_MCUPM_TX_PAD_OFFSET		0x08
#define MT6875_MCUPM_RX_ACK_OFFSET		0x50
#define MT6875_MCUPM_RX_RAW_COUNT		4
#define MT6875_MCUPM_OLD_ACK_OFFSET		0x14
#define MT6875_MCUPM_ALIVE_TIMEOUT_US		(2000 * USEC_PER_MSEC)
#define MT6875_MCUPM_ALIVE_POLL_US		10

#define MT6875_MCUPM_MBOX_LEN			0xa0
#define MT6875_MCUPM_DVFSP_PHYS			0x0011bc00
#define MT6875_MCUPM_DVFSP_LEN			0x1400
#define MT6875_MCUPM_CODE_PHYS			0x0c540000
#define MT6875_MCUPM_CODE_MAP_LEN		0x11400
#define MT6875_MCUPM_CODE_OFFSET		0x20
#define MT6875_MCUPM_CODE_LEN			(MT6875_MCUPM_CODE_MAP_LEN - \
						 MT6875_MCUPM_CODE_OFFSET)

#define MT6875_MCUPM_RMEM_COMPATIBLE		"mediatek,MCUPM-reserved"

struct mt6875_mcupm {
	struct device *dev;
	void __iomem *mbox_base;
	void __iomem *set_irq;
	void __iomem *clr_irq;
	void __iomem *send_status;
	void __iomem *recv_status;
	phys_addr_t rmem_base;
	phys_addr_t rmem_size;
	bool rmem_found;
	struct mutex lock;
	bool attempted;
	int last_ret;
	u32 ack;
	u32 rx_raw[MT6875_MCUPM_RX_RAW_COUNT];
	u32 old_ack_off_0x14;
	u32 tx_status_before;
	u32 rx_status_before;
	u32 tx_status_after;
	u32 rx_status_after;
	u32 late_ack;
	u64 elapsed_us;
	struct dentry *debugfs_dir;
	void __iomem *mbox1_base;
	void __iomem *dvfsp_base;
	void __iomem *code_base;
};

static int mt6875_mcupm_find_rmem(phys_addr_t *base, phys_addr_t *size)
{
	struct device_node *reserved, *child;
	struct reserved_mem *rmem = NULL;

	reserved = of_find_node_by_path("/reserved-memory");
	if (!reserved)
		return -ENODEV;

	child = of_get_next_child(reserved, NULL);
	while (child) {
		if (of_device_is_compatible(child,
					    MT6875_MCUPM_RMEM_COMPATIBLE)) {
			rmem = of_reserved_mem_lookup(child);
			if (rmem)
				break;
		}
		child = of_get_next_child(reserved, child);
	}
	of_node_put(child);
	of_node_put(reserved);

	if (!rmem)
		return -ENODEV;

	*base = rmem->base;
	*size = rmem->size;
	return 0;
}

static void mt6875_mcupm_snapshot_rx(struct mt6875_mcupm *m, u32 *raw)
{
	int i;

	for (i = 0; i < MT6875_MCUPM_RX_RAW_COUNT; i++)
		raw[i] = readl(m->mbox_base + MT6875_MCUPM_RX_ACK_OFFSET + i * 4);
}

/*
 * Send one CH_S_PLATFORM alive request and poll for its reply.  Caller holds
 * m->lock and this runs in process context.  No retry is performed: a timeout
 * leaves the mailbox state untouched for post-mortem inspection.
 */
static int mt6875_mcupm_send_alive(struct mt6875_mcupm *m)
{
	const u32 pin = BIT(MT6875_MCUPM_PLATFORM_PIN);
	u32 val, ack = 0, tx_after = 0, rx_after = 0, late_ack = 0;
	u32 raw[MT6875_MCUPM_RX_RAW_COUNT] = {0};
	int i;
	u64 start_ns;
	int ret;

	start_ns = ktime_get_ns();
	m->ack = 0;
	m->tx_status_before = readl(m->send_status);
	m->rx_status_before = readl(m->recv_status);

	if (m->tx_status_before & pin) {
		ret = -EBUSY;
		goto out;
	}
	if (m->rx_status_before & pin) {
		ret = -EBUSY;
		goto out;
	}

	writel(MT6875_MCUPM_ALIVE_CMD, m->mbox_base + MT6875_MCUPM_TX_CMD_OFFSET);
	writel(0, m->mbox_base + MT6875_MCUPM_TX_ARG_OFFSET);
	writel(0, m->mbox_base + MT6875_MCUPM_TX_PAD_OFFSET);
	/* Match the vendor rpmsg send ordering: commit slots before the IRQ. */
	mb();
	writel(pin, m->set_irq);

	ret = readl_poll_timeout(m->recv_status, val, val & pin,
				 MT6875_MCUPM_ALIVE_POLL_US,
				 MT6875_MCUPM_ALIVE_TIMEOUT_US);
	if (ret) {
		/*
		 * A reply may race with the timeout check.  Do not turn a late
		 * reply into success, but acknowledge our own pin so no pending
		 * level interrupt is left behind.
		 */
		rx_after = readl(m->recv_status);
		if (rx_after & pin) {
			late_ack = readl(m->mbox_base + MT6875_MCUPM_RX_ACK_OFFSET);
			mt6875_mcupm_snapshot_rx(m, raw);
			writel(pin, m->clr_irq);
			rx_after = readl(m->recv_status);
		}
		goto out;
	}

	/*
	 * Read the whole 4-word platform RX window for diagnostics; the
	 * CH_S_PLATFORM pin table only declares the first word (msg_size=1).
	 */
	mt6875_mcupm_snapshot_rx(m, raw);
	ack = raw[0];
	/* Match the vendor polling path: acknowledge the receive pin bit. */
	writel(pin, m->clr_irq);
	rx_after = readl(m->recv_status);
	tx_after = readl(m->send_status);
	ret = ack ? 0 : -EIO;

out:
	if (!rx_after)
		rx_after = readl(m->recv_status);
	if (!tx_after)
		tx_after = readl(m->send_status);
	m->ack = ack;
	for (i = 0; i < MT6875_MCUPM_RX_RAW_COUNT; i++)
		m->rx_raw[i] = raw[i];
	m->old_ack_off_0x14 = readl(m->mbox_base + MT6875_MCUPM_OLD_ACK_OFFSET);
	m->late_ack = late_ack;
	m->rx_status_after = rx_after;
	m->tx_status_after = tx_after;
	m->elapsed_us = div_u64(ktime_get_ns() - start_ns, NSEC_PER_USEC);
	m->last_ret = ret;
	return ret;
}

static ssize_t mt6875_mcupm_alive_read(struct file *file, char __user *ubuf,
				       size_t len, loff_t *ppos)
{
	struct mt6875_mcupm *m = file->private_data;
	char buf[512];
	int n;

	mutex_lock(&m->lock);
	n = scnprintf(buf, sizeof(buf),
		      "attempted=%u\n"
		      "last_ret=%d\n"
		      "ack=0x%08x\n"
		      "rx_raw_0x50=0x%08x\n"
		      "rx_raw_0x54=0x%08x\n"
		      "rx_raw_0x58=0x%08x\n"
		      "rx_raw_0x5c=0x%08x\n"
		      "old_ack_off_0x14=0x%08x\n"
		      "tx_status_before=0x%08x\n"
		      "rx_status_before=0x%08x\n"
		      "tx_status_after=0x%08x\n"
		      "rx_status_after=0x%08x\n"
		      "late_ack=0x%08x\n"
		      "elapsed_us=%llu\n",
		      m->attempted, m->last_ret, m->ack,
		      m->rx_raw[0], m->rx_raw[1], m->rx_raw[2], m->rx_raw[3],
		      m->old_ack_off_0x14,
		      m->tx_status_before, m->rx_status_before,
		      m->tx_status_after, m->rx_status_after, m->late_ack,
		      (unsigned long long)m->elapsed_us);
	mutex_unlock(&m->lock);

	return simple_read_from_buffer(ubuf, len, ppos, buf, n);
}

static ssize_t mt6875_mcupm_alive_write(struct file *file,
					const char __user *ubuf, size_t len,
					loff_t *ppos)
{
	struct mt6875_mcupm *m = file->private_data;
	char buf[16];
	unsigned int val;
	int ret;

	if (*ppos || !len || len >= sizeof(buf))
		return -EINVAL;
	if (copy_from_user(buf, ubuf, len))
		return -EFAULT;
	buf[len] = '\0';
	ret = kstrtouint(buf, 0, &val);
	if (ret)
		return ret;
	if (val != 1)
		return -EINVAL;

	mutex_lock(&m->lock);
	if (m->attempted) {
		ret = -EALREADY;
	} else {
		m->attempted = true;
		ret = mt6875_mcupm_send_alive(m);
	}
	mutex_unlock(&m->lock);

	if (ret) {
		dev_warn(m->dev,
			 "alive handshake failed: %d tx=0x%08x rx=0x%08x ack=0x%08x\n",
			 ret, m->tx_status_after, m->rx_status_after, m->ack);
		return ret;
	}

	dev_info(m->dev,
		 "alive handshake passed: ack=0x%08x rx_raw=%08x,%08x,%08x,%08x old_0x14=0x%08x tx_after=0x%08x rx_after=0x%08x elapsed_us=%llu\n",
		 m->ack, m->rx_raw[0], m->rx_raw[1], m->rx_raw[2], m->rx_raw[3],
		 m->old_ack_off_0x14, m->tx_status_after, m->rx_status_after,
		 (unsigned long long)m->elapsed_us);
	*ppos += len;
	return len;
}

static const struct file_operations mt6875_mcupm_alive_fops = {
	.owner = THIS_MODULE,
	.open = simple_open,
	.read = mt6875_mcupm_alive_read,
	.write = mt6875_mcupm_alive_write,
};

/*
 * Stage34C-0 G0: strictly read-only snapshot for a same-boot comparison with
 * the userspace /dev/mem probe.  This path performs only readl() reads from
 * read-only ioremaps; it never writes mailbox/CSRAM/clock/PMIC state and does
 * not send any IPI.  The raw windows come from the vendor MCUPM DT and the
 * vendor dvfsp@0011bc00 node; readl() here uses the kernel's ioremap path.
 */
static void mt6875_mcupm_ro_dump(struct seq_file *s, const char *name,
				 void __iomem *base, size_t len)
{
	u32 i;

	seq_printf(s, "SECTION %s %u\n", name, (u32)len);
	for (i = 0; i < (u32)len; i += 4) {
		seq_printf(s, "%08x", readl(base + i));
		if (((i / 4) % 8) == 7)
			seq_putc(s, '\n');
		else
			seq_putc(s, ' ');
	}
	if ((i / 4) % 8)
		seq_putc(s, '\n');
}

static int mt6875_mcupm_ro_show(struct seq_file *s, void *unused)
{
	struct mt6875_mcupm *m = s->private;

	seq_puts(s, "# stage34c0-ro-snapshot-v1\n");
	seq_printf(s, "STATUS recv=0x%08x send=0x%08x\n",
		   readl(m->recv_status), readl(m->send_status));
	mt6875_mcupm_ro_dump(s, "mbox0", m->mbox_base, MT6875_MCUPM_MBOX_LEN);
	mt6875_mcupm_ro_dump(s, "mbox1", m->mbox1_base, MT6875_MCUPM_MBOX_LEN);
	mt6875_mcupm_ro_dump(s, "csram", m->dvfsp_base, MT6875_MCUPM_DVFSP_LEN);
	mt6875_mcupm_ro_dump(s, "code",
			     m->code_base + MT6875_MCUPM_CODE_OFFSET,
			     MT6875_MCUPM_CODE_LEN);
	return 0;
}
DEFINE_SHOW_ATTRIBUTE(mt6875_mcupm_ro);

static int mt6875_mcupm_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct mt6875_mcupm *m;
	struct dentry *alive, *ro;
	int ret;

	m = devm_kzalloc(dev, sizeof(*m), GFP_KERNEL);
	if (!m)
		return -ENOMEM;
	m->dev = dev;
	mutex_init(&m->lock);

	ret = mt6875_mcupm_find_rmem(&m->rmem_base, &m->rmem_size);
	if (ret) {
		m->rmem_base = 0;
		m->rmem_size = 0;
		dev_warn(dev,
			 "bootloader reserved-memory node (%s) not found; continuing without it\n",
			 MT6875_MCUPM_RMEM_COMPATIBLE);
	} else {
		m->rmem_found = true;
	}

	m->mbox_base = devm_platform_ioremap_resource_byname(pdev, "mbox0_base");
	if (IS_ERR(m->mbox_base))
		return PTR_ERR(m->mbox_base);
	m->set_irq = devm_platform_ioremap_resource_byname(pdev, "mbox0_set");
	if (IS_ERR(m->set_irq))
		return PTR_ERR(m->set_irq);
	m->clr_irq = devm_platform_ioremap_resource_byname(pdev, "mbox0_clr");
	if (IS_ERR(m->clr_irq))
		return PTR_ERR(m->clr_irq);
	m->send_status = devm_platform_ioremap_resource_byname(pdev, "mbox0_send");
	if (IS_ERR(m->send_status))
		return PTR_ERR(m->send_status);
	m->recv_status = devm_platform_ioremap_resource_byname(pdev, "mbox0_recv");
	if (IS_ERR(m->recv_status))
		return PTR_ERR(m->recv_status);
	m->mbox1_base = devm_platform_ioremap_resource_byname(pdev, "mbox1_base");
	if (IS_ERR(m->mbox1_base))
		return PTR_ERR(m->mbox1_base);
	/* dvfsp@0011bc00 is not in the compiled mt6875 DTB yet; vendor DTS
	 * (mt6873-atom-usb.dts:1485) gives the same physical window/size.
	 */
	m->dvfsp_base = devm_ioremap(dev, MT6875_MCUPM_DVFSP_PHYS,
				     MT6875_MCUPM_DVFSP_LEN);
	if (!m->dvfsp_base) {
		dev_err(dev, "ro_snapshot: ioremap DVFSP CSRAM failed\n");
		return -ENOMEM;
	}
	m->code_base = devm_ioremap(dev, MT6875_MCUPM_CODE_PHYS,
				    MT6875_MCUPM_CODE_MAP_LEN);
	if (!m->code_base) {
		dev_err(dev, "ro_snapshot: ioremap MCUPM code window failed\n");
		return -ENOMEM;
	}

	platform_set_drvdata(pdev, m);

	m->debugfs_dir = debugfs_create_dir("mcupm", NULL);
	if (IS_ERR(m->debugfs_dir))
		return PTR_ERR(m->debugfs_dir);
	alive = debugfs_create_file("alive", 0600, m->debugfs_dir, m,
				    &mt6875_mcupm_alive_fops);
	if (IS_ERR(alive)) {
		ret = PTR_ERR(alive);
		debugfs_remove_recursive(m->debugfs_dir);
		return ret;
	}
	if (!alive) {
		debugfs_remove_recursive(m->debugfs_dir);
		return -ENOMEM;
	}
	ro = debugfs_create_file("ro_snapshot", 0444, m->debugfs_dir, m,
				 &mt6875_mcupm_ro_fops);
	if (IS_ERR(ro)) {
		ret = PTR_ERR(ro);
		debugfs_remove_recursive(m->debugfs_dir);
		return ret;
	}
	if (!ro) {
		debugfs_remove_recursive(m->debugfs_dir);
		return -ENOMEM;
	}

	dev_info(dev,
		 "MCUPM mailbox ready (poll mode): rmem found=%d base=0x%llx size=0x%llx, debugfs mcupm/alive and mcupm/ro_snapshot\n",
		 m->rmem_found,
		 (unsigned long long)m->rmem_base,
		 (unsigned long long)m->rmem_size);
	dev_info(dev,
		 "no IPI sent at probe; write 1 to /sys/kernel/debug/mcupm/alive once to test\n");
	return 0;
}

static void mt6875_mcupm_remove(struct platform_device *pdev)
{
	struct mt6875_mcupm *m = platform_get_drvdata(pdev);

	debugfs_remove_recursive(m->debugfs_dir);
}

static const struct of_device_id mt6875_mcupm_of_match[] = {
	{ .compatible = "mediatek,mt6875-mcupm" },
	{ }
};
MODULE_DEVICE_TABLE(of, mt6875_mcupm_of_match);

static struct platform_driver mt6875_mcupm_driver = {
	.probe = mt6875_mcupm_probe,
	.remove = mt6875_mcupm_remove,
	.driver = {
		.name = "mt6875-mcupm",
		.of_match_table = mt6875_mcupm_of_match,
	},
};
module_platform_driver(mt6875_mcupm_driver);

MODULE_DESCRIPTION("MediaTek MT6875 MCUPM minimal polling mailbox transport + Stage34C-0 read-only snapshot");
MODULE_LICENSE("GPL");
