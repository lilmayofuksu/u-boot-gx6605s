/* SPDX-License-Identifier: GPL-2.0+ */
/*
 * GX6605S SPL: everything in the SRAM window the boot ROM fills (it copies
 * 4 KiB of flash; the vendor stage 1 keeps the last 256 bytes free).
 * The SPL uses no initialised data and no BSS.
 */

OUTPUT_ARCH(csky)
ENTRY(_start)

MEMORY {
	sram : ORIGIN = CONFIG_SPL_TEXT_BASE, LENGTH = CONFIG_SPL_MAX_SIZE
}

SECTIONS
{
	.text : {
		arch/csky/mach-gx6605s/spl_start.o (.text*)
		*(.text*)
		*(.rodata*)
		*(.data*)
		. = ALIGN(4);
	} > sram

	_end = .;

	.bss (NOLOAD) : {
		__bss_start = .;
		*(.bss*)
		*(COMMON)
		__bss_end = .;
	} > sram

	/DISCARD/ : {
		*(.comment)
		*(.note*)
		*(.eh_frame*)
		*(.rela*)
		*(.dynsym)
		*(.dynstr*)
		*(.dynamic*)
		*(.gnu.hash)
		*(.hash)
		*(.interp)
	}
}

ASSERT(__bss_end == __bss_start, "the GX6605S SPL must not use BSS");
