// SPDX-License-Identifier: GPL-2.0+
/*
 * GX6605S SoC setup that the vendor loader's second stage used to do and
 * that Linux and U-Boot's drivers rely on: the full clock tree, USB PHY,
 * demodulator ADC, video DAC trim (from OTP), TS ports, pin multiplexing,
 * default GPIOs and the video DACs.
 *
 * Ported register for register from the recreated gxloader (arch_init():
 * gx_setup_pll_full_controller, gx_ts_config x2, board_init: gpio_init +
 * mulpin_init, gx_video_dac_init), which is what runs on the box today.
 */

#include <linux/delay.h>
#include <linux/kernel.h>
#include <linux/types.h>
#include "gx6605s.h"

#define SEL		GX_REG(0x30a170)
#define SEL2		GX_REG(0x30a174)
#define DIV		GX_REG(0x30a024)
#define DIV2		GX_REG(0x30a178)
#define R17C		GX_REG(0x30a17c)
#define ADC		GX_REG(0x30a200)
#define CHIP_OPTION	GX_REG(0xf8000c)	/* bits 13:11 select the USB PHY variant */

#define CFG_USB_CONFIG	0x100
#define CFG_USB1_CONFIG	0x104
#define CFG_USB2_CONFIG	0x108
#define CFG_USB3_CONFIG	0x10c
#define CFG_SOURCE_SEL2	0x174

#define PINMUX_A	0x30a13c
#define PINMUX_CTRL	0x30a14c

/* DTO = fixed-point divider of the 1188 MHz PLL (vendor DTO_Config) */
static void dto_set(unsigned int dto, u32 div)
{
	volatile u32 *p = &GX_REG(0x30a028 + 4 * (dto - 1));

	*p = 1 << 31;
	*p = 0;
	*p = 1 << 31;
	*p = (1 << 31) | div;
	*p = (1 << 31) | (1 << 30) | div;
	*p = (1 << 31) | (1 << 30) | div;
	*p = (1 << 31) | div;
}

/* one OTP byte (vendor gx_otp_read, hardware path only) */
static u8 otp_read(unsigned int addr)
{
	u8 v;

	GX_REG(0xf80004) |= 1;
	while (!(GX_REG(0xf80008) & (1 << 10)))
		;
	while (GX_REG(0xf80008) & (1 << 8))
		;
	GX_REG(0xf80000) = ((addr & 0x7ff) << 3) | (1 << 14);
	udelay(64);
	GX_REG(0xf80000) &= ~(1 << 14);
	while (!(GX_REG(0xf80008) & (1 << 9)))
		;
	v = GX_REG(0xf80008);
	GX_REG(0xf80000) = 0;
	return v;
}

static void usb_init(void)
{
	static const u16 phy_cfg[][2] = {
		{ 0x00, 0x1c }, { 0x0c, 0 }, { 0x10, 0xe2 }, { 0x14, 0x9f },
		{ 0x18, 0xcd }, { 0x24, 0xcc }, { 0x28, 2 },
	};
	unsigned int i, port;

	if ((CHIP_OPTION >> 11) & 7) {
		for (port = 0; port < 2; port++) {
			u32 b = 0x4340000 + port * 0x400;

			GX_REG(b + 0x00) = 0x1c;
			GX_REG(b + 0x08) = 0x7c;
			GX_REG(b + 0x14) = 0xac;
			GX_REG(b + 0x18) = 5;
		}
	} else {
		for (port = 0; port < 2; port++) {
			u32 b = 0x4300000 + port * 0x40;

			for (i = 0; i < ARRAY_SIZE(phy_cfg); i++) {
				GX_REG(b + phy_cfg[i][0]) = phy_cfg[i][1];
				if (i == 4)
					GX_REG(b + 0x1c) &= ~(1 << 1);
			}
		}
	}

	GX_REG(0x30a17c) &= ~(1 << 31);
	GX_REG(0x30a17c) |= 1 << 31;
	GX_REG(0x30a17c) &= ~(0x3f << 24);
	GX_REG(0x30a17c) |= 3 << 24;
	GX_REG(0x30a17c) &= ~(1 << 30);
	GX_REG(0x30a17c) |= 1 << 30;
	GX_REG(0x30a000 + CFG_SOURCE_SEL2) |= 0x1f;
	GX_REG(0x30a000 + CFG_USB_CONFIG) |= (1 << 25) | (1u << 31) | (0x20 << 8) |
					     (0x20 << 20) | (0xf << 16);
	GX_REG(0x30a000 + CFG_USB3_CONFIG) |= 1 << 25;

	/* suspend, PHY reset, release, resume; then once more without resume */
	for (i = 0; i < 2; i++) {
		GX_REG(0x30a000 + CFG_USB1_CONFIG) &= ~((1 << 10) | (1 << 26));
		GX_REG(0x30a000 + CFG_USB2_CONFIG) &= ~(1 << 26);
		GX_REG(0x30a000 + CFG_USB1_CONFIG) |= (1 << 12) | (1 << 28);
		GX_REG(0x30a000 + CFG_USB2_CONFIG) |= 1 << 28;
		GX_REG(0x30a000 + CFG_USB1_CONFIG) &= ~((1 << 12) | (1 << 28));
		GX_REG(0x30a000 + CFG_USB2_CONFIG) &= ~(1 << 28);
		if (i == 0) {
			GX_REG(0x30a000 + CFG_USB1_CONFIG) |= (1 << 10) | (1 << 26);
			GX_REG(0x30a000 + CFG_USB2_CONFIG) |= 1 << 26;
		}
	}
}

static void clocks_full(void)
{
	static const struct { u8 dto; u32 div, sel; } dto_table[] = {
		{ 7, 0x08000000, 1 << 16 }, { 8, 0x091ab875, 1 << 17 },
		{ 9, 0x05d1745d, 1 << 18 }, { 3, 0x0a9ce01c, 1 << 12 },
		{ 4, 0x08000000, 1 << 13 }, { 6, 0x0cc48677, 1 << 15 },
		{ 1, 0x04a7904a, 1 << 1 },  { 2, 0x04a7904a, 1 << 1 },
		{ 5, 0x08000000, 1 << 14 },
	};
	unsigned int i;
	u8 trim;

	for (i = 0; i < ARRAY_SIZE(dto_table); i++) {
		dto_set(dto_table[i].dto, dto_table[i].div);
		SEL |= dto_table[i].sel;
	}

	if ((CHIP_OPTION >> 11) & 7) {
		dto_set(13, 0x0aaaaaaa);
		SEL2 |= (1 << 23) | (1 << 22);
	}

	SEL |= 1 << 15;
	DIV &= ~(1u << 31);
	DIV |= 1u << 31;
	DIV &= ~(0x3f << 23);
	DIV |= 7 << 23;
	DIV &= ~(1 << 30);
	DIV |= 1 << 30;

	SEL |= 1 << 0;
	R17C &= ~(1 << 7);
	R17C |= 1 << 7;
	R17C &= ~0x3f;
	R17C |= 19;
	R17C &= ~(1 << 6);
	R17C |= 1 << 6;

	SEL |= 1 << 2;
	GX_REG(0x30a018) |= 1 << 30;
	DIV &= ~(1 << 6);
	DIV |= 1 << 6;
	DIV &= ~0x3f;
	DIV |= 7;
	DIV &= ~(1 << 7);
	DIV |= 1 << 7;

	DIV &= ~(1 << 20);
	DIV |= 1 << 20;
	DIV &= ~(0x3f << 12);
	DIV |= 42 << 12;
	DIV &= ~(1 << 19);
	DIV |= 1 << 19;

	SEL |= 1 << 5;
	SEL &= ~(1 << 6);
	DIV &= ~(7 << 8);
	DIV |= 5 << 8;
	DIV &= ~(1 << 11);
	DIV |= 1 << 11;

	SEL2 &= ~(3 << 26);
	SEL2 |= 3 << 26;
	SEL2 &= ~(1 << 25);
	SEL2 |= 1 << 25;
	SEL2 |= 1 << 5;
	SEL2 &= ~(1 << 6);

	/* video DAC trim: OTP byte 0x103, bit 7 = valid */
	SEL |= 1 << 8;
	trim = otp_read(0x103);
	if (trim & 0x80) {
		trim &= 0x3f;
		GX_REG(0x4800130) = (trim << 24) | (trim << 16) | (trim << 8) | trim;
	} else {
		GX_REG(0x4800130) = 0x23232323;
	}

	SEL2 |= (1 << 11) | (1 << 14);
	R17C &= ~(1 << 15);
	R17C |= 1 << 15;
	R17C &= ~(0x3f << 8);
	R17C |= 3 << 8;
	R17C &= ~(1 << 14);
	R17C |= 1 << 14;

	SEL2 |= (1 << 21) | (1 << 20);
	DIV2 &= ~(1 << 12);
	DIV2 |= 1 << 12;
	DIV2 &= ~(0x3f << 4);
	DIV2 |= 9 << 4;
	DIV2 &= ~(1 << 11);
	DIV2 |= 1 << 11;

	SEL |= 1 << 30;
	DIV2 &= ~(1 << 21);
	DIV2 |= 1 << 21;
	DIV2 &= ~(0x3f << 13);
	DIV2 |= 8 << 13;
	DIV2 &= ~(1 << 20);
	DIV2 |= 1 << 20;

	SEL |= 1 << 29;
	DIV2 &= ~(1 << 30);
	DIV2 |= 1 << 30;
	DIV2 &= ~(0x3f << 22);
	DIV2 |= 4 << 22;
	DIV2 &= ~(1 << 29);
	DIV2 |= 1 << 29;

	SEL |= 1 << 27;
	SEL2 |= 1 << 10;
	SEL |= 1u << 31;

	/* demodulator ADC */
	ADC &= ~(0xff << 10);
	ADC |= 0x80 << 10;
	ADC &= ~(0x1f << 2);
	ADC |= 6 << 2;
	ADC &= ~(0x1f << 24);
	ADC |= 0x1d << 24;
	ADC |= 7u << 29;
	ADC &= ~((3 << 18) | (1 << 8));
	ADC |= 1 << 8;
	ADC &= ~(3 << 22);
	ADC &= ~(1 << 29);
	ADC |= 1 << 29;
	ADC |= 3 << 18;
	ADC |= (1 << 7) | (1 << 20);

	GX_REG(0x30a1f0) &= ~(1 << 0);
	GX_REG(0x30a1f0) |= 1 << 1;
	GX_REG(0x30a1f0) &= ~(7 << 4);
	GX_REG(0x30a1f0) &= ~(0xf << 8);
	GX_REG(0x30aa04) |= 1 << 28;
	GX_REG(0x30aa04) &= ~(1 << 27);

	/* analog output registers of both video outputs */
	GX_REG(0x48040cc) = 0;
	GX_REG(0x48040dc) = 0;
	GX_REG(0x49040cc) = 0;
	GX_REG(0x49040dc) = 0;

	usb_init();
}

/*
 * TS ports 1 and 2 disabled, serial mode (vendor gx_ts_config(n, 0, ...,
 * 1)): polarity bits as for clk/valid/sync polarity 0. Linux's demux
 * driver reconfigures the port it uses.
 */
static void ts_ports_off(void)
{
	volatile u32 *cfg = &GX_REG(0x40036d4);

	*cfg &= ~(1 << 9);
	*cfg |= (1 << 1) | (1 << 13);
	*cfg &= ~(1 << 5);
	*cfg &= ~(1 << 10);
	*cfg |= (1 << 2) | (1 << 14);
	*cfg &= ~(1 << 6);
}

/* pin multiplexing: chip pin, select bits (PINMUX_A.. bit numbers), function */
static const struct { u8 pin, sel0, sel1, sel2, fun; } pinmux_table[] = {
	{ 4, 0, 44, 0xff, 0 },    { 5, 1, 45, 0xff, 0 },    { 6, 2, 46, 0xff, 0 },
	{ 7, 3, 47, 0xff, 0 },    { 8, 4, 48, 0xff, 0 },    { 26, 5, 32, 64, 1 },
	{ 27, 6, 33, 65, 0 },     { 28, 7, 34, 66, 1 },     { 29, 8, 35, 67, 1 },
	{ 31, 9, 36, 68, 0 },     { 32, 10, 37, 69, 1 },    { 33, 11, 38, 0xff, 0 },
	{ 34, 12, 39, 0xff, 0 },  { 35, 13, 40, 0xff, 0 },  { 54, 14, 51, 0xff, 0 },
	{ 55, 15, 52, 0xff, 0 },  { 56, 16, 41, 0xff, 0 },  { 57, 17, 42, 0xff, 0 },
	{ 126, 18, 49, 0xff, 0 }, { 127, 19, 50, 0xff, 0 }, { 128, 20, 43, 0xff, 0 },
};

static void pinmux_set(u8 sel, unsigned int val)
{
	volatile u32 *reg;

	if (sel == 0xff || sel >= 128)
		return;
	reg = &GX_REG(PINMUX_A + 4 * (sel / 32));
	if (val)
		*reg |= 1u << (sel % 32);
	else
		*reg &= ~(1u << (sel % 32));
}

static void pinmux_init(void)
{
	unsigned int i;
	bool pin126 = false, pin127 = false;

	for (i = 0; i < ARRAY_SIZE(pinmux_table); i++) {
		u8 fun = pinmux_table[i].fun;

		pinmux_set(pinmux_table[i].sel0, fun & 1);
		pinmux_set(pinmux_table[i].sel1, (fun >> 1) & 1);
		pinmux_set(pinmux_table[i].sel2, (fun >> 2) & 1);
		if (pinmux_table[i].pin == 126 && fun == 2)
			pin126 = true;
		if (pinmux_table[i].pin == 127 && fun == 2)
			pin127 = true;
	}
	if (pin126 && pin127)
		GX_REG(PINMUX_CTRL) |= 1 << 27;
}

/* the vendor board table: GPIO 5 output low, GPIO 10 output high (LNB supply) */
static void gpio_defaults(void)
{
	GX_REG(0x305000) |= (1 << 5) | (1 << 10);	/* direction: output */
	GX_REG(0x30500c) = 1 << 5;			/* clear */
	GX_REG(0x305008) = 1 << 10;			/* set */
}

static void video_dac_init(void)
{
	GX_REG(0x4904000) &= ~(0x1f << 25);		/* gain 0 */
	GX_REG(0x4904000) &= ~(0x1f << 17);
	GX_REG(0x4804000) &= ~(0x1f << 25);		/* gain 0 */
	GX_REG(0x4804070) &= ~(0xff << 16);
	GX_REG(0x4804070) |= 0x10 << 16;
	GX_REG(0x4800140) = 0;
	GX_REG(0x4800144) = 0;
	GX_REG(0x4800148) = 0x10000;
	GX_REG(0x480014c) = 0;
}

void gx6605s_soc_init(void)
{
	clocks_full();
	ts_ports_off();
	gpio_defaults();
	pinmux_init();
	video_dac_init();
}
