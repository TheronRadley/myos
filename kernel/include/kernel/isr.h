/*
 * kernel/isr.h - interrupt/exception frame and dispatch
 */

#ifndef MYOS_KERNEL_ISR_H
#define MYOS_KERNEL_ISR_H

#include <kernel/types.h>

struct interrupt_frame {
    /* Pushed by isr_common_stub (last pushed = lowest address). */
    uint64_t r15;
    uint64_t r14;
    uint64_t r13;
    uint64_t r12;
    uint64_t r11;
    uint64_t r10;
    uint64_t r9;
    uint64_t r8;
    uint64_t rbp;
    uint64_t rdi;
    uint64_t rsi;
    uint64_t rdx;
    uint64_t rcx;
    uint64_t rbx;
    uint64_t rax;
    /* Pushed by per-vector stub. */
    uint64_t vector;
    uint64_t error_code;
    /* Pushed by CPU on interrupt/exception entry. */
    uint64_t rip;
    uint64_t cs;
    uint64_t rflags;
    /* NOTE: RSP and SS are pushed by CPU only on privilege-level change.
     * We currently run in ring 0 only; do not read beyond rflags unless
     * (cs & 3) != 0. User-mode support will extend this frame. */
} __attribute__((packed));

typedef void (*irq_handler_t)(struct interrupt_frame *frame, void *ctx);

void isr_dispatch(struct interrupt_frame *frame);
void isr_register_irq_handler(uint8_t irq, irq_handler_t handler, void *ctx, const char *name);
const char *isr_exception_name(uint64_t vector);

#endif /* MYOS_KERNEL_ISR_H */
