/* SPDX-License-Identifier: GPL-2.0+ */
/*
 * Entry point, relocation and exception vectors for the C-SKY CK610.
 *
 * U-Boot is linked with -pie. Every absolute address in the image sits in
 * an lrw/jsri literal pool or in data, and has an R_CKCORE_RELATIVE entry
 * in .rela.dyn. Being RELA, the word in the image itself is 0, so the very
 * first thing _start does, using PC-relative addressing only, is apply
 * those entries for the address it was loaded at. relocate_code() later
 * applies them again for the copy at the top of RAM.
 *
 * Registers (ABIv1): r0 = sp, r1 = assembler scratch (avoided here),
 * r2-r7 arguments/return, r8-r13 callee-saved, r14 = global data (gd),
 * r15 = link.
 */

#include <config.h>
#include <system-constants.h>

#define R_CKCORE_RELATIVE	9

/* CFR (cr17): write back and invalidate both caches */
#define CFR_SYNC_ALL		0x33

	.text
	.globl	_start
_start:
	/* the previous stage's arguments (Linux convention: magic, dtb) */
	mov	r8, r2
	mov	r9, r3
	psrclr	ie, fe

	/* r10 = where 1: runs */
	bsr	1f
1:	mov	r10, r15
	lrw	r2, .Lfixup - 1b	/* assembly-time constant */
	addu	r2, r10			/* r2 = run address of .Lfixup */

	ldw	r11, (r2, 4)
	addu	r11, r2			/* r11 = run address of _start */
	ldw	r12, (r2, 0)
	mov	r13, r11
	subu	r13, r12		/* r13 = run - link offset */
	ldw	r3, (r2, 8)
	addu	r3, r2			/* r3 = .rela.dyn start */
	ldw	r4, (r2, 12)
	addu	r4, r2			/* r4 = .rela.dyn end */
	bsr	apply_rela

	movi	r2, CFR_SYNC_ALL
	mtcr	r2, cr17

	/* from here on literal pool addresses are valid */
	lrw	r2, csky_vectors
	mtcr	r2, vbr

	lrw	r2, SYS_INIT_SP_ADDR
	mov	sp, r2

	/* reserve the early global data and malloc area below the stack */
	mov	r2, sp
	jsri	board_init_f_alloc_reserve
	mov	sp, r2
	mov	r14, r2
	jsri	board_init_f_init_reserve

	mov	r2, r8
	mov	r3, r9
	jsri	csky_save_boot_args

	movi	r2, 0
	jsri	board_init_f
	/* not reached */
	br	.

/*
 * Apply the R_CKCORE_RELATIVE entries in [r3, r4) for a copy of the image
 * placed r13 bytes away from its link address: each entry's word, at
 * r_offset + r13, becomes r_addend + r13. Clobbers r3, r5-r7.
 */
apply_rela:
	movi	r7, R_CKCORE_RELATIVE
2:	cmphs	r3, r4
	bt	4f
	ldw	r5, (r3, 4)		/* r_info */
	zextb	r5
	cmpne	r5, r7
	bt	3f
	ldw	r5, (r3, 0)		/* r_offset */
	addu	r5, r13
	ldw	r6, (r3, 8)		/* r_addend */
	addu	r6, r13
	stw	r6, (r5, 0)
3:	addi	r3, 12
	br	2b
4:	rts

	.align	2
.Lfixup:
	.long	CONFIG_TEXT_BASE			/* link address of _start */
	.long	_start - .Lfixup
	.long	__rel_dyn_start - .Lfixup
	.long	__rel_dyn_end - .Lfixup

/*
 * void relocate_code(ulong addr_sp, gd_t *new_gd, ulong relocaddr)
 *
 * Copy the image to relocaddr, relocate it, clear its BSS and continue in
 * board_init_r() there. Does not return.
 */
	.globl	relocate_code
relocate_code:
	mov	r8, r2			/* new sp */
	mov	r9, r3			/* new gd */
	mov	r10, r4			/* destination */

	lrw	r11, __image_copy_start	/* where we run now */
	cmpne	r10, r11
	bf	6f			/* already there */

	lrw	r12, __image_copy_end
	mov	r2, r11
	mov	r3, r10
5:	cmphs	r2, r12
	bt	5f
	ldw	r5, (r2, 0)
	stw	r5, (r3, 0)
	addi	r2, 4
	addi	r3, 4
	br	5b
5:
	lrw	r2, CONFIG_TEXT_BASE
	mov	r13, r10
	subu	r13, r2			/* destination - link offset */
	lrw	r3, __rel_dyn_start	/* the table in the running copy */
	lrw	r4, __rel_dyn_end
	bsr	apply_rela

6:	/* clear the BSS of the destination copy */
	lrw	r2, __bss_start
	subu	r2, r11
	addu	r2, r10
	lrw	r3, __bss_end
	subu	r3, r11
	addu	r3, r10
	movi	r4, 0
7:	cmphs	r2, r3
	bt	8f
	stw	r4, (r2, 0)
	addi	r2, 4
	br	7b
8:
	movi	r2, CFR_SYNC_ALL
	mtcr	r2, cr17

	lrw	r2, csky_vectors
	subu	r2, r11
	addu	r2, r10
	mtcr	r2, vbr

	/* board_init_r(new_gd, relocaddr) in the destination copy */
	lrw	r6, board_init_r
	subu	r6, r11
	addu	r6, r10
	mov	sp, r8
	mov	r14, r9
	mov	r2, r9
	mov	r3, r10
	jsr	r6
	br	.

/*
 * Exception vectors: VBR points at 128 handler addresses. Every vector
 * goes to csky_trap, which saves a struct pt_regs and reports. In their
 * own section so the 1 KiB alignment does not push start's literal pool
 * out of lrw range.
 */
	.section .text.csky_vectors, "ax"
	.align	10
	.globl	csky_vectors
csky_vectors:
	.rept	128
	.long	csky_trap
	.endr

csky_trap:
	/* frame: r1-r15, then sp, pc, psr (72 bytes) */
	subi	sp, 32
	subi	sp, 32
	subi	sp, 8
	stm	r1-r15, (r0)
	mov	r2, sp
	addi	r2, 32
	addi	r2, 32
	addi	r2, 8
	stw	r2, (sp, 60)
	mov	r3, sp			/* ld/st displacements stop at 60 */
	addi	r3, 32
	addi	r3, 32
	mfcr	r2, epc
	stw	r2, (r3, 0)		/* sp + 64 */
	mfcr	r2, epsr
	stw	r2, (r3, 4)		/* sp + 68 */
	mov	r2, sp
	mfcr	r3, psr
	lsri	r3, 16
	zextb	r3
	bclri	r3, 7			/* PSR VEC is bits 22:16 */
	jsri	csky_handle_exception
	br	.
