/*
 * kernel/arch/x86_64/idt.c - Interrupt Descriptor Table
 */

#include <kernel/idt.h>
#include <kernel/gdt.h>
#include <kernel/string.h>

struct idt_entry {
    uint16_t offset_low;
    uint16_t selector;
    uint8_t  ist;
    uint8_t  type_attr;
    uint16_t offset_mid;
    uint32_t offset_high;
    uint32_t zero;
} __attribute__((packed));

struct idt_ptr {
    uint16_t limit;
    uint64_t base;
} __attribute__((packed));

static struct idt_entry idt[256];
static struct idt_ptr   g_idt_ptr;

extern uint64_t isr_stub_table[];

void idt_set_gate(uint8_t vector, uint64_t handler, uint8_t flags, uint8_t ist) {
    idt[vector].offset_low  = (uint16_t)(handler & 0xFFFF);
    idt[vector].selector    = GDT_KERNEL_CODE;
    idt[vector].ist         = ist & 0x7;
    idt[vector].type_attr   = flags;
    idt[vector].offset_mid  = (uint16_t)((handler >> 16) & 0xFFFF);
    idt[vector].offset_high = (uint32_t)((handler >> 32) & 0xFFFFFFFF);
    idt[vector].zero        = 0;
}

void idt_load(void) {
    __asm__ volatile ("lidt %0" : : "m"(g_idt_ptr));
}

void idt_init(void) {
    k_memset(&idt, 0, sizeof(idt));

    for (uint16_t i = 0; i < 256; i++) {
        uint8_t ist = 0;
        /* Use IST1 for double fault (vector 8) for a safe stack. */
        if (i == 8) {
            ist = 1;
        }
        idt_set_gate((uint8_t)i, isr_stub_table[i], IDT_GATE_INTERRUPT, ist);
    }

    g_idt_ptr.limit = (uint16_t)(sizeof(idt) - 1);
    g_idt_ptr.base  = (uint64_t)&idt;
    idt_load();
}
