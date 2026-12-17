// SPDX-License-Identifier: GPL-2.0+
/*
 * NationalChip GX6605S timer.
 *
 * Two 32-bit up-counters, at +0x00 and +0x40, clocked from the 27 MHz
 * crystal. U-Boot runs the second one free, exactly as mainline Linux's
 * clocksource does (drivers/clocksource/timer-gx6605s.c), so the first
 * stays free for the kernel's clockevent.
 */

#include <dm.h>
#include <timer.h>
#include <asm/io.h>
#include <linux/bitops.h>

#define GX6605S_CLKSRC_OFFSET	0x40

#define TIMER_VALUE		0x04
#define TIMER_CONTRL		0x10
#define TIMER_CONFIG		0x20
#define TIMER_DIV		0x24
#define TIMER_INI		0x28

#define TIMER_CONTRL_RST	BIT(0)
#define TIMER_CONTRL_START	BIT(1)
#define TIMER_CONFIG_EN		BIT(0)

#define GX6605S_TIMER_RATE	27000000

struct gx6605s_timer_priv {
	void __iomem *base;
};

static u64 gx6605s_timer_get_count(struct udevice *dev)
{
	struct gx6605s_timer_priv *priv = dev_get_priv(dev);

	return timer_conv_64(readl(priv->base + TIMER_VALUE));
}

static int gx6605s_timer_probe(struct udevice *dev)
{
	struct timer_dev_priv *uc_priv = dev_get_uclass_priv(dev);
	struct gx6605s_timer_priv *priv = dev_get_priv(dev);
	void __iomem *base;

	base = dev_remap_addr(dev);
	if (!base)
		return -EINVAL;
	priv->base = base + GX6605S_CLKSRC_OFFSET;

	if (!uc_priv->clock_rate)
		uc_priv->clock_rate = GX6605S_TIMER_RATE;

	writel(0, priv->base + TIMER_DIV);
	writel(0, priv->base + TIMER_INI);
	writel(TIMER_CONTRL_RST, priv->base + TIMER_CONTRL);
	writel(TIMER_CONFIG_EN, priv->base + TIMER_CONFIG);
	writel(TIMER_CONTRL_START, priv->base + TIMER_CONTRL);

	return 0;
}

static const struct timer_ops gx6605s_timer_ops = {
	.get_count = gx6605s_timer_get_count,
};

static const struct udevice_id gx6605s_timer_ids[] = {
	{ .compatible = "csky,gx6605s-timer" },
	{ }
};

U_BOOT_DRIVER(gx6605s_timer) = {
	.name		= "gx6605s_timer",
	.id		= UCLASS_TIMER,
	.of_match	= gx6605s_timer_ids,
	.probe		= gx6605s_timer_probe,
	.ops		= &gx6605s_timer_ops,
	.priv_auto	= sizeof(struct gx6605s_timer_priv),
};
