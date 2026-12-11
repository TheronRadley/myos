/*
 * kernel/pci.h - PCI bus enumeration (mechanism #1)
 */

#ifndef MYOS_KERNEL_PCI_H
#define MYOS_KERNEL_PCI_H

#include <kernel/types.h>

struct pci_device {
    uint8_t bus;
    uint8_t slot;
    uint8_t func;
    uint16_t vendor_id;
    uint16_t device_id;
    uint8_t class_code;
    uint8_t subclass;
    uint8_t prog_if;
    uint8_t revision;
    uint8_t header_type;
    uint8_t irq_line;
};

#define PCI_MAX_DEVICES 128

uint32_t pci_config_read32(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset);
uint16_t pci_config_read16(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset);
uint8_t  pci_config_read8(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset);
void     pci_config_write32(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset, uint32_t value);
void     pci_config_write16(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset, uint16_t value);

/* Optional ECAM (MMCONFIG) support. Configure before pci_init() to use MMIO
 * config access for buses within the ECAM window. Falls back to legacy port I/O
 * (0xCF8/0xCFC) when ECAM is not configured or the bus is out of range. */
void pci_ecam_configure(uint64_t base_phys, uint8_t start_bus, uint8_t end_bus, uint64_t hhdm_offset);
int  pci_ecam_active(void);

void pci_init(void);
size_t pci_device_count(void);
const struct pci_device *pci_get_device(size_t index);

#endif /* MYOS_KERNEL_PCI_H */
