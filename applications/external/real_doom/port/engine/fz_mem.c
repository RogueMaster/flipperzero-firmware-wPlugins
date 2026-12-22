// Copyright (C) 2026 HedgDifuse
// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * flipper-doom: memcpy and memset by words. The toolchain's libc is built for
 * size: its two go a byte at a time (some 8 cycles each).
 */

#if defined __ARM_ARCH_7EM__

#include <stddef.h>

// LDR and STR take any address on the Cortex-M4 (LDM and LDRD do not): 16
// bytes a turn, then the last 0-15 by the count's bits.
__attribute__((naked, used, noinline)) void* memcpy(void* dest, const void* src, size_t n) {
    __asm volatile("push  {r0, r4}\n"
                   "subs  r2, #16\n"
                   "blo   2f\n"
                   "1:\n"
                   "ldr   r3, [r1], #4\n"
                   "ldr   r4, [r1], #4\n"
                   "str   r3, [r0], #4\n"
                   "str   r4, [r0], #4\n"
                   "ldr   r3, [r1], #4\n"
                   "ldr   r4, [r1], #4\n"
                   "subs  r2, #16\n"
                   "str   r3, [r0], #4\n"
                   "str   r4, [r0], #4\n"
                   "bhs   1b\n"
                   "2:\n"
                   "lsls  r3, r2, #29\n" // C: 8 more, N: 4 more
                   "itttt cs\n"
                   "ldrcs r3, [r1], #4\n"
                   "ldrcs r4, [r1], #4\n"
                   "strcs r3, [r0], #4\n"
                   "strcs r4, [r0], #4\n"
                   "itt   mi\n"
                   "ldrmi r3, [r1], #4\n"
                   "strmi r3, [r0], #4\n"
                   "lsls  r3, r2, #31\n" // C: 2 more, N: 1 more
                   "itt   cs\n"
                   "ldrhcs r3, [r1], #2\n"
                   "strhcs r3, [r0], #2\n"
                   "itt   mi\n"
                   "ldrbmi r3, [r1]\n"
                   "strbmi r3, [r0]\n"
                   "pop   {r0, r4}\n"
                   "bx    lr\n");
}

__attribute__((naked, used, noinline)) void* memset(void* dest, int c, size_t n) {
    __asm volatile("mov   r12, r0\n"
                   "uxtb  r1, r1\n"
                   "orr   r1, r1, r1, lsl #8\n"
                   "orr   r1, r1, r1, lsl #16\n"
                   "subs  r2, #16\n"
                   "blo   2f\n"
                   "1:\n"
                   "str   r1, [r0], #4\n"
                   "str   r1, [r0], #4\n"
                   "str   r1, [r0], #4\n"
                   "str   r1, [r0], #4\n"
                   "subs  r2, #16\n"
                   "bhs   1b\n"
                   "2:\n"
                   "lsls  r3, r2, #29\n"
                   "itt   cs\n"
                   "strcs r1, [r0], #4\n"
                   "strcs r1, [r0], #4\n"
                   "it    mi\n"
                   "strmi r1, [r0], #4\n"
                   "lsls  r3, r2, #31\n"
                   "it    cs\n"
                   "strhcs r1, [r0], #2\n"
                   "it    mi\n"
                   "strbmi r1, [r0]\n"
                   "mov   r0, r12\n"
                   "bx    lr\n");
}

#endif
