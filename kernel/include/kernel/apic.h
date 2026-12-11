/*
 * kernel/apic.h - Local APIC (LAPIC) basics
 */

#ifndef MYOS_KERNEL_APIC_H
#define MYOS_KERNEL_APIC_H

#include <kernel/types.h>

void lapic_init(uint64_t hhdm_offset);
uint32_t lapic_id(void);
void lapic_eoi(void);
int lapic_is_enabled(void);

#endif /* MYOS_KERNEL_APIC_H */
