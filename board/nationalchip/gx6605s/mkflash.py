#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0+
"""Assemble the GX6605S SPI flash image for U-Boot.

    python3 board/nationalchip/gx6605s/mkflash.py spl/u-boot-spl.bin u-boot-dtb.bin out.bin

Layout (what the boot ROM and the SPL expect):
    0x00000  AA 55 AA 55            boot ROM magic
    0x00004  u-boot-spl.bin          ROM copies 4 KiB of flash to SRAM 0x100000
    ...      0xff padding
    0x01000  legacy image header     U-Boot proper, uncompressed, load/entry
    0x01040  u-boot-dtb.bin          0x90000000 (the SPL reads size/load/entry)
"""
import struct
import sys
import time
import zlib

SPL_MAX = 0xf00
UBOOT_OFFSET = 0x1000
LOAD = ENTRY = 0x90000000
IH_MAGIC = 0x27051956
IH_OS_U_BOOT, IH_ARCH_CSKY, IH_TYPE_FIRMWARE, IH_COMP_NONE = 17, 27, 5, 0


def legacy_image(data, name):
    header = struct.pack('>IIIIIIIBBBB32s', IH_MAGIC, 0, int(time.time()), len(data), LOAD, ENTRY,
                         zlib.crc32(data) & 0xffffffff, IH_OS_U_BOOT, IH_ARCH_CSKY,
                         IH_TYPE_FIRMWARE, IH_COMP_NONE, name.encode()[:31])
    hcrc = zlib.crc32(header) & 0xffffffff
    return header[:4] + struct.pack('>I', hcrc) + header[8:] + data


spl = open(sys.argv[1], 'rb').read()
uboot = open(sys.argv[2], 'rb').read()
if len(spl) > SPL_MAX:
    sys.exit(f'SPL is {len(spl):#x} bytes, the boot ROM window allows {SPL_MAX:#x}')
image = bytearray(b'\xaa\x55\xaa\x55' + spl)
image += b'\xff' * (UBOOT_OFFSET - len(image))
image += legacy_image(uboot, 'U-Boot GX6605S')
open(sys.argv[3], 'wb').write(image)
print(f'{sys.argv[3]}: SPL {len(spl):#x}/{SPL_MAX:#x}, U-Boot {len(uboot):#x} at {UBOOT_OFFSET:#x}, '
      f'total {len(image):#x} ({len(image) / 1024:.0f} KiB)')
