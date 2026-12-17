// SPDX-License-Identifier: GPL-2.0+
/*
 * C-SKY CK610 CPU support.
 */

#include <cpu_func.h>
#include <hang.h>
#include <init.h>
#include <irq_func.h>
#include <stdio.h>
#include <asm/csky.h>
#include <asm/global_data.h>
#include <asm/ptrace.h>
#include <asm/system.h>

DECLARE_GLOBAL_DATA_PTR;

/* called from start.S once gd exists */
void csky_save_boot_args(unsigned long arg0, unsigned long arg1)
{
	gd->arch.boot_arg0 = arg0;
	gd->arch.boot_arg1 = arg1;
}

#ifdef CONFIG_DISPLAY_CPUINFO
int print_cpuinfo(void)
{
	printf("CPU:   C-SKY CK610 (ABIv1), CCR %08lx, hint %08lx\n",
	       mfcr("cr18"), mfcr("cr30"));
	return 0;
}
#endif

static const char *const csky_vector_names[] = {
	[0] = "reset",
	[1] = "misaligned access",
	[2] = "access error",
	[3] = "divide by zero",
	[4] = "illegal instruction",
	[5] = "privilege violation",
	[6] = "trace",
	[7] = "breakpoint",
	[8] = "unrecoverable error",
	[9] = "soft reset",
	[10] = "interrupt",
	[11] = "fast interrupt",
	[12] = "hardware accelerator",
	[14] = "TLB miss",
	[15] = "TLB modified",
	[16] = "trap 0",
	[17] = "trap 1",
	[18] = "trap 2",
	[19] = "trap 3",
	[20] = "TLB invalid (load)",
	[21] = "TLB invalid (store)",
	[30] = "floating point",
};

/* called from csky_trap in start.S, with interrupts and exceptions off */
void csky_handle_exception(struct pt_regs *regs, unsigned long vector)
{
	const char *name = NULL;
	int i;

	if (vector < ARRAY_SIZE(csky_vector_names))
		name = csky_vector_names[vector];

	printf("\nException %lu (%s) at pc %08lx, psr %08lx\n", vector,
	       name ? name : "?", regs->pc, regs->psr);
	if (gd->flags & GD_FLG_RELOC)
		printf("relocated by %08lx: pc %08lx at link time\n",
		       gd->reloc_off, regs->pc - gd->reloc_off);
	printf("sp  %08lx\n", regs->sp);
	for (i = 0; i < 15; i++)
		printf("r%-2d %08lx%s", i + 1, regs->regs[i],
		       (i % 4) == 3 ? "\n" : "  ");
	printf("\n### ERROR ### Please RESET the board ###\n");
	hang();
}

/*
 * Leave the CPU the way Linux expects it: caches clean, interrupts off,
 * and CCR/hint as the vendor kernel sets them (mainline never writes
 * them, and CCR bit 18 = 32-byte cache lines corrupts its 16-byte line
 * maintenance).
 */
int cleanup_before_linux(void)
{
	disable_interrupts();
	flush_dcache_all();
	invalidate_icache_all();

	mtcr("cr30", CSKY_LINUX_HINT);
	mtcr("cr18", CSKY_LINUX_CCR);
	mtcr("cr17", CFR_INS_CACHE | CFR_DATA_CACHE | CFR_INV | CFR_CLR);

	return 0;
}
