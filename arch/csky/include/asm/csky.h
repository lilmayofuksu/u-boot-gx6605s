/* SPDX-License-Identifier: GPL-2.0+ */
/*
 * C-SKY CK610 (ABIv1) control registers and address segments.
 *
 * Register numbers and cache operation bits follow mainline Linux
 * arch/csky (abiv1/inc/abi/reg_ops.h, mm/cachev1.c).
 */

#ifndef __ASM_CSKY_CSKY_H
#define __ASM_CSKY_CSKY_H

/*
 * Address segments while the MMU is enabled (CCR.MP = 1): the top half of
 * the address space is not translated.
 *   SSEG0 0x80000000-0x9fffffff  physical 0x00000000-0x1fffffff, cached
 *   SSEG1 0xa0000000-0xbfffffff  the same physical range, uncached
 */
#define CSKY_SSEG0		0x80000000
#define CSKY_SSEG1		0xa0000000
#define CSKY_PHYS_MASK		0x1fffffff

#define CSKY_PHYSADDR(a)	((unsigned long)(a) & CSKY_PHYS_MASK)
#define CSKY_SSEG0ADDR(a)	(CSKY_PHYSADDR(a) | CSKY_SSEG0)
#define CSKY_SSEG1ADDR(a)	(CSKY_PHYSADDR(a) | CSKY_SSEG1)

/* PSR (cr0) */
#define PSR_VEC_SHIFT		16
#define PSR_VEC_MASK		0x7f
#define PSR_EE			(1 << 8)	/* exceptions enabled */
#define PSR_IE			(1 << 6)	/* interrupts enabled */
#define PSR_FE			(1 << 4)	/* fast interrupts enabled */

/* CFR (cr17): cache operations, on the whole cache or one line (cr22) */
#define CFR_INS_CACHE		(1 << 0)
#define CFR_DATA_CACHE		(1 << 1)
#define CFR_INV			(1 << 4)	/* invalidate */
#define CFR_CLR			(1 << 5)	/* write back dirty lines */
#define CFR_OMS			(1 << 6)	/* only the line addressed by cr22 */

/*
 * CCR (cr18) and the hint register (cr30) as the vendor kernel sets them
 * and as mainline needs them: MMU, I/D cache, write-back, return stack and
 * branch prediction on, and bit 18 (double cache line) clear. Mainline's
 * cache maintenance works on 16-byte lines, so a 32-byte line setting
 * corrupts memory (found on the GX6605S, whose vendor loader sets it).
 */
#define CSKY_LINUX_CCR		0x7d
#define CSKY_LINUX_HINT		0x1c

#define CSKY_L1_CACHE_BYTES	16

#ifndef __ASSEMBLY__

#define mfcr(reg)						\
({								\
	unsigned long __val;					\
	asm volatile("mfcr %0, " reg : "=r"(__val) : : "memory");\
	__val;							\
})

#define mtcr(reg, val)						\
	asm volatile("mtcr %0, " reg : : "r"((unsigned long)(val)) : "memory")

#endif /* __ASSEMBLY__ */

#endif /* __ASM_CSKY_CSKY_H */
