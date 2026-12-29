// SPDX-License-Identifier: GPL-2.0-only
/*
 * MediaTek MT6359 PMIC diagnostic interface.
 *
 * Read-only debugfs view of MT6359 reset/status registers and counters for
 * CPU-rail over-current IRQs (VCORE/VPROC/VSRAM_PROC). Register bit fields
 * without verified vendor documentation are reported as raw values only.
 */

#include <linux/atomic.h>
#include <linux/debugfs.h>
#include <linux/interrupt.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/regmap.h>
#include <linux/seq_file.h>
#include <linux/mfd/mt6359/core.h>
#include <linux/mfd/mt6359/registers.h>
#include <linux/mfd/mt6397/core.h>

#define MT6359_DIAG_NUM_OC 5

struct mt6359_diag;

struct mt6359_diag_irq {
	const char *name;
	int irq;
	atomic_t count;
	struct mt6359_diag *diag;
};

struct mt6359_diag {
	struct device *dev;
	struct regmap *regmap;
	struct dentry *debugfs_dir;
	struct mt6359_diag_irq oc[MT6359_DIAG_NUM_OC];
};

static const char * const mt6359_diag_oc_names[MT6359_DIAG_NUM_OC] = {
	"vcore_oc",
	"vproc1_oc",
	"vproc2_oc",
	"vsram_proc1_oc",
	"vsram_proc2_oc",
};

static irqreturn_t mt6359_diag_oc_isr(int irq, void *data)
{
	struct mt6359_diag_irq *slot = data;
	struct mt6359_diag *diag = slot->diag;
	int count = atomic_inc_return(&slot->count);

	dev_emerg_ratelimited(diag->dev, "PMIC OC event %s irq=%d count=%d\n",
			      slot->name, irq, count);
	return IRQ_HANDLED;
}

static int mt6359_diag_status_show(struct seq_file *s, void *unused)
{
	struct mt6359_diag *diag = s->private;
	unsigned int rst = 0, misc = 0, top = 0;
	int ret_rst, ret_misc, ret_top, i;

	ret_rst = regmap_read(diag->regmap, MT6359_TOP_RST_MISC, &rst);
	ret_misc = regmap_read(diag->regmap, MT6359_MISC_TOP_INT_STATUS0, &misc);
	ret_top = regmap_read(diag->regmap, MT6359_TOP_INT_STATUS0, &top);

	seq_puts(s, "driver=mt6359-pmic-diag\n");
	seq_printf(s, "TOP_RST_MISC[0x14c]=0x%04x%s\n", rst,
		   ret_rst ? " (read_error)" : "");
	seq_printf(s, "MISC_TOP_INT_STATUS0[0x194]=0x%04x%s\n", misc,
		   ret_misc ? " (read_error)" : "");
	seq_printf(s, "TOP_INT_STATUS0[0x19e]=0x%04x%s\n", top,
		   ret_top ? " (read_error)" : "");
	seq_puts(s, "# raw register values; bits not decoded\n");
	for (i = 0; i < MT6359_DIAG_NUM_OC; i++)
		seq_printf(s, "oc_%s=%d\n", diag->oc[i].name,
			   atomic_read(&diag->oc[i].count));
	return 0;
}
DEFINE_SHOW_ATTRIBUTE(mt6359_diag_status);

static int mt6359_diag_probe(struct platform_device *pdev)
{
	struct mt6397_chip *chip = dev_get_drvdata(pdev->dev.parent);
	struct mt6359_diag *diag;
	int i, ret;

	if (!chip || !chip->regmap)
		return dev_err_probe(&pdev->dev, -ENODEV, "missing parent PMIC regmap\n");

	diag = devm_kzalloc(&pdev->dev, sizeof(*diag), GFP_KERNEL);
	if (!diag)
		return -ENOMEM;

	diag->dev = &pdev->dev;
	diag->regmap = chip->regmap;

	for (i = 0; i < MT6359_DIAG_NUM_OC; i++) {
		diag->oc[i].name = mt6359_diag_oc_names[i];
		diag->oc[i].diag = diag;
		atomic_set(&diag->oc[i].count, 0);
		diag->oc[i].irq = platform_get_irq_byname(pdev, diag->oc[i].name);
		if (diag->oc[i].irq < 0)
			return dev_err_probe(&pdev->dev, diag->oc[i].irq,
					     "missing %s interrupt\n", diag->oc[i].name);
		ret = devm_request_threaded_irq(&pdev->dev, diag->oc[i].irq, NULL,
						mt6359_diag_oc_isr, IRQF_ONESHOT,
						diag->oc[i].name, &diag->oc[i]);
		if (ret)
			return dev_err_probe(&pdev->dev, ret,
					     "failed to request %s interrupt\n",
					     diag->oc[i].name);
	}

	diag->debugfs_dir = debugfs_create_dir("mt6359-pmic-diag", NULL);
	if (IS_ERR(diag->debugfs_dir))
		return dev_err_probe(&pdev->dev, PTR_ERR(diag->debugfs_dir),
				     "failed to create debugfs directory\n");
	if (!diag->debugfs_dir)
		return dev_err_probe(&pdev->dev, -ENODEV, "debugfs unavailable\n");

	debugfs_create_file("status", 0444, diag->debugfs_dir, diag,
			    &mt6359_diag_status_fops);
	platform_set_drvdata(pdev, diag);
	dev_info(&pdev->dev, "ready: %d OC IRQs, debugfs %s/status\n",
		 MT6359_DIAG_NUM_OC, "mt6359-pmic-diag");
	return 0;
}

static void mt6359_diag_remove(struct platform_device *pdev)
{
	struct mt6359_diag *diag = platform_get_drvdata(pdev);

	debugfs_remove_recursive(diag->debugfs_dir);
}

static const struct of_device_id mt6359_diag_of_match[] = {
	{ .compatible = "mediatek,mt6359-pmic-diag" },
	{ }
};
MODULE_DEVICE_TABLE(of, mt6359_diag_of_match);

static struct platform_driver mt6359_diag_driver = {
	.driver = {
		.name = "mt6359-pmic-diag",
		.of_match_table = mt6359_diag_of_match,
	},
	.probe = mt6359_diag_probe,
	.remove = mt6359_diag_remove,
};
module_platform_driver(mt6359_diag_driver);

MODULE_DESCRIPTION("MediaTek MT6359 PMIC diagnostic interface");
MODULE_LICENSE("GPL");
