/*
 * kernel/arch/x86_64/isr.c - interrupt/exception dispatch
 */

#include <kernel/isr.h>
#include <kernel/printf.h>
#include <kernel/pic.h>
#include <kernel/apic.h>
#include <kernel/io.h>
#include <kernel/sched.h>

#define IRQ_BASE 32
#define IRQ_COUNT 16

struct irq_handler_entry {
    irq_handler_t handler;
    void *ctx;
    const char *name;
};

static struct irq_handler_entry g_irq_handlers[IRQ_COUNT];

static const char *g_exception_names[32] = {
    "Divide-by-zero",
    "Debug",
    "NMI",
    "Breakpoint",
    "Overflow",
    "Bound Range Exceeded",
    "Invalid Opcode",
    "Device Not Available",
    "Double Fault",
    "Coprocessor Segment Overrun",
    "Invalid TSS",
    "Segment Not Present",
    "Stack-Segment Fault",
    "General Protection Fault",
    "Page Fault",
    "Reserved",
    "x87 Floating-Point Exception",
    "Alignment Check",
    "Machine Check",
    "SIMD Floating-Point Exception",
    "Virtualization Exception",
    "Control Protection Exception",
    "Reserved",
    "Reserved",
    "Reserved",
    "Reserved",
    "Reserved",
    "Reserved",
    "Hypervisor Injection Exception",
    "VMM Communication Exception",
    "Security Exception",
    "Reserved"
};

const char *isr_exception_name(uint64_t vector) {
    if (vector < 32) {
        return g_exception_names[vector];
    }
    return "Unknown";
}

void isr_register_irq_handler(uint8_t irq, irq_handler_t handler, void *ctx, const char *name) {
    if (irq >= IRQ_COUNT) {
        return;
    }
    g_irq_handlers[irq].handler = handler;
    g_irq_handlers[irq].ctx = ctx;
    g_irq_handlers[irq].name = name;
}

static inline uint64_t read_cr2(void) {
    uint64_t v;
    __asm__ volatile ("mov %%cr2, %0" : "=r"(v));
    return v;
}

static void dump_frame(const struct interrupt_frame *f) {
    kprintf("  vector=%lu (%s) error=0x%lx\n", f->vector, isr_exception_name(f->vector), f->error_code);
    kprintf("  rip=0x%lx cs=0x%lx rflags=0x%lx\n", f->rip, f->cs, f->rflags);
    kprintf("  rax=0x%lx rbx=0x%lx rcx=0x%lx rdx=0x%lx\n", f->rax, f->rbx, f->rcx, f->rdx);
    kprintf("  rsi=0x%lx rdi=0x%lx rbp=0x%lx\n", f->rsi, f->rdi, f->rbp);
    kprintf("  r8 =0x%lx r9 =0x%lx r10=0x%lx r11=0x%lx\n", f->r8, f->r9, f->r10, f->r11);
    kprintf("  r12=0x%lx r13=0x%lx r14=0x%lx r15=0x%lx\n", f->r12, f->r13, f->r14, f->r15);
    if (f->vector == 14) {
        kprintf("  cr2=0x%lx (page fault address)\n", read_cr2());
    }
}

static void exception_panic(struct interrupt_frame *frame) {
    kprintf("\n[EXCEPTION] CPU exception %lu: %s\n", frame->vector, isr_exception_name(frame->vector));
    dump_frame(frame);
    kprintf("System halted.\n");
    for (;;) {
        __asm__ volatile ("cli; hlt");
    }
}

void isr_dispatch(struct interrupt_frame *frame) {
    if (frame->vector < 32) {
        /* Breakpoint: report and continue (useful for early self-tests). */
        if (frame->vector == 3) {
            kprintf("[EXCEPTION] Breakpoint (#BP) at rip=0x%lx\n", frame->rip);
            return;
        }
        exception_panic(frame);
        return;
    }

    if (frame->vector >= IRQ_BASE && frame->vector < IRQ_BASE + IRQ_COUNT) {
        uint8_t irq = (uint8_t)(frame->vector - IRQ_BASE);
        struct irq_handler_entry *e = &g_irq_handlers[irq];
        if (e->handler != NULL) {
            e->handler(frame, e->ctx);
        }
        if (lapic_is_enabled()) {
            lapic_eoi();
        } else {
            pic_send_eoi(irq);
        }
        /* Timer tick: run scheduler after EOI so preemption is safe. */
        if (irq == 0) {
            sched_tick();
        }
        return;
    }

    /* Spurious or unknown interrupt: log and ignore. */
    if (frame->vector == 255) {
        /* Spurious APIC interrupt - do not send EOI. */
        return;
    }

    kprintf("[ISR] Unexpected interrupt vector %lu\n", frame->vector);
}
