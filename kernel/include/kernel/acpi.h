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

/* -------------------------------------------------------------------------- */
/* HPET (High Precision Event Timer)                                          */
/* -------------------------------------------------------------------------- */

struct acpi_hpet_info {
    uint8_t hardware_rev_id;
    uint8_t comparator_count;
    uint8_t counter_size_64;
    uint8_t legacy_replacement;
    uint16_t pci_vendor_id;
    uint64_t base_address;      /* MMIO base (physical) */
    uint8_t hpet_number;
    uint16_t minimum_tick;      /* femtoseconds / tick in periodic mode (min) */
    uint8_t page_protection;
    uint8_t valid;
};

/* Parse an HPET ACPI table. Returns 0 on success. */
int acpi_parse_hpet(const struct acpi_sdt_header *hpet, struct acpi_hpet_info *out);
/* Convenience: find HPET table via ACPI and parse it. */
int acpi_parse_hpet_table(struct acpi_hpet_info *out);

/* -------------------------------------------------------------------------- */
/* MCFG (PCI Express MMCONFIG)                                                */
/* -------------------------------------------------------------------------- */

#define ACPI_MCFG_MAX_ENTRIES 4

struct acpi_mcfg_entry {
    uint64_t base_address;  /* ECAM base (physical) */
    uint16_t segment;
    uint8_t start_bus;
    uint8_t end_bus;
    uint8_t valid;
};

struct acpi_mcfg_info {
    size_t entry_count;
    struct acpi_mcfg_entry entries[ACPI_MCFG_MAX_ENTRIES];
};

/* Parse an MCFG ACPI table. Returns 0 on success. */
int acpi_parse_mcfg(const struct acpi_sdt_header *mcfg, struct acpi_mcfg_info *out);
/* Convenience: find MCFG table via ACPI and parse it. */
int acpi_parse_mcfg_table(struct acpi_mcfg_info *out);

/* -------------------------------------------------------------------------- */
/* FADT (Fixed ACPI Description Table, signature 'FACP')                      */
/* -------------------------------------------------------------------------- */

/* Generic Address Structure (ACPI GAS) */
struct acpi_gas {
    uint8_t address_space_id;   /* 0=system memory, 1=system I/O */
    uint8_t register_bit_width;
    uint8_t register_bit_offset;
    uint8_t access_size;
    uint64_t address;
};

struct acpi_fadt_info {
    uint32_t sci_int;
    uint32_t smi_cmd;
    uint8_t acpi_enable;
    uint8_t acpi_disable;
    uint32_t pm1a_cnt_blk;
    uint32_t pm1b_cnt_blk;
    uint32_t pm_tmr_blk;
    uint8_t pm_tmr_len;
    uint16_t iapc_boot_arch;
    uint32_t flags;
    struct acpi_gas reset_reg;
    uint8_t reset_value;
    uint8_t century;
    uint64_t dsdt_address; /* prefers X_DSDT when present */
    uint8_t valid;
};

/* FADT flags */
#define ACPI_FADT_RESET_REG_SUP (1u << 10)
#define ACPI_FADT_HW_REDUCED    (1u << 20)
#define ACPI_FADT_TMR_VAL_EXT   (1u << 8)

/* IAPC_BOOT_ARCH bits */
#define ACPI_IAPC_LEGACY_DEVICES  (1u << 0)
#define ACPI_IAPC_8042            (1u << 1)
#define ACPI_IAPC_NO_VGA          (1u << 2)
#define ACPI_IAPC_NO_MSI          (1u << 3)

/* Parse a FADT ('FACP') table. Returns 0 on success. */
int acpi_parse_fadt(const struct acpi_sdt_header *fadt, struct acpi_fadt_info *out);
/* Convenience: find FADT table via ACPI and parse it. */
int acpi_parse_fadt_table(struct acpi_fadt_info *out);

/* Attempt ACPI reset via FADT reset register. Returns only on failure. */
void acpi_reset(const struct acpi_fadt_info *fadt);

#endif /* MYOS_KERNEL_ACPI_H */
