/* SPDX-License-Identifier: GPL-2.0+ */
/*
 * I/O on the C-SKY CK610.
 *
 * U-Boot runs with the MMU on but touches only the untranslated segments:
 * RAM through the cached SSEG0 window (physical 0x10000000 = 0x90000000)
 * and devices through the uncached SSEG1 window (physical 0x00403000 =
 * 0xa0403000). Device-tree addresses are physical; map_physmem() picks
 * the window and virt_to_phys() gives DMA engines the physical address.
 * This is the same model as MIPS kseg0/kseg1.
 */

#ifndef __ASM_CSKY_IO_H
#define __ASM_CSKY_IO_H

#include <linux/types.h>
#include <asm/byteorder.h>
#include <asm/csky.h>

#define sync()		asm volatile("sync" : : : "memory")
#define mb()		sync()
#define rmb()		mb()
#define wmb()		mb()
#define __iormb()	rmb()
#define __iowmb()	wmb()

#define MAP_NOCACHE	1
#define MAP_WRCOMBINE	MAP_NOCACHE
#define MAP_WRBACK	0
#define MAP_WRTHROUGH	0

static inline void *map_physmem(phys_addr_t paddr, unsigned long len,
				unsigned long flags)
{
	if (flags == MAP_NOCACHE)
		return (void *)CSKY_SSEG1ADDR(paddr);

	return (void *)CSKY_SSEG0ADDR(paddr);
}
#define map_physmem map_physmem

static inline void unmap_physmem(void *vaddr, unsigned long flags)
{
}
#define unmap_physmem unmap_physmem

static inline void *phys_to_virt(phys_addr_t paddr)
{
	return (void *)CSKY_SSEG0ADDR(paddr);
}
#define phys_to_virt phys_to_virt

static inline phys_addr_t virt_to_phys(volatile const void *vaddr)
{
	return CSKY_PHYSADDR(vaddr);
}
#define virt_to_phys virt_to_phys

#define ioremap(paddr, size)	map_physmem((paddr), (size), MAP_NOCACHE)
#define iounmap(vaddr)		do { } while (0)

/* raw accesses: no barrier, no byte swapping */
#define __raw_writeb(v, a)	(*(volatile u8 *)(a) = (v))
#define __raw_writew(v, a)	(*(volatile u16 *)(a) = (v))
#define __raw_writel(v, a)	(*(volatile u32 *)(a) = (v))
#define __raw_readb(a)		(*(volatile u8 *)(a))
#define __raw_readw(a)		(*(volatile u16 *)(a))
#define __raw_readl(a)		(*(volatile u32 *)(a))

/*
 * Ordered accesses. SSEG1 is uncached, so ordering against other memory
 * traffic (DMA descriptors written through SSEG0) needs the sync.
 */
static inline u8 readb(const volatile void __iomem *addr)
{
	u8 v = __raw_readb(addr);

	__iormb();
	return v;
}

static inline u16 readw(const volatile void __iomem *addr)
{
	u16 v = le16_to_cpu(__raw_readw(addr));

	__iormb();
	return v;
}

static inline u32 readl(const volatile void __iomem *addr)
{
	u32 v = le32_to_cpu(__raw_readl(addr));

	__iormb();
	return v;
}

static inline void writeb(u8 v, volatile void __iomem *addr)
{
	__iowmb();
	__raw_writeb(v, addr);
}

static inline void writew(u16 v, volatile void __iomem *addr)
{
	__iowmb();
	__raw_writew(cpu_to_le16(v), addr);
}

static inline void writel(u32 v, volatile void __iomem *addr)
{
	__iowmb();
	__raw_writel(cpu_to_le32(v), addr);
}

#define readb readb
#define readw readw
#define readl readl
#define writeb writeb
#define writew writew
#define writel writel

#define readb_relaxed(a)	__raw_readb(a)
#define readw_relaxed(a)	le16_to_cpu(__raw_readw(a))
#define readl_relaxed(a)	le32_to_cpu(__raw_readl(a))
#define writeb_relaxed(v, a)	__raw_writeb((v), (a))
#define writew_relaxed(v, a)	__raw_writew(cpu_to_le16(v), (a))
#define writel_relaxed(v, a)	__raw_writel(cpu_to_le32(v), (a))

/* There is no separate I/O space: port accesses are memory accesses. */
#define inb(a)			readb((void __iomem *)(a))
#define inw(a)			readw((void __iomem *)(a))
#define inl(a)			readl((void __iomem *)(a))
#define outb(v, a)		writeb((v), (void __iomem *)(a))
#define outw(v, a)		writew((v), (void __iomem *)(a))
#define outl(v, a)		writel((v), (void __iomem *)(a))

#define out_arch(type, endian, a, v)	__raw_write##type(cpu_to_##endian(v), a)
#define in_arch(type, endian, a)	endian##_to_cpu(__raw_read##type(a))

#define out_le32(a, v)	out_arch(l, le32, a, v)
#define out_le16(a, v)	out_arch(w, le16, a, v)
#define in_le32(a)	in_arch(l, le32, a)
#define in_le16(a)	in_arch(w, le16, a)

#define out_be32(a, v)	out_arch(l, be32, a, v)
#define out_be16(a, v)	out_arch(w, be16, a, v)
#define in_be32(a)	in_arch(l, be32, a)
#define in_be16(a)	in_arch(w, be16, a)

#define out_8(a, v)	__raw_writeb(v, a)
#define in_8(a)		__raw_readb(a)

#define clrbits(type, addr, clear) \
	out_##type((addr), in_##type(addr) & ~(clear))

#define setbits(type, addr, set) \
	out_##type((addr), in_##type(addr) | (set))

#define clrsetbits(type, addr, clear, set) \
	out_##type((addr), (in_##type(addr) & ~(clear)) | (set))

#define clrbits_be32(addr, clear) clrbits(be32, addr, clear)
#define setbits_be32(addr, set) setbits(be32, addr, set)
#define clrsetbits_be32(addr, clear, set) clrsetbits(be32, addr, clear, set)

#define clrbits_le32(addr, clear) clrbits(le32, addr, clear)
#define setbits_le32(addr, set) setbits(le32, addr, set)
#define clrsetbits_le32(addr, clear, set) clrsetbits(le32, addr, clear, set)

#define clrbits_be16(addr, clear) clrbits(be16, addr, clear)
#define setbits_be16(addr, set) setbits(be16, addr, set)
#define clrsetbits_be16(addr, clear, set) clrsetbits(be16, addr, clear, set)

#define clrbits_le16(addr, clear) clrbits(le16, addr, clear)
#define setbits_le16(addr, set) setbits(le16, addr, set)
#define clrsetbits_le16(addr, clear, set) clrsetbits(le16, addr, clear, set)

#define clrbits_8(addr, clear) clrbits(8, addr, clear)
#define setbits_8(addr, set) setbits(8, addr, set)
#define clrsetbits_8(addr, clear, set) clrsetbits(8, addr, clear, set)

#define memset_io(a, b, c)		memset((void *)(a), (b), (c))
#define memcpy_fromio(a, b, c)		memcpy((a), (void *)(b), (c))
#define memcpy_toio(a, b, c)		memcpy((void *)(a), (b), (c))

#include <asm-generic/io.h>

#endif /* __ASM_CSKY_IO_H */
