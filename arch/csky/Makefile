# SPDX-License-Identifier: GPL-2.0+

ifdef CONFIG_XPL_BUILD
# The SPL is the boot ROM's first stage: SoC-specific entry, no CPU library.
head-$(CONFIG_TARGET_GX6605S) := arch/csky/mach-gx6605s/spl_start.o
libs-$(CONFIG_TARGET_GX6605S) += arch/csky/mach-gx6605s/
else
head-y := arch/csky/cpu/start.o

libs-y += arch/csky/cpu/
libs-y += arch/csky/lib/
endif
