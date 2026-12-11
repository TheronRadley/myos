/*
 * kernel/pit.h - Programmable Interval Timer (8254 PIT)
 */

#ifndef MYOS_KERNEL_PIT_H
#define MYOS_KERNEL_PIT_H

#include <kernel/types.h>

void pit_init(uint32_t hz);
uint64_t pit_ticks(void);
uint32_t pit_hz(void);

#endif /* MYOS_KERNEL_PIT_H */
