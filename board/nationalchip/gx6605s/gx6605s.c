// SPDX-License-Identifier: GPL-2.0+
/*
 * NationalChip GX6605S set-top box (Redline G50).
 *
 * The SPL (or, chain-loaded, the vendor loader) has set up the PLLs and
 * DRAM; the rest of the SoC setup is in soc_init.c.
 */

#include <fdtdec.h>
#include <init.h>
#include <asm/global_data.h>
#include <asm/io.h>
#include "gx6605s.h"

DECLARE_GLOBAL_DATA_PTR;

int dram_init(void)
{
	/*
	 * Only the size comes from the device tree: gd->ram_base is the
	 * cached SSEG0 view (CFG_SYS_SDRAM_BASE), not the physical address.
	 */
	return fdtdec_setup_mem_size_base();
}

/*
 * Keep U-Boot (which relocates itself to the top of usable RAM) below what
 * the video setup keeps live at the top of the 64 MB: the OSD framebuffer
 * at phys 0x13a00000 (4 MB, the HDMI console Linux takes over) and the
 * SVPU capture engine, which DMA-writes every field into
 * 0x13ed0000-0x14000000. Both are reserved no-map in the device tree for
 * Linux as well.
 */
#define GX6605S_LOADER_RESERVED_PHYS	0x13a00000

phys_addr_t board_get_usable_ram_top(phys_size_t total_size)
{
	return (phys_addr_t)phys_to_virt(GX6605S_LOADER_RESERVED_PHYS);
}

int board_early_init_f(void)
{
	gx6605s_soc_init();
	return 0;
}

int board_init(void)
{
	return 0;
}
