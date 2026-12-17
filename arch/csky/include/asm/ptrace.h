/* SPDX-License-Identifier: GPL-2.0+ */

#ifndef __ASM_CSKY_PTRACE_H
#define __ASM_CSKY_PTRACE_H

/*
 * Register frame built by the exception entry in start.S:
 * regs[0] = r1 ... regs[14] = r15, then the interrupted sp, pc and psr.
 */
struct pt_regs {
	unsigned long regs[15];
	unsigned long sp;
	unsigned long pc;
	unsigned long psr;
};

#endif /* __ASM_CSKY_PTRACE_H */
