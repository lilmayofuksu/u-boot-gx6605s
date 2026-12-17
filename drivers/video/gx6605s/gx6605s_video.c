// SPDX-License-Identifier: GPL-2.0+
/*
 * NationalChip GX6605S video output: 1920x1080p60 on HDMI (DVI mode), with
 * a 1920x1080 RGB565 framebuffer on the VPU's OSD layer.
 *
 * The framebuffer is the one Linux's simple-framebuffer takes over (phys
 * 0x13a00000, region head at 0x13df5000, both reserved no-map in the
 * kernel's device tree), so the picture stays up from U-Boot into Linux.
 *
 * The video-source bring-up is the recreated gxloader's gx_vpu.c write for
 * write (itself the box's own Redline loader sequence); the OSD setup is
 * its bootusb handoff_osd_console().
 *
 * The HDMI transmitter is a DesignWare HDMI TX driven by U-Boot's dw_hdmi
 * core: byte registers on a 4-byte stride, the vendor's sequence for its
 * TSMC 40G Gen2 PHY, YCbCr 4:4:4 in from the VPU, RGB out, DVI mode.
 */

#include <dm.h>
#include <dw_hdmi.h>
#include <log.h>
#include <media_bus_format.h>
#include <time.h>
#include <video.h>
#include <asm/io.h>
#include <linux/delay.h>
#include <linux/string.h>

#define XRES			1920
#define YRES			1080
#define FB_PHYS			0x13a00000
#define FB_SIZE			(XRES * YRES * 2)	/* 0x3f4800 */
#define OSD_HEAD_PHYS		0x13df5000		/* first page after the fb */

/* registers, through the uncached SSEG1 window */
#define GCTL(off)		(0xa030a000 + (off))
#define MPEG_CLD_RST0		GCTL(0x000)
#define MPEG_HOT_RST0		GCTL(0x00c)
#define CLOCK_DIV_CONFIG0	GCTL(0x024)
#define SOURCE_SEL0		GCTL(0x170)
#define SOURCE_SEL1		GCTL(0x174)

#define VPU(off)		(0xa4800000 + (off))
#define VPU_PIC_CTRL		VPU(0x040)
#define VPU_OSD_CTRL		VPU(0x090)
#define VPU_OSD_FIRST_HEAD	VPU(0x094)
#define VPU_OSD_VIEW_SIZE	VPU(0x098)
#define VPU_OSD_ZOOM		VPU(0x09c)
#define VPU_OSD_PHASE_0		VPU(0x0a8)
#define VPU_OSD_POSITION	VPU(0x0ac)
#define VPU_SYS_PARA		VPU(0x0e8)
#define VPU_BUFF_CTRL2		VPU(0x0f0)
#define VPU_EMPTY_GATE_1	VPU(0x0f4)
#define VPU_DAC_MODE		VPU(0x134)
#define VPU_DAC_ENABLE		VPU(0x138)

#define VOUT_CTRL		VPU(0x4000)
#define VOUT_KICK		VPU(0x4004)
#define VOUT_CLK_CTRL		VPU(0x4070)

#define SVPU(off)		(0xa4900000 + (off))
#define SVPU_BUF(n)		SVPU((n) * 0x18)
#define SVPU_CAP_CTRL		SVPU(0x050)
#define SVPU_REG_68		SVPU(0x068)
#define SVPU_ZOOM_PHASE		SVPU(0x074)
#define SVPU_LATCH		SVPU(0x078)
#define SVPU_DISP_REQ_BLOCK	SVPU(0x080)
#define SVPU_DISP_CTRL		SVPU(0x084)
#define SVPU_FRAME_MODE		SVPU(0x090)
/* the SVPU capture buffer the box's loader uses (kept off-limits for Linux) */
#define SVPU_FB_BASE		0x93ed0000

#define OSD_CTRL_EN		BIT(0)
#define OSD_CTRL_ZOOM_MODE_EN_IPS BIT(25)	/* true-colour formats */
#define OSD_CTRL_ANTI_FLICKER	BIT(29)
#define OSD_CTRL_ZOOM_MODE	BIT(31)
#define BYTESEQ_CDAB_GHEF	4		/* what the OSD uses for 16 bpp */

static inline u32 vrd(u32 a)			{ return readl((void *)a); }
static inline void vwr(u32 a, u32 v)		{ writel(v, (void *)a); }
static inline void vset(u32 a, u32 set)		{ vwr(a, vrd(a) | set); }
static inline void vclr(u32 a, u32 clr)		{ vwr(a, vrd(a) & ~clr); }
static inline void vrmw(u32 a, u32 clr, u32 set) { vwr(a, (vrd(a) & ~clr) | set); }

static void svpu_latch_pulse(void)
{
	vwr(SVPU_LATCH, 1);
	vwr(SVPU_LATCH, 0);
}

/* ---- HDMI transmitter (DesignWare HDMI TX at 0x04f00000) ---- */

#define HDMI_BASE		0xa4f00000	/* byte registers, 4-byte stride */
#define PHY_I2C_SLAVE		0x69
#define PHY_LOCK_TIMEOUT_MS	100

struct gx6605s_video_priv {
	struct dw_hdmi hdmi;
};

static void gx6605s_hdmi_write(struct dw_hdmi *hdmi, u8 val, int offset)
{
	writeb(val, (void *)(hdmi->ioaddr + (offset << 2)));
}

static u8 gx6605s_hdmi_read(struct dw_hdmi *hdmi, int offset)
{
	return readb((void *)(hdmi->ioaddr + (offset << 2)));
}

static void gx6605s_hdmi_mod(struct dw_hdmi *hdmi, int offset, u8 mask, u8 val)
{
	u8 v = gx6605s_hdmi_read(hdmi, offset);

	gx6605s_hdmi_write(hdmi, (v & ~mask) | (val & mask), offset);
}

/* one 16-bit PHY register through the core's PHY I2C master */
static void gx6605s_hdmi_phy_write(struct dw_hdmi *hdmi, u8 addr, u16 data)
{
	udelay(100);
	gx6605s_hdmi_write(hdmi, addr, HDMI_PHY_I2CM_ADDRESS_ADDR);
	gx6605s_hdmi_write(hdmi, data >> 8, HDMI_PHY_I2CM_DATAO_1_ADDR);
	gx6605s_hdmi_write(hdmi, data & 0xff, HDMI_PHY_I2CM_DATAO_0_ADDR);
	gx6605s_hdmi_mod(hdmi, HDMI_PHY_I2CM_OPERATION_ADDR,
			 HDMI_PHY_I2CM_OPERATION_ADDR_WRITE,
			 HDMI_PHY_I2CM_OPERATION_ADDR_WRITE);
}

/* PLL settings per pixel clock: MPLL control, current, GMP (vendor values) */
static const struct {
	uint pixclk;
	u16 cpce, curr, gmp;
} gx6605s_hdmi_phy_pll[] = {
	{  27000000, 0x01e0, 0x091c, 0x0000 },
	{  74250000, 0x0140, 0x06dc, 0x0005 },
	{ 148500000, 0x00a0, 0x06dc, 0x000a },
};

/* the TSMC 40G 1.8 V Gen2 PHY, as the vendor's phy_Configure() sets it up */
static int gx6605s_hdmi_phy_set(struct dw_hdmi *hdmi, uint pixclk)
{
	ulong start;
	int i;

	for (i = 0; i < ARRAY_SIZE(gx6605s_hdmi_phy_pll); i++)
		if (gx6605s_hdmi_phy_pll[i].pixclk == pixclk)
			break;
	if (i == ARRAY_SIZE(gx6605s_hdmi_phy_pll))
		return -EINVAL;

	/* power down, reset (active high on Gen2), test clear, I2C address */
	gx6605s_hdmi_mod(hdmi, HDMI_PHY_CONF0, HDMI_PHY_CONF0_GEN2_TXPWRON_MASK, 0);
	gx6605s_hdmi_mod(hdmi, HDMI_PHY_CONF0, HDMI_PHY_CONF0_GEN2_PDDQ_MASK,
			 HDMI_PHY_CONF0_GEN2_PDDQ_MASK);
	gx6605s_hdmi_mod(hdmi, HDMI_MC_PHYRSTZ, 0x01, 0x01);
	gx6605s_hdmi_mod(hdmi, HDMI_MC_PHYRSTZ, 0x01, 0x00);
	gx6605s_hdmi_mod(hdmi, HDMI_MC_HEACPHY_RST, 0x01, 0x01);
	gx6605s_hdmi_mod(hdmi, HDMI_PHY_TST0, HDMI_PHY_TST0_TSTCLR_MASK,
			 HDMI_PHY_TST0_TSTCLR_MASK);
	gx6605s_hdmi_mod(hdmi, HDMI_PHY_I2CM_SLAVE_ADDR, 0x7f, PHY_I2C_SLAVE);
	gx6605s_hdmi_mod(hdmi, HDMI_PHY_TST0, HDMI_PHY_TST0_TSTCLR_MASK, 0);

	gx6605s_hdmi_phy_write(hdmi, 0x1e, 0x0070);
	gx6605s_hdmi_phy_write(hdmi, 0x13, 0x0800);
	gx6605s_hdmi_phy_write(hdmi, 0x19, 0x0006);
	gx6605s_hdmi_phy_write(hdmi, 0x17, 0x0004);
	gx6605s_hdmi_phy_write(hdmi, 0x05, 0x8000);
	gx6605s_hdmi_phy_write(hdmi, 0x06, gx6605s_hdmi_phy_pll[i].cpce);
	gx6605s_hdmi_phy_write(hdmi, 0x10, gx6605s_hdmi_phy_pll[i].curr);
	gx6605s_hdmi_phy_write(hdmi, 0x15, gx6605s_hdmi_phy_pll[i].gmp);
	gx6605s_hdmi_phy_write(hdmi, 0x09, 0x8009);
	gx6605s_hdmi_phy_write(hdmi, 0x0e, 0x0210);

	/* hot-plug/RX sense on, power up */
	gx6605s_hdmi_mod(hdmi, HDMI_PHY_CONF0, 0x04, 0x04);
	gx6605s_hdmi_mod(hdmi, HDMI_PHY_CONF0, HDMI_PHY_CONF0_GEN2_TXPWRON_MASK,
			 HDMI_PHY_CONF0_GEN2_TXPWRON_MASK);
	gx6605s_hdmi_mod(hdmi, HDMI_PHY_CONF0, HDMI_PHY_CONF0_GEN2_PDDQ_MASK, 0);

	start = get_timer(0);
	while (!(gx6605s_hdmi_read(hdmi, HDMI_PHY_STAT0) & 0x01)) {
		if (get_timer(start) > PHY_LOCK_TIMEOUT_MS) {
			log_warning("HDMI PHY PLL did not lock\n");
			return -ETIMEDOUT;
		}
	}

	return 0;
}

static const struct dw_hdmi_phy_ops gx6605s_hdmi_phy_ops = {
	.phy_set = gx6605s_hdmi_phy_set,
};

/*
 * CEA mode 16, 1920x1080p60, with the sync polarities the vendor programs
 * (active low, which is what the VPU drives). DVI mode: HDMI mode (data
 * islands, AVI InfoFrame) made a monitor lose sync with the vendor code.
 */
static const struct display_timing gx6605s_1080p60 = {
	.pixelclock	= { .typ = 148500000 },
	.hactive	= { .typ = 1920 },
	.hfront_porch	= { .typ = 88 },
	.hsync_len	= { .typ = 44 },
	.hback_porch	= { .typ = 148 },
	.vactive	= { .typ = 1080 },
	.vfront_porch	= { .typ = 4 },
	.vsync_len	= { .typ = 5 },
	.vback_porch	= { .typ = 36 },
	.flags		= DISPLAY_FLAGS_HSYNC_LOW | DISPLAY_FLAGS_VSYNC_LOW,
	.hdmi_monitor	= false,
};

static int gx6605s_hdmi_enable(struct gx6605s_video_priv *priv)
{
	struct dw_hdmi *hdmi = &priv->hdmi;

	hdmi->ioaddr = HDMI_BASE;
	hdmi->write_reg = gx6605s_hdmi_write;
	hdmi->read_reg = gx6605s_hdmi_read;
	hdmi->ops = &gx6605s_hdmi_phy_ops;
	hdmi->hdmi_data.enc_in_bus_format = MEDIA_BUS_FMT_YUV8_1X24;
	hdmi->hdmi_data.enc_out_bus_format = MEDIA_BUS_FMT_RGB888_1X24;

	dw_hdmi_init(hdmi);
	return dw_hdmi_enable(hdmi, &gx6605s_1080p60);
}

/* VOUT/DVE timing, clocks, resets, HDMI TX, video DAC and SVPU fetch */
static void gx6605s_vpu_1080p60(struct gx6605s_video_priv *priv)
{
	int ret;
	u32 keep, fb;
	int k;

	keep = vrd(VOUT_CTRL) & 0x3e000000;
	vwr(VOUT_CTRL, 0xe);
	vrmw(VOUT_CTRL, 0x000e0000, BIT(17) | BIT(18));
	vrmw(VOUT_CTRL, 0x3e000000, keep);
	vset(VOUT_CTRL, BIT(31));
	vset(VOUT_CLK_CTRL, BIT(3) | BIT(4));

	vrmw(VPU_EMPTY_GATE_1, 0x00ff0000, 0x18 << 16);

	vclr(SOURCE_SEL0, BIT(5));
	vclr(CLOCK_DIV_CONFIG0, BIT(7));
	vset(CLOCK_DIV_CONFIG0, BIT(6));
	vclr(CLOCK_DIV_CONFIG0, 0x3f);
	vset(CLOCK_DIV_CONFIG0, 7);
	vset(CLOCK_DIV_CONFIG0, BIT(7));
	vclr(CLOCK_DIV_CONFIG0, BIT(7));
	vset(SOURCE_SEL0, BIT(5));

	vclr(CLOCK_DIV_CONFIG0, BIT(8));
	vclr(CLOCK_DIV_CONFIG0, BIT(9));
	vclr(CLOCK_DIV_CONFIG0, BIT(10));
	vclr(CLOCK_DIV_CONFIG0, BIT(11));
	vset(CLOCK_DIV_CONFIG0, BIT(11));

	vset(SOURCE_SEL1, BIT(25) | BIT(26));

	vset(MPEG_HOT_RST0, BIT(28));
	vclr(MPEG_HOT_RST0, BIT(28));
	udelay(20000);
	vset(MPEG_CLD_RST0, BIT(7));
	udelay(2000);
	vclr(MPEG_CLD_RST0, BIT(7));
	udelay(2000);

	vwr(VOUT_KICK, 0x5a);

	ret = gx6605s_hdmi_enable(priv);
	if (ret)
		log_warning("HDMI: %d\n", ret);

	vwr(VPU_DAC_MODE, 0x1f);
	vwr(SVPU_DISP_REQ_BLOCK, 0xffff0000);
	vwr(VPU_DAC_ENABLE, 1);
	vset(SVPU_CAP_CTRL, BIT(8) | BIT(9));
	vwr(SVPU_ZOOM_PHASE, 0x23);

	vwr(SVPU_LATCH, 0);
	vwr(SVPU_LATCH, 1);
	vwr(SVPU_LATCH, 0);
	vwr(SVPU_LATCH, 1);
	vwr(SVPU_LATCH, 0);

	/* 0x80000000 + 0x93ed0000 wraps to phys 0x13ed0000, as in the original */
	fb = SVPU_FB_BASE;
	for (k = 0; k < 3; k++) {
		vwr(SVPU_BUF(k) + 0x00, 0x80000000u + fb);
		vwr(SVPU_BUF(k) + 0x04, 0x800002d0u + fb);
		vwr(SVPU_BUF(k) + 0x08, 0x80065400u + fb);
		vwr(SVPU_BUF(k) + 0x0c, 0x800656d0u + fb);
	}

	vclr(SVPU_CAP_CTRL, 1);
	vclr(SVPU_DISP_CTRL, BIT(31));
	svpu_latch_pulse();

	vrmw(SVPU_CAP_CTRL, 0x1f000000, 1 << 24);
	svpu_latch_pulse();

	vset(SVPU_CAP_CTRL, BIT(31));
	svpu_latch_pulse();

	vclr(SVPU_CAP_CTRL, BIT(1));

	vrmw(SVPU_DISP_REQ_BLOCK, 0x07ff0000, BIT(25));
	vrmw(SVPU_REG_68, 0x07ff0000, BIT(25));

	vset(SVPU_FRAME_MODE, 1);
	svpu_latch_pulse();
}

static u32 hswap(u32 v)
{
	return (v << 16) | (v >> 16);
}

/*
 * The OSD layer: one region covering the screen, RGB565 (colour type 6),
 * no anti-flicker filter (a vertical blur meant for interlaced SD). For
 * 16 bpp the VPU fetches with byte sequence CDAB_GHEF, which also applies
 * to the region head, so its words are stored halfword-swapped.
 */
static void gx6605s_osd_rgb565(void)
{
	u32 *head = (u32 *)(0xa0000000 | OSD_HEAD_PHYS);
	u32 v, req;

	vclr(VPU_PIC_CTRL, 1);		/* the picture (logo) layer: off */
	vclr(VPU_OSD_CTRL, OSD_CTRL_EN);
	memset((void *)(0xa0000000 | FB_PHYS), 0, FB_SIZE);

	/* CTRL, CLUT, x range, y range, data, next (self), end + stride */
	writel(hswap((6 << 10) | (0x7f << 16) | BIT(23)), &head[0]);
	writel(0, &head[1]);
	writel(hswap((XRES - 1) << 16), &head[2]);
	writel(hswap((YRES - 1) << 16), &head[3]);
	writel(hswap(FB_PHYS), &head[4]);
	writel(hswap(OSD_HEAD_PHYS), &head[5]);
	writel(hswap(BIT(31) | XRES), &head[6]);

	v = vrd(VPU_SYS_PARA);
	v &= ~((0x3 << 20) | BIT(28) | (0x7 << 12));
	v |= ((BYTESEQ_CDAB_GHEF & 3) << 20) | ((BYTESEQ_CDAB_GHEF >> 2) << 28) |
	     ((BYTESEQ_CDAB_GHEF & 7) << 12);
	vwr(VPU_SYS_PARA, v);

	/* fetch request length: line bytes / 4, multiple of 128, 128..896 */
	req = clamp(XRES * 2 / 4 / 128 * 128, 128, 896);
	vrmw(VPU_BUFF_CTRL2, 0x7ff, req);

	vwr(VPU_OSD_POSITION, 0);
	vwr(VPU_OSD_VIEW_SIZE, (YRES << 16) | XRES);
	vwr(VPU_OSD_ZOOM, 0x10001000);		/* 1:1 */
	vwr(VPU_OSD_PHASE_0, 0x0000ff00);	/* no vertical filter */
	vrmw(VPU_OSD_CTRL, OSD_CTRL_ANTI_FLICKER,
	     OSD_CTRL_ZOOM_MODE_EN_IPS | OSD_CTRL_ZOOM_MODE);
	vwr(VPU_OSD_FIRST_HEAD, OSD_HEAD_PHYS);
	vset(VPU_OSD_CTRL, OSD_CTRL_EN);
}

static int gx6605s_video_probe(struct udevice *dev)
{
	struct video_priv *uc_priv = dev_get_uclass_priv(dev);

	gx6605s_vpu_1080p60(dev_get_priv(dev));
	gx6605s_osd_rgb565();

	uc_priv->xsize = XRES;
	uc_priv->ysize = YRES;
	uc_priv->bpix = VIDEO_BPP16;
	/* the console draws into the cached view; sync writes it back */
	video_set_flush_dcache(dev, true);

	return 0;
}

static int gx6605s_video_bind(struct udevice *dev)
{
	struct video_uc_plat *plat = dev_get_uclass_plat(dev);

	/* fixed, not allocated: Linux finds the console here */
	plat->base = (ulong)phys_to_virt(FB_PHYS);
	plat->size = FB_SIZE;

	return 0;
}

static const struct udevice_id gx6605s_video_ids[] = {
	{ .compatible = "nationalchip,gx6605s-video" },
	{ }
};

U_BOOT_DRIVER(gx6605s_video) = {
	.name		= "gx6605s_video",
	.id		= UCLASS_VIDEO,
	.of_match	= gx6605s_video_ids,
	.bind		= gx6605s_video_bind,
	.probe		= gx6605s_video_probe,
	.priv_auto	= sizeof(struct gx6605s_video_priv),
};
