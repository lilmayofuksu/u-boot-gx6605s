/* SPDX-License-Identifier: GPL-2.0+ */

#ifndef __ASM_CSKY_TYPES_H
#define __ASM_CSKY_TYPES_H

#include <asm-generic/int-ll64.h>

typedef unsigned short umode_t;

#ifdef __KERNEL__

#define BITS_PER_LONG 32

typedef u32 dma_addr_t;

typedef unsigned long phys_addr_t;
typedef unsigned long phys_size_t;

#endif /* __KERNEL__ */

#endif /* __ASM_CSKY_TYPES_H */
