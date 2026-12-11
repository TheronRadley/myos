/*
 * kernel/percpu.h - per-CPU data groundwork (single-core for now)
 */

#ifndef MYOS_KERNEL_PERCPU_H
#define MYOS_KERNEL_PERCPU_H

#include <kernel/types.h>

struct cpu_local {
    uint32_t cpu_index;
    uint32_t lapic_id;
    uint64_t kernel_stack_top;
    uint64_t ticks;
};

void percpu_init(void);
struct cpu_local *percpu_current(void);

#endif /* MYOS_KERNEL_PERCPU_H */
