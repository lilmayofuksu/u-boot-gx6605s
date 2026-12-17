/* SPDX-License-Identifier: GPL-2.0+ */

#ifndef __ASM_CSKY_GLOBAL_DATA_H
#define __ASM_CSKY_GLOBAL_DATA_H

#include <linux/types.h>
#include <asm/u-boot.h>

/* Architecture-specific global data */
struct arch_global_data {
	/* r2/r3 as the previous stage left them (r3 = its device tree, if any) */
	unsigned long boot_arg0;
	unsigned long boot_arg1;
};

#include <asm-generic/global_data.h>

/*
 * The global data pointer lives in r14, which every U-Boot object is
 * compiled not to touch (-ffixed-r14). In the C-SKY ABIv1 r14 is only
 * special as the GOT base of PIC code, and U-Boot is not built as PIC.
 */
#define DECLARE_GLOBAL_DATA_PTR		register gd_t *gd asm ("r14")

static inline void set_gd(volatile gd_t *gd_ptr)
{
	asm volatile("mov r14, %0" : : "r"(gd_ptr) : "memory");
}

#endif /* __ASM_CSKY_GLOBAL_DATA_H */
