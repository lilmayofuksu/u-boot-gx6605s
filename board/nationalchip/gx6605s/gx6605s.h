/* SPDX-License-Identifier: GPL-2.0+ */
#ifndef __BOARD_GX6605S_H
#define __BOARD_GX6605S_H

#include <linux/types.h>

/* a register by physical address, through the uncached SSEG1 window */
#define GX_REG(phys)	(*(volatile u32 *)(0xa0000000 | (phys)))

void gx6605s_soc_init(void);

#endif
