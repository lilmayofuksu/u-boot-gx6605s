# SPDX-License-Identifier: GPL-2.0+

dtb-y += $(CONFIG_DEFAULT_DEVICE_TREE:"%"=%).dtb

include $(srctree)/scripts/Makefile.dts

DTC_FLAGS += -R 4 -p 0x1000
