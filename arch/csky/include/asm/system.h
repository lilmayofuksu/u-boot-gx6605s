/* SPDX-License-Identifier: GPL-2.0+ */

#ifndef __ASM_CSKY_SYSTEM_H
#define __ASM_CSKY_SYSTEM_H

#include <asm/csky.h>

/* as mainline arch/csky/include/asm/irqflags.h */
#define local_save_flags(x)	((x) = mfcr("psr"))

#define local_irq_restore(x)	mtcr("psr", x)

#define local_irq_disable()	asm volatile("psrclr ie" : : : "memory")

#define local_irq_enable()	asm volatile("psrset ee, ie" : : : "memory")

#define local_irq_save(x)		\
	do {				\
		local_save_flags(x);	\
		local_irq_disable();	\
	} while (0)

#define irqs_disabled()				\
({						\
	unsigned long __flags;			\
	local_save_flags(__flags);		\
	!(__flags & PSR_IE);			\
})

/* arch/csky/cpu/cpu.c: caches clean, interrupts off, CCR/hint for Linux */
int cleanup_before_linux(void);

#endif /* __ASM_CSKY_SYSTEM_H */
