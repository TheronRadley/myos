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

void acpi_init(uint64_t rsdp_addr, uint64_t hhdm_offset);
int  acpi_available(void);
const struct acpi_sdt_header *acpi_find(const char sig[4]);

#endif /* MYOS_KERNEL_ACPI_H */
