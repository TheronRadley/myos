/*
 * kernel/arch/x86_64/pci.c - PCI bus enumeration (mechanism #1)
 */

#include <kernel/pci.h>
#include <kernel/io.h>
#include <kernel/printf.h>
#include <kernel/string.h>

#define PCI_CONFIG_ADDRESS 0xCF8
#define PCI_CONFIG_DATA    0xCFC

static struct pci_device g_devices[PCI_MAX_DEVICES];
static size_t g_device_count = 0;

static inline uint32_t pci_addr(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset) {
    return (uint32_t)((1U << 31) |
                      ((uint32_t)bus << 16) |
                      ((uint32_t)slot << 11) |
                      ((uint32_t)func << 8) |
                      ((uint32_t)offset & 0xFC));
}

uint32_t pci_config_read32(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset) {
    outl(PCI_CONFIG_ADDRESS, pci_addr(bus, slot, func, offset));
    return inl(PCI_CONFIG_DATA);
}

uint16_t pci_config_read16(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset) {
    uint32_t v = pci_config_read32(bus, slot, func, offset);
    return (uint16_t)((v >> ((offset & 2) * 8)) & 0xFFFF);
}

uint8_t pci_config_read8(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset) {
    uint32_t v = pci_config_read32(bus, slot, func, offset);
    return (uint8_t)((v >> ((offset & 3) * 8)) & 0xFF);
}

void pci_config_write32(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset, uint32_t value) {
    outl(PCI_CONFIG_ADDRESS, pci_addr(bus, slot, func, offset));
    outl(PCI_CONFIG_DATA, value);
}

void pci_config_write16(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset, uint16_t value) {
    uint32_t v = pci_config_read32(bus, slot, func, offset);
    uint32_t shift = (offset & 2) * 8;
    v &= ~(0xFFFFu << shift);
    v |= ((uint32_t)value << shift);
    pci_config_write32(bus, slot, func, offset, v);
}

static void pci_add_device(uint8_t bus, uint8_t slot, uint8_t func) {
    if (g_device_count >= PCI_MAX_DEVICES) return;
    struct pci_device *d = &g_devices[g_device_count++];
    k_memset(d, 0, sizeof(*d));
    d->bus = bus;
    d->slot = slot;
    d->func = func;
    d->vendor_id = pci_config_read16(bus, slot, func, 0x00);
    d->device_id = pci_config_read16(bus, slot, func, 0x02);
    uint32_t class_reg = pci_config_read32(bus, slot, func, 0x08);
    d->revision = (uint8_t)(class_reg & 0xFF);
    d->prog_if = (uint8_t)((class_reg >> 8) & 0xFF);
    d->subclass = (uint8_t)((class_reg >> 16) & 0xFF);
    d->class_code = (uint8_t)((class_reg >> 24) & 0xFF);
    d->header_type = (uint8_t)(pci_config_read8(bus, slot, func, 0x0E) & 0x7F);
    d->irq_line = pci_config_read8(bus, slot, func, 0x3C);
}

static const char *pci_class_name(uint8_t class_code) {
    switch (class_code) {
        case 0x01: return "storage";
        case 0x02: return "network";
        case 0x03: return "display";
        case 0x04: return "multimedia";
        case 0x06: return "bridge";
        case 0x0C: return "serial bus";
        default: return "device";
    }
}

static void pci_scan_function(uint8_t bus, uint8_t slot, uint8_t func);

static void pci_scan_bus(uint8_t bus) {
    for (uint8_t slot = 0; slot < 32; slot++) {
        uint16_t vendor = pci_config_read16(bus, slot, 0, 0x00);
        if (vendor == 0xFFFF) continue;
        pci_scan_function(bus, slot, 0);
        uint8_t header = pci_config_read8(bus, slot, 0, 0x0E);
        if (header & 0x80) {
            for (uint8_t func = 1; func < 8; func++) {
                if (pci_config_read16(bus, slot, func, 0x00) != 0xFFFF) {
                    pci_scan_function(bus, slot, func);
                }
            }
        }
    }
}

static void pci_scan_function(uint8_t bus, uint8_t slot, uint8_t func) {
    pci_add_device(bus, slot, func);

    uint8_t class_code = pci_config_read8(bus, slot, func, 0x0B);
    uint8_t subclass = pci_config_read8(bus, slot, func, 0x0A);
    /* PCI-to-PCI bridge */
    if (class_code == 0x06 && subclass == 0x04) {
        uint8_t secondary = pci_config_read8(bus, slot, func, 0x19);
        pci_scan_bus(secondary);
    }
}

void pci_init(void) {
    g_device_count = 0;
    k_memset(g_devices, 0, sizeof(g_devices));

    uint8_t header = pci_config_read8(0, 0, 0, 0x0E);
    if ((header & 0x80) == 0) {
        pci_scan_bus(0);
    } else {
        for (uint8_t func = 0; func < 8; func++) {
            if (pci_config_read16(0, 0, func, 0x00) == 0xFFFF) continue;
            pci_scan_bus(func);
        }
    }

    kprintf("[pci] enumerated %lu device(s)\n", (unsigned long)g_device_count);
    for (size_t i = 0; i < g_device_count && i < 24; i++) {
        const struct pci_device *d = &g_devices[i];
        kprintf("[pci] %02x:%02x.%u vendor=%04x device=%04x class=%02x/%02x (%s) irq=%u\n",
                (unsigned)d->bus, (unsigned)d->slot, (unsigned)d->func,
                (unsigned)d->vendor_id, (unsigned)d->device_id,
                (unsigned)d->class_code, (unsigned)d->subclass,
                pci_class_name(d->class_code), (unsigned)d->irq_line);
    }
    if (g_device_count > 24) {
        kprintf("[pci] ... %lu more devices not shown\n", (unsigned long)(g_device_count - 24));
    }
}

size_t pci_device_count(void) { return g_device_count; }
const struct pci_device *pci_get_device(size_t index) {
    if (index >= g_device_count) return NULL;
    return &g_devices[index];
}
