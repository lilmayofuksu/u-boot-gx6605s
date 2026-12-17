// SPDX-License-Identifier: GPL-2.0+
/*
 * NationalChip GX6605S SPI controller (the boot flash, at 0x302000).
 *
 * A transfer moves 1 to 4 bytes (CR width field), packed big-endian in
 * the TX/RX registers: write TX, set GO, wait for SR bit 0, clear GO, read
 * RX. Chip select 0 is held active by the controller for a whole message.
 * Single-bit transfers only. Follows the vendor loader's gx_spi.c.
 */

#include <dm.h>
#include <errno.h>
#include <spi.h>
#include <time.h>
#include <asm/io.h>
#include <asm/unaligned.h>
#include <linux/bitops.h>

#define SPI_CR			0x00
#define SPI_SR			0x04
#define SPI_TX			0x08
#define SPI_RX			0x0c

#define CR_DEFAULT		0x8420c002	/* vendor value: clock, mode, 4-byte width */
#define CR_CSPOL		BIT(10)
#define CR_GO			BIT(12)
#define CR_WIDTH_SHIFT		14		/* bytes per transfer - 1 */
#define CR_WIDTH_MASK		(3 << CR_WIDTH_SHIFT)
#define CR_CSFORCE		BIT(16)
#define CR_CSEN			BIT(17)
#define SR_DONE			BIT(0)

#define SPI_TIMEOUT_MS		100

struct gx6605s_spi_priv {
	void __iomem *base;
};

/* one transfer of the width set in cr; returns what was clocked in */
static int gx6605s_spi_transfer(struct gx6605s_spi_priv *priv, u32 cr,
				bool send, u32 *val)
{
	ulong start;

	if (send)
		writel(*val, priv->base + SPI_TX);
	writel(cr | CR_GO, priv->base + SPI_CR);
	start = get_timer(0);
	while (!(readl(priv->base + SPI_SR) & SR_DONE)) {
		if (get_timer(start) > SPI_TIMEOUT_MS)
			return -ETIMEDOUT;
	}
	writel(cr, priv->base + SPI_CR);
	*val = readl(priv->base + SPI_RX);

	return 0;
}

static int gx6605s_spi_xfer(struct udevice *dev, unsigned int bitlen,
			    const void *dout, void *din, unsigned long flags)
{
	struct gx6605s_spi_priv *priv = dev_get_priv(dev_get_parent(dev));
	const u8 *tx = dout;
	u8 *rx = din;
	unsigned int len = bitlen / 8;
	u32 cr;
	int ret = 0;

	if (bitlen % 8)
		return -EINVAL;

	cr = readl(priv->base + SPI_CR);
	if (flags & SPI_XFER_BEGIN) {
		cr = (cr & ~CR_CSPOL) | CR_CSFORCE | CR_CSEN;
		writel(cr, priv->base + SPI_CR);
	}

	while (len) {
		/* whole words where possible; full duplex goes byte by byte */
		unsigned int n = (len >= 4 && !(tx && rx)) ? 4 : 1;
		u32 width = (n - 1) << CR_WIDTH_SHIFT;
		u32 val = 0xffffffff;

		if ((cr & CR_WIDTH_MASK) != width) {
			cr = (cr & ~CR_WIDTH_MASK) | width;
			writel(cr, priv->base + SPI_CR);
		}
		if (tx)
			val = n == 4 ? get_unaligned_be32(tx) : *tx;
		/* receive-only: the controller clocks out the latched TX word */
		ret = gx6605s_spi_transfer(priv, cr, tx || !rx, &val);
		if (ret)
			break;
		if (rx) {
			if (n == 4)
				put_unaligned_be32(val, rx);
			else
				*rx = val;
			rx += n;
		}
		if (tx)
			tx += n;
		len -= n;
	}

	if ((flags & SPI_XFER_END) || ret) {
		cr &= ~(CR_CSPOL | CR_CSFORCE | CR_CSEN);
		writel(cr, priv->base + SPI_CR);
	}

	return ret;
}

static int gx6605s_spi_claim_bus(struct udevice *dev)
{
	struct gx6605s_spi_priv *priv = dev_get_priv(dev_get_parent(dev));

	writel(CR_DEFAULT, priv->base + SPI_CR);

	return 0;
}

static int gx6605s_spi_release_bus(struct udevice *dev)
{
	return 0;
}

/* the clock divider stays at the vendor value; only mode 0 is used */
static int gx6605s_spi_set_speed(struct udevice *bus, uint speed)
{
	return 0;
}

static int gx6605s_spi_set_mode(struct udevice *bus, uint mode)
{
	return 0;
}

static int gx6605s_spi_probe(struct udevice *bus)
{
	struct gx6605s_spi_priv *priv = dev_get_priv(bus);

	priv->base = dev_remap_addr(bus);
	if (!priv->base)
		return -EINVAL;
	writel(CR_DEFAULT, priv->base + SPI_CR);

	return 0;
}

static const struct dm_spi_ops gx6605s_spi_ops = {
	.claim_bus	= gx6605s_spi_claim_bus,
	.release_bus	= gx6605s_spi_release_bus,
	.xfer		= gx6605s_spi_xfer,
	.set_speed	= gx6605s_spi_set_speed,
	.set_mode	= gx6605s_spi_set_mode,
};

static const struct udevice_id gx6605s_spi_ids[] = {
	{ .compatible = "nationalchip,gx6605s-spi" },
	{ }
};

U_BOOT_DRIVER(gx6605s_spi) = {
	.name		= "gx6605s_spi",
	.id		= UCLASS_SPI,
	.of_match	= gx6605s_spi_ids,
	.ops		= &gx6605s_spi_ops,
	.priv_auto	= sizeof(struct gx6605s_spi_priv),
	.probe		= gx6605s_spi_probe,
};
