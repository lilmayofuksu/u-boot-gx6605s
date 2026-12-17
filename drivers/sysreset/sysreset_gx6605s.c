// SPDX-License-Identifier: GPL-2.0+
/*
 * NationalChip GX6605S reset, through the watchdog: the SoC has no other
 * reset path. Same sequence as the loader's "reboot" and our Linux
 * watchdog driver: a 10 ms timeout with the reset output enabled.
 *
 *   CTRL  0x00  bit 0 enable, bit 1 reset the chip on timeout
 *   MATCH 0x04  [31:16] clock divider (27 MHz / 27000 = 1 kHz ticks),
 *               [15:0]  0x10000 - timeout in ticks
 *   WSR   0x0c  feed: write 0x5555 then 0xaaaa into the low half
 */

#include <dm.h>
#include <errno.h>
#include <sysreset.h>
#include <asm/io.h>
#include <linux/bitops.h>
#include <linux/delay.h>

#define WDT_CTRL		0x00
#define WDT_MATCH		0x04
#define WDT_WSR			0x0c

#define WDT_CTRL_ENABLE		BIT(0)
#define WDT_CTRL_RESET		BIT(1)

#define WDT_DIV_1KHZ		(27000000 / 1000 - 1)
#define WDT_RESET_TICKS		10

struct gx6605s_sysreset_priv {
	void __iomem *base;
};

static int gx6605s_sysreset_request(struct udevice *dev, enum sysreset_t type)
{
	struct gx6605s_sysreset_priv *priv = dev_get_priv(dev);
	u32 hi;

	if (type == SYSRESET_POWER || type == SYSRESET_POWER_OFF)
		return -EPROTONOSUPPORT;

	writel(0, priv->base + WDT_CTRL);
	writel((WDT_DIV_1KHZ << 16) | (0x10000 - WDT_RESET_TICKS),
	       priv->base + WDT_MATCH);
	hi = readl(priv->base + WDT_WSR) & 0xffff0000;
	writel(hi | 0x5555, priv->base + WDT_WSR);
	writel(hi | 0xaaaa, priv->base + WDT_WSR);
	writel(WDT_CTRL_ENABLE | WDT_CTRL_RESET, priv->base + WDT_CTRL);

	mdelay(1000);
	return -ETIMEDOUT;
}

static int gx6605s_sysreset_probe(struct udevice *dev)
{
	struct gx6605s_sysreset_priv *priv = dev_get_priv(dev);

	priv->base = dev_remap_addr(dev);
	return priv->base ? 0 : -EINVAL;
}

static struct sysreset_ops gx6605s_sysreset_ops = {
	.request	= gx6605s_sysreset_request,
};

static const struct udevice_id gx6605s_sysreset_ids[] = {
	{ .compatible = "nationalchip,gx6605s-wdt" },
	{ }
};

U_BOOT_DRIVER(gx6605s_sysreset) = {
	.name		= "gx6605s_sysreset",
	.id		= UCLASS_SYSRESET,
	.of_match	= gx6605s_sysreset_ids,
	.probe		= gx6605s_sysreset_probe,
	.ops		= &gx6605s_sysreset_ops,
	.priv_auto	= sizeof(struct gx6605s_sysreset_priv),
};
