/*
 * kernel/idt.h - Interrupt Descriptor Table (x86_64)
 */

#ifndef MYOS_KERNEL_IDT_H
#define MYOS_KERNEL_IDT_H

#include <kernel/types.h>

#define IDT_GATE_INTERRUPT 0x8E
#define IDT_GATE_TRAP      0x8F
#define IDT_GATE_USER_INT  0xEE

void idt_init(void);
void idt_set_gate(uint8_t vector, uint64_t handler, uint8_t flags, uint8_t ist);
void idt_load(void);

#endif /* MYOS_KERNEL_IDT_H */
