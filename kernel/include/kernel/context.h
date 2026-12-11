/*
 * kernel/context.h - context switch groundwork
 *
 * Minimal cooperative/preemptive context switch primitive.
 * Scheduler/process subsystem will build on this in later phases.
 */

#ifndef MYOS_KERNEL_CONTEXT_H
#define MYOS_KERNEL_CONTEXT_H

#include <kernel/types.h>

struct cpu_context {
    uint64_t r15;
    uint64_t r14;
    uint64_t r13;
    uint64_t r12;
    uint64_t rbx;
    uint64_t rbp;
    uint64_t rip;
} __attribute__((packed));

/* Switch stacks: save current callee-saved state on current stack, store RSP
 * into *old_rsp, load new_rsp, restore callee-saved state, return. */
void context_switch(uint64_t *old_rsp, uint64_t new_rsp);

#endif /* MYOS_KERNEL_CONTEXT_H */
