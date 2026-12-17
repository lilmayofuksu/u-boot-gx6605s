/* SPDX-License-Identifier: GPL-2.0+ */
/*
 * NationalChip GX6605S SPL entry.
 *
 * The boot ROM copies the first 4 KiB of SPI flash after the AA55AA55
 * magic into SRAM at 0x00100000 and runs it there, MMU off. Like the
 * vendor loader's stage 1, the image must start with two jsri followed
 * by the exception vector table: the ROM takes vector 1 (misaligned
 * access, at 0x100004) as the "valid boot loader" mark.
 *
 * Here: CPU set up as the vendor stage 1 does it (caches, MMU off), clocks
 * and DDR2 in C, then one 1 MB TLB entry for SRAM so the MMU (and with it
 * the SSEG0/SSEG1 windows U-Boot proper uses) can be switched on while
 * still running from SRAM, then U-Boot proper is loaded from SPI flash.
 */

#include <config.h>

#define SRAM_BASE	0x00100000
#define SRAM_STACK_TOP	(SRAM_BASE + 0x2000 - 4)

	.text
	.globl	_start
_start:
	jsri	spl_entry
	jsri	spl_entry
	.long	spl_trap			/*  1 misaligned access: ROM's mark */
	.long	spl_trap			/*  2 access error */
	.long	spl_trap			/*  3 divide by zero */
	.long	spl_trap			/*  4 illegal instruction */
	.long	spl_trap			/*  5 privilege violation */
	.long	spl_trap			/*  6 trace */
	.long	spl_trap			/*  7 breakpoint */
	.long	spl_trap			/*  8 unrecoverable error */
	.long	spl_trap			/*  9 soft reset */
	.long	spl_trap			/* 10 interrupt */
	.long	spl_trap + 1			/* 11 fast interrupt (alternate regs) */
	.long	spl_trap			/* 12 hardware accelerator */
	.space	0x0c				/* 13-15 */

spl_entry:
	psrclr	ee, fe, ie
	psrclr	af
	lrw	r3, _start
	mtcr	r3, vbr

	/* invalidate both caches (CFR: I, D, INV) */
	mfcr	r4, cr17
	bseti	r4, 0
	bseti	r4, 1
	bseti	r4, 4
	mtcr	r4, cr17

	/* CCR: MMU off, I-cache on, D-cache off, branch prediction on */
	mfcr	r4, cr18
	bclri	r4, 0
	bclri	r4, 1
	bseti	r4, 2
	bclri	r4, 3
	bseti	r4, 6
	mtcr	r4, cr18

	lrw	r4, SRAM_STACK_TOP
	mov	sp, r4

	jsri	gx6605s_spl_clocks_ddr

	/*
	 * jTLB entry for virtual 0x00000000-0x001fffff (1 MB pages) onto the
	 * same physical addresses, uncached, so execution from SRAM survives
	 * switching the MMU on. Verbatim from the vendor stage 1, which writes
	 * it at a random slot (MCIR bit 28) without clearing the jTLB first.
	 * A watchdog reset does not clear the jTLB, so after a warm reset from
	 * U-Boot (which never touches it; Linux flushes it) the last boot's
	 * global entry was still there: two matches, and the CPU hung as soon
	 * as the MMU came on. Invalidate everything first (MCIR bit 26).
	 */
	cpseti	cp15
	lrw	r2, 0x04000000
	cpwcr	r2, cpcr8			/* invalidate the whole jTLB */
	movi	r2, 0
	cpwcr	r2, cpcr5			/* PTE base, unused */
	lrw	r2, 0xff
	lsli	r2, 13
	cpwcr	r2, cpcr6			/* page mask: 1 MB pages */
	movi	r2, 0
	cpwcr	r2, cpcr1			/* TLB index */
	cpwcr	r2, cpcr4			/* EntryHi: VPN 0, ASID 0 */
	movi	r2, 0x17			/* PFN 0: uncached, dirty, valid */
	cpwcr	r2, cpcr2
	lrw	r2, SRAM_BASE
	lsri	r2, 6
	movi	r3, 0x17
	or	r2, r3				/* PFN 0x00100000 */
	cpwcr	r2, cpcr3
	bseti	r2, 28				/* write the entry */
	cpwcr	r2, cpcr8
	movi	r2, 0
	cpwcr	r2, cpcr8

	/*
	 * CCR: MMU on, both caches on, write-back, return stack, branch
	 * prediction, as the vendor stage 1 sets it, but without bit 18
	 * (32-byte "double" cache lines), which Linux cannot work with.
	 */
	mfcr	r4, cr18
	bclri	r4, 1
	bseti	r4, 0
	bseti	r4, 2
	bseti	r4, 3
	bseti	r4, 4
	bseti	r4, 5
	bseti	r4, 6
	bseti	r4, 7
	bclri	r4, 18
	mtcr	r4, cr18

	jsri	gx6605s_spl_load_uboot
spl_trap:
	jsri	gx6605s_spl_trap		/* prints '!' + vector, never returns */
