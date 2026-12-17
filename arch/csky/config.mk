# SPDX-License-Identifier: GPL-2.0+
#
# C-SKY CK610 (ABIv1). Built with the csky-linux-uclibc GCC (abiv1 port).

ifeq ($(CROSS_COMPILE),)
CROSS_COMPILE := csky-linux-uclibc-
endif

# r14 holds the global data pointer (see asm/global_data.h)
PLATFORM_CPPFLAGS	+= -D__CSKY__ -mcpu=ck610 -ffixed-r14 -fno-pic
PLATFORM_RELFLAGS	+= -fno-common -ffunction-sections -fdata-sections

# Position-independent image: start.S applies .rela.dyn itself.
LDFLAGS_u-boot		+= --gc-sections -static -pie --no-dynamic-linker
