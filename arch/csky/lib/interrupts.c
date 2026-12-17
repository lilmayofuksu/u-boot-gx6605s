// SPDX-License-Identifier: GPL-2.0+
/*
 * U-Boot polls; interrupts stay off. Exceptions are reported by csky_trap
 * in start.S.
 */

#include <irq_func.h>
#include <asm/system.h>

int interrupt_init(void)
{
	return 0;
}

void enable_interrupts(void)
{
}

int disable_interrupts(void)
{
	unsigned long flags;

	local_irq_save(flags);
	return !!(flags & PSR_IE);
}
