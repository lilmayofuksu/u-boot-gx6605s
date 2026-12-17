/* SPDX-License-Identifier: GPL-2.0+ */

#ifndef __ASM_CSKY_DMA_MAPPING_H
#define __ASM_CSKY_DMA_MAPPING_H

#include <memalign.h>
#include <asm/io.h>

static inline void *dma_alloc_coherent(size_t len, unsigned long *handle)
{
	void *addr = malloc_cache_aligned(len);

	if (!addr)
		return NULL;

	invalidate_dcache_range((unsigned long)addr,
				(unsigned long)addr + ALIGN(len, ARCH_DMA_MINALIGN));
	if (handle)
		*handle = virt_to_phys(addr);

	/* the same memory through the uncached window */
	return map_physmem(virt_to_phys(addr), len, MAP_NOCACHE);
}

#endif /* __ASM_CSKY_DMA_MAPPING_H */
