/*
 * kernel/acpi.h - minimal ACPI/RSDP foundation
 */

#ifndef MYOS_KERNEL_ACPI_H
#define MYOS_KERNEL_ACPI_H

#include <kernel/types.h>

struct acpi_rsdp_v2 {
    char signature[8];
    uint8_t checksum;
    char oemid[6];
    uint8_t revision;
    uint32_t rsdt_address;
    uint32_t length;
    uint64_t xsdt_address;
    uint8_t extended_checksum;
    uint8_t reserved[3];
} __attribute__((packed));

struct acpi_sdt_header {
    char signature[4];
    uint32_t length;
    uint8_t revision;
    uint8_t checksum;
    char oemid[6];
    char oem_table_id[8];
    uint32_t oem_revision;
    uint32_t creator_id;
    uint32_t creator_revision;
} __attribute__((packed));

/* MADT (Multiple APIC Description Table, signature "APIC") */
#define MADT_MAX_IOAPICS 4
#define MADT_MAX_ISO     16
#define MADT_MAX_LAPICS  16

#define MADT_ENTRY_LAPIC          0
#define MADT_ENTRY_IOAPIC         1
#define MADT_ENTRY_ISO            2
#define MADT_ENTRY_NMI_SOURCE     3
#define MADT_ENTRY_LAPIC_NMI      4
#define MADT_ENTRY_LAPIC_ADDR_OVR 5

struct madt_iso {
    uint8_t bus;
    uint8_t irq_source;
    uint32_t gsi;
    uint16_t flags;
    uint8_t valid;
};

struct madt_ioapic_info {
    uint8_t id;
    uint32_t address;
    uint32_t gsi_base;
    uint8_t valid;
};

struct madt_lapic_info {
    uint8_t processor_id;
    uint8_t apic_id;
    uint32_t flags;
    uint8_t valid;
};

struct madt_info {
    uint32_t lapic_address;
    uint32_t flags; /* bit 0: legacy PICs installed */
    size_t ioapic_count;
    size_t iso_count;
    size_t lapic_count;
    struct madt_ioapic_info ioapics[MADT_MAX_IOAPICS];
    struct madt_iso isos[MADT_MAX_ISO];
    struct madt_lapic_info lapics[MADT_MAX_LAPICS];
};

void acpi_init(uint64_t rsdp_addr, uint64_t hhdm_offset);
int  acpi_available(void);
const struct acpi_sdt_header *acpi_find(const char sig[4]);

/* Parse a MADT table buffer into out. Returns 0 on success. */
int  madt_parse(const struct acpi_sdt_header *madt, struct madt_info *out);
/* Convenience: find MADT via ACPI and parse it. Returns 0 on success. */
int  acpi_parse_madt(struct madt_info *out);
/* Resolve ISA IRQ to GSI and flags using MADT overrides (identity if none). */
uint32_t madt_irq_to_gsi(const struct madt_info *madt, uint8_t irq, uint16_t *out_flags);

#endif /* MYOS_KERNEL_ACPI_H */
