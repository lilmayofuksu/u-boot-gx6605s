// SPDX-License-Identifier: GPL-2.0+
/*
 * CK610 L1 cache maintenance, after mainline Linux arch/csky/mm/cachev1.c:
 * write the operation to CFR (cr17), either for the whole cache or, with
 * CFR_OMS, for the 16-byte line whose address is in cr22.
 *
 * Both range operations write dirty lines back and invalidate them
 * (CLR | INV). That is U-Boot's meaning of "flush" (ARM DCCIMVAC, MIPS
 * Hit_Writeback_Inv_D), and drivers depend on it: OHCI's interrupt queue
 * only flushes a receive buffer before handing it to the controller and
 * then reads it, so a flush that left the line valid kept returning the
 * first keyboard report forever.
 */

#include <cpu_func.h>
#include <asm/cache.h>
#include <asm/csky.h>
#include <asm/system.h>

/* above this, one whole-cache operation is cheaper than line by line */
#define CSKY_CACHE_RANGE_LIMIT	(16 * 1024)

static void cache_op_all(unsigned long op)
{
	mtcr("cr17", op | CFR_CLR);
	asm volatile("sync" : : : "memory");
}

static void cache_op_range(unsigned long start, unsigned long end,
			   unsigned long op)
{
	unsigned long flags, addr;

	if (end <= start)
		return;

	/* line operations need a cached (SSEG0) address */
	if (end - start > CSKY_CACHE_RANGE_LIMIT ||
	    (start & ~CSKY_PHYS_MASK) != CSKY_SSEG0) {
		cache_op_all(op);
		return;
	}

	local_irq_save(flags);
	for (addr = start & ~(CSKY_L1_CACHE_BYTES - 1); addr < end;
	     addr += CSKY_L1_CACHE_BYTES) {
		mtcr("cr22", addr);
		mtcr("cr17", op | CFR_CLR | CFR_OMS);
	}
	local_irq_restore(flags);
	asm volatile("sync" : : : "memory");
}

void flush_dcache_all(void)
{
	cache_op_all(CFR_DATA_CACHE | CFR_INV);
}

void invalidate_dcache_all(void)
{
	cache_op_all(CFR_DATA_CACHE | CFR_INV);
}

void flush_dcache_range(unsigned long start, unsigned long end)
{
	cache_op_range(start, end, CFR_DATA_CACHE | CFR_INV);
}

void invalidate_dcache_range(unsigned long start, unsigned long end)
{
	cache_op_range(start, end, CFR_DATA_CACHE | CFR_INV);
}

void invalidate_icache_all(void)
{
	mtcr("cr17", CFR_INS_CACHE | CFR_INV);
	asm volatile("sync" : : : "memory");
}

void flush_cache(unsigned long start, unsigned long size)
{
	flush_dcache_range(start, start + size);
	invalidate_icache_all();
}

/* The caches are left on by the previous stage and stay on. */
int dcache_status(void)
{
	return 1;
}

void dcache_enable(void)
{
}

void dcache_disable(void)
{
	flush_dcache_all();
}

int icache_status(void)
{
	return 1;
}

void icache_enable(void)
{
}

void icache_disable(void)
{
	invalidate_icache_all();
}
