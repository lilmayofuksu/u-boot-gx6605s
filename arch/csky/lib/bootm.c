// SPDX-License-Identifier: GPL-2.0+
/*
 * Booting Linux on the C-SKY CK610.
 *
 * Entry convention (mainline arch/csky/kernel/setup.c csky_start(), and
 * the NationalChip vendor kernels): r2 = 0x20150401, r3 = device tree
 * (cached virtual address); the kernel runs at its uImage entry point.
 * The device tree must describe memory with physical addresses, while
 * U-Boot itself works with SSEG0 virtual addresses, as on MIPS.
 */

#include <bootm.h>
#include <bootstage.h>
#include <cpu_func.h>
#include <fdt_support.h>
#include <hang.h>
#include <image.h>
#include <log.h>
#include <asm/global_data.h>
#include <asm/io.h>
#include <asm/system.h>

DECLARE_GLOBAL_DATA_PTR;

#define CSKY_LINUX_MAGIC	0x20150401

int arch_fixup_fdt(void *blob)
{
	u64 mem_start = virt_to_phys((void *)gd->ram_base);
	u64 mem_size = gd->ram_size;

	return fdt_fixup_memory_banks(blob, &mem_start, &mem_size, 1);
}

static int boot_reloc_fdt(struct bootm_headers *images)
{
	/* legacy uImages: bootm_run_states() has done it already */
	if (images->state & BOOTM_STATE_FDT)
		return 0;

	boot_fdt_add_mem_rsv_regions(images->ft_addr);
	return boot_relocate_fdt(&images->ft_addr, &images->ft_len);
}

static void boot_prep_linux(struct bootm_headers *images)
{
	if (!images->ft_len) {
		printf("No device tree: the kernel must have one built in\n");
		return;
	}

	if (boot_reloc_fdt(images)) {
		printf("FDT relocation failed! hanging...\n");
		hang();
	}

	/* the kernel takes the initrd location from the FDT, physically */
	if (images->initrd_start) {
		images->initrd_start = virt_to_phys((void *)images->initrd_start);
		images->initrd_end = virt_to_phys((void *)images->initrd_end);
	}

	if (image_setup_libfdt(images, images->ft_addr, true)) {
		printf("FDT creation failed! hanging...\n");
		hang();
	}
}

__weak void board_quiesce_devices(void)
{
}

static void boot_jump_linux(struct bootm_headers *images, int flag)
{
	typedef void __noreturn (*kernel_entry_t)(ulong magic, void *fdt);
	kernel_entry_t kernel = (kernel_entry_t)images->ep;
	int fake = flag & BOOTM_STATE_OS_FAKE_GO;

	debug("## Transferring control to Linux (at address %p) ...\n",
	      kernel);

	bootstage_mark(BOOTSTAGE_ID_RUN_OS);
	bootm_final(flag);

	if (fake)
		return;

	board_quiesce_devices();
	cleanup_before_linux();
	kernel(CSKY_LINUX_MAGIC, images->ft_len ? images->ft_addr : NULL);
}

int do_bootm_linux(int flag, struct bootm_info *bmi)
{
	struct bootm_headers *images = bmi->images;

	if (flag & (BOOTM_STATE_OS_BD_T | BOOTM_STATE_OS_CMDLINE))
		return 0;

	if (flag & BOOTM_STATE_OS_PREP) {
		boot_prep_linux(images);
		return 0;
	}

	if (flag & (BOOTM_STATE_OS_GO | BOOTM_STATE_OS_FAKE_GO)) {
		boot_jump_linux(images, flag);
		return 0;
	}

	boot_prep_linux(images);
	boot_jump_linux(images, flag);
	return 0;
}
