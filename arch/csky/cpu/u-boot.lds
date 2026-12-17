/* SPDX-License-Identifier: GPL-2.0+ */
/*
 * C-SKY U-Boot image layout. Everything from _start to __image_copy_end is
 * copied by relocate_code(); .rela.dyn (and .dynsym) follow it inside
 * u-boot.bin but are only read. The device tree is appended at _end, which
 * the BSS overlaps once relocated.
 */

OUTPUT_ARCH(csky)
ENTRY(_start)

SECTIONS
{
	. = ALIGN(4);
	__image_copy_start = ADDR(.text);
	.text : {
		arch/csky/cpu/start.o	(.text)
		*(.text*)
	}

	. = ALIGN(4);
	.rodata : { *(SORT_BY_ALIGNMENT(SORT_BY_NAME(.rodata*))) }

	. = ALIGN(4);
	.data : {
		*(.data*)
	}

	. = ALIGN(4);
	.got : {
		__got_start = .;
		*(.got.plt) *(.got)
		__got_end = .;
	}

	. = ALIGN(4);
	__u_boot_list : {
		KEEP(*(SORT(__u_boot_list*)));
	}

	. = ALIGN(8);
	__image_copy_end = .;

	.rela.dyn : {
		__rel_dyn_start = .;
		*(.rela*)
		__rel_dyn_end = .;
	}

	. = ALIGN(8);
	.dynsym : {
		__dyn_sym_start = .;
		*(.dynsym)
		__dyn_sym_end = .;
		. = ALIGN(8);
	}

	_end = .;

	.bss : {
		__bss_start = .;
		*(.bss*)
		*(COMMON)
		. = ALIGN(8);
		__bss_end = .;
	}

	/DISCARD/ : {
		*(.dynstr*)
		*(.dynamic*)
		*(.plt*)
		*(.interp*)
		*(.gnu.hash)
		*(.hash)
		*(.note.gnu.build-id)
	}
}

ASSERT(_end % 8 == 0, "_end must be 8-byte aligned for the device tree");
