// SPDX-License-Identifier: GPL-2.0+
/*
 * NationalChip GX6605S SPL: the first stage the boot ROM runs from SRAM.
 *
 * It must fit in what the ROM copies (about 3.8 KiB), so it uses no U-Boot
 * libraries: clocks and DDR2 exactly as the vendor loader's stage 1 sets
 * them up on this box, then U-Boot proper is read from SPI flash into DRAM
 * and started. Progress goes out on the GX UART (0x400000) as single
 * characters: S (start), P (PLLs), D (DDR2 ready), L (loaded).
 */

#include <linux/kernel.h>
#include <linux/types.h>
#include "ddr_tables.h"

#define REG(a)			(*(volatile u32 *)(a))

/* physical addresses (MMU off) */
#define CFG_BASE		0x0030a000
#define CFG_SOURCE_SEL		(CFG_BASE + 0x170)
#define CFG_CLK_INHIBIT		(CFG_BASE + 0x018)
#define CFG_DRAM_CONFIG0	(CFG_BASE + 0x120)
#define CFG_DRAM_CONFIG1	(CFG_BASE + 0x124)
#define CFG_DRAM_CONFIG2	(CFG_BASE + 0x128)
#define CFG_DENALI_CONFIG0	(CFG_BASE + 0x580)
#define DDR_REG(n)		(0x00c00000 + ((n) << 2))
#define UART_BASE		0x00400000

/* after the MMU is on: SSEG1 (uncached registers), SSEG0 (cached DRAM) */
#define SPI_BASE		0xa0302000
#define SPI_CR			0x00
#define SPI_SR			0x04
#define SPI_TX			0x08
#define SPI_RX			0x0c
#define SPI_CR_VALUE		0x8420c002
#define SPI_CR_CSPOL		(1 << 10)
#define SPI_CR_GO		(1 << 12)
#define SPI_CR_CSFORCE		(1 << 16)
#define SPI_CR_CSEN		(1 << 17)
#define SPI_SR_RX_READY		(1 << 0)

#define UBOOT_FLASH_OFFSET	0x1000		/* legacy image header + u-boot-dtb.bin */
#define IH_MAGIC		0x27051956

static void spl_putc(unsigned long uart, char c)
{
	while (!(REG(uart + 4) & 0x80))
		;
	REG(uart + 8) = c;
}

static void spl_delay(int n)
{
	volatile int i;

	for (i = 0; i < n; i++)
		;
}

/*
 * PLLs and clock dividers: the box's own loader sequence (gxloader_redline
 * stage 1), as recreated in the generic loader's CONFIG_GX6605S path.
 */
static const struct { u32 freq, cfg; } pll_tab[] = {
	{ 0x17d78400, 0x94050100 },	/* 400 MHz */
	{ 0x3b8b87c0, 0x25010000 },	/* 998 MHz */
	{ 0x46cf7100, 0x2c010000 },	/* 1188 MHz */
};

static void pll_set(u32 addr, u32 freq)
{
	unsigned int i;

	for (i = 0; i < ARRAY_SIZE(pll_tab); i++) {
		u32 c = pll_tab[i].cfg;
		u32 v = ((c >> 24) & 0xff) | (1 << 14) | ((c & 0xff) << 15) |
			(((c >> 8) & 0xff) << 12) | (((c >> 16) & 0xff) << 8);

		if (pll_tab[i].freq != freq)
			continue;
		REG(addr) = v;
		spl_delay(100);
		REG(addr) = v & ~(1 << 14);
		return;
	}
}

static void dto_set(unsigned int idx, u32 div)
{
	volatile u32 *p = (volatile u32 *)(CFG_BASE + 0x24 + idx * 4);

	*p = 1 << 31;
	*p = 0;
	*p = 1 << 31;
	*p = (1 << 31) | div;
	*p = (1 << 31) | (1 << 30) | div;
	*p = (1 << 31) | (1 << 30) | div;
	*p = (1 << 31) | div;
}

/* GX UART baud divider for an APB clock (vendor helper, 115200 8N1) */
static void uart_clock(u32 freq)
{
	u32 q = freq / 0x4800;
	u32 hi = q / 100;

	if (q % 100 <= 50)
		hi--;
	REG(UART_BASE + 0x0) = 0x600;
	REG(UART_BASE + 0xc) = hi;
}

static void clocks_init(void)
{
	REG(CFG_SOURCE_SEL) = 0;
	pll_set(CFG_BASE + 0x0c8, 0x46cf7100);		/* DTO PLL 1188 MHz */
	pll_set(CFG_BASE + 0x0d0, 0x3b8b87c0);		/* audio PLL 998 MHz */
	pll_set(CFG_BASE + 0x0e0, 0x17d78400);		/* SDR PLL 400 MHz */
	while (REG(CFG_BASE + 0x0e8) != 7)		/* all three locked */
		;

	uart_clock(0x019bfcc0);				/* 27 MHz */
	dto_set(12, 0x20000000);			/* CPU */

	REG(CFG_BASE + 0x178) = (REG(CFG_BASE + 0x178) & ~0xf) | 0x3;
	REG(CFG_BASE + 0x174) = (REG(CFG_BASE + 0x174) & 0x0fffffff) | 0x70000000;
	REG(CFG_SOURCE_SEL) |= (1 << 24) | (1 << 25);

	dto_set(11, 0x0196b86b);			/* APB2 (UART) */
	REG(CFG_SOURCE_SEL) |= 1 << 20;
	dto_set(10, 0x01745d17);
	REG(CFG_SOURCE_SEL) |= 1 << 19;
	uart_clock(0x01c20000);				/* 29.49 MHz */
}

static void ddr_field(unsigned int reg, unsigned int offset,
		      unsigned int width, u32 value)
{
	u32 mask = width == 32 ? 0xffffffff : (1 << width) - 1;
	u32 v = REG(DDR_REG(reg));

	REG(DDR_REG(reg)) = (v & ~(mask << offset)) | ((value & mask) << offset);
}

static u32 ddr_field_get(unsigned int reg, unsigned int offset,
			 unsigned int width)
{
	u32 mask = width == 32 ? 0xffffffff : (1 << width) - 1;

	return (REG(DDR_REG(reg)) >> offset) & mask;
}

/* Denali Databahn DDR2 controller, as the vendor stage 1 (Databahn_Init) */
static void ddr_init(void)
{
	unsigned int i;

	REG(CFG_SOURCE_SEL) |= 1 << 25;
	REG(CFG_CLK_INHIBIT) &= ~((1 << 27) | (1 << 28));
	REG(CFG_DENALI_CONFIG0) = 0xffffffff;
	REG(CFG_BASE) |= 1;
	REG(CFG_BASE) &= ~1;
	REG(CFG_DRAM_CONFIG0) = 0;
	REG(CFG_DRAM_CONFIG1) = 0;
	REG(CFG_DRAM_CONFIG2) = 0;
	REG(CFG_DRAM_CONFIG0) = 0x84880121;
	REG(CFG_DRAM_CONFIG1) = 0x00222444;
	REG(CFG_DRAM_CONFIG2) = 0x00002444;

	for (i = 0; i < ARRAY_SIZE(gx6605s_ddr_ctl); i++)
		REG(DDR_REG(i)) = gx6605s_ddr_ctl[i];
	for (i = 0; i < ARRAY_SIZE(gx6605s_ddr_phy); i++)
		REG(DDR_REG(256 + i)) = gx6605s_ddr_phy[i];

	for (i = 0; i < ARRAY_SIZE(gx6605s_ddr_fields); i++)
		ddr_field(gx6605s_ddr_fields[i].reg, gx6605s_ddr_fields[i].offset,
			  gx6605s_ddr_fields[i].width, gx6605s_ddr_fields[i].value);

	ddr_field(GX6605S_DDR_START, 1);
	while (!(ddr_field_get(GX6605S_DDR_INT_STATUS) & GX6605S_DDR_INT_READY))
		;
}

/* called by spl_start.S, MMU off */
void gx6605s_spl_clocks_ddr(void)
{
	clocks_init();
	spl_putc(UART_BASE, 'S');
	spl_putc(UART_BASE, 'P');
	ddr_init();
	spl_putc(UART_BASE, 'D');
}

/*
 * Read SPI flash with the controller's one-word transfers (vendor
 * s_flash_read): READ (0x03) + address, then 4 bytes per GO, MSB first.
 */
static void spl_hex(u32 v)
{
	int i;

	for (i = 28; i >= 0; i -= 4)
		spl_putc(0xa0400000, "0123456789abcdef"[(v >> i) & 15]);
}

static u32 spi_word(u32 cmd)
{
	u32 n = 0;

	REG(SPI_BASE + SPI_TX) = cmd;
	REG(SPI_BASE + SPI_CR) |= SPI_CR_GO;
	while (!(REG(SPI_BASE + SPI_SR) & SPI_SR_RX_READY)) {
		if (++n == 10000000) {		/* stuck: say so, with CR and SR */
			spl_putc(0xa0400000, 'T');
			spl_hex(REG(SPI_BASE + SPI_CR));
			spl_putc(0xa0400000, ' ');
			spl_hex(REG(SPI_BASE + SPI_SR));
		}
	}
	REG(SPI_BASE + SPI_CR) &= ~SPI_CR_GO;
	return REG(SPI_BASE + SPI_RX);
}

static void spi_read(u32 *dst, u32 offset, u32 len)
{
	u32 cmd = (0x03 << 24) | offset;
	u32 i;

	REG(SPI_BASE + SPI_CR) = SPI_CR_VALUE;
	REG(SPI_BASE + SPI_CR) |= SPI_CR_CSFORCE;
	REG(SPI_BASE + SPI_CR) &= ~SPI_CR_CSPOL;
	REG(SPI_BASE + SPI_CR) |= SPI_CR_CSEN;

	spi_word(cmd);					/* command + address */
	for (i = 0; i < len; i += 4) {
		u32 w = spi_word(cmd);			/* the data clocked in is big-endian */

		*dst++ = (w >> 24) | ((w >> 8) & 0xff00) |
			 ((w << 8) & 0xff0000) | (w << 24);
	}

	REG(SPI_BASE + SPI_CR) = SPI_CR_VALUE;
	REG(SPI_BASE + SPI_CR) &= ~SPI_CR_CSEN;
	REG(SPI_BASE + SPI_CR) &= ~SPI_CR_CSFORCE;
}

static u32 be32(u32 v)
{
	return (v >> 24) | ((v >> 8) & 0xff00) | ((v << 8) & 0xff0000) | (v << 24);
}

/* any exception: '!' and the vector number (PSR bits 22:16) in hex, then stop */
void gx6605s_spl_trap(void)
{
	static const char hex[] = "0123456789abcdef";
	unsigned long uart;
	u32 psr, ccr;

	asm volatile("mfcr %0, psr" : "=r"(psr));
	asm volatile("mfcr %0, cr18" : "=r"(ccr));
	uart = (ccr & 1) ? 0xa0400000 : UART_BASE;	/* MMU on: through SSEG1 */
	spl_putc(uart, '!');
	spl_putc(uart, hex[(psr >> 20) & 7]);
	spl_putc(uart, hex[(psr >> 16) & 15]);
	for (;;)
		;
}

/* called by spl_start.S, MMU on: load U-Boot proper and jump to it */
void gx6605s_spl_load_uboot(void)
{
	u32 hdr[16];				/* legacy image header, 64 bytes */
	u32 size, load, entry;

	u32 done, chunk;

	spi_read(hdr, UBOOT_FLASH_OFFSET, sizeof(hdr));
	if (be32(hdr[0]) != IH_MAGIC) {
		spl_putc(0xa0400000, '?');
		for (;;)
			;
	}
	spl_putc(0xa0400000, 'H');
	size = (be32(hdr[3]) + 3) & ~3;
	load = be32(hdr[4]);
	entry = be32(hdr[5]);

	/* in 64 KiB pieces, a dot each */
	for (done = 0; done < size; done += chunk) {
		chunk = size - done < 0x10000 ? size - done : 0x10000;
		spi_read((u32 *)(load + done), UBOOT_FLASH_OFFSET + sizeof(hdr) + done, chunk);
		spl_putc(0xa0400000, '.');
	}
	spl_putc(0xa0400000, 'L');
	spl_delay(100000);				/* let 'L' leave the shifter */

	/*
	 * Hand the serial pins from the GX UART (boot ROM, this SPL) to the
	 * 16550 at 0x403000 that U-Boot and Linux use: the poke the vendor
	 * USB loader makes before starting a kernel.
	 */
	REG(0xa030a14c) |= (1 << 22) | (1 << 23);

	/* write back the D-cache and invalidate the I-cache, then go */
	asm volatile("mtcr %0, cr17\n\tsync" : : "r"(0x33) : "memory");
	((void (*)(unsigned long, unsigned long))entry)(0, 0);
}
