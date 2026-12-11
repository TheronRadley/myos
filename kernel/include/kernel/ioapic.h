/*
 * kernel/ioapic.h - I/O APIC support
 */
#ifndef MYOS_KERNEL_IOAPIC_H
#define MYOS_KERNEL_IOAPIC_H

#include <kernel/types.h>

struct madt_info;

void ioapic_init(uint64_t hhdm_offset, uint64_t ioapic_phys, uint32_t gsi_base);
int  ioapic_is_ready(void);
uint32_t ioapic_read(uint8_t reg);
void ioapic_write(uint8_t reg, uint32_t value);
uint64_t ioapic_read_redir(uint8_t index);
void ioapic_write_redir(uint8_t index, uint64_t value);
void ioapic_mask(uint8_t index);
void ioapic_unmask(uint8_t index);
int  ioapic_route_gsi(uint32_t gsi, uint8_t vector, uint8_t dest_apic_id, uint16_t iso_flags, int masked);
int  ioapic_route_isa_irq(uint8_t irq, uint8_t dest_apic_id, const struct madt_info *madt, int masked);
uint8_t ioapic_max_redir(void);
uint32_t ioapic_gsi_base(void);

#endif /* MYOS_KERNEL_IOAPIC_H */
