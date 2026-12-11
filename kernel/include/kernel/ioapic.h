/*
 * kernel/ioapic.h - I/O APIC basics
 */

#ifndef MYOS_KERNEL_IOAPIC_H
#define MYOS_KERNEL_IOAPIC_H

#include <kernel/types.h>

void ioapic_init(uint64_t hhdm_offset, uint64_t ioapic_phys);
uint32_t ioapic_read(uint8_t reg);
void ioapic_write(uint8_t reg, uint32_t value);
int ioapic_is_enabled(void);

#endif /* MYOS_KERNEL_IOAPIC_H */
