/*
 * kernel/arch/x86_64/acpi.c - minimal ACPI foundation (RSDP/RSDT/XSDT)
 */

#include <kernel/acpi.h>
#include <kernel/printf.h>
#include <kernel/string.h>
#include <kernel/io.h>

static uint64_t g_hhdm = 0;
static const struct acpi_rsdp_v2 *g_rsdp = NULL;
static const struct acpi_sdt_header *g_rsdt = NULL;
static const struct acpi_sdt_header *g_xsdt = NULL;
static int g_available = 0;

static uint8_t checksum8(const void *ptr, size_t len) {
    const uint8_t *p = (const uint8_t *)ptr;
    uint8_t sum = 0;
    for (size_t i = 0; i < len; i++) sum = (uint8_t)(sum + p[i]);
    return sum;
}

static inline void *phys_to_virt(uint64_t phys) {
    return (void *)(uintptr_t)(g_hhdm + phys);
}

static void print_sig4(const char sig[4]) {
    char buf[5];
    buf[0] = sig[0]; buf[1] = sig[1]; buf[2] = sig[2]; buf[3] = sig[3]; buf[4] = '\0';
    kprintf("%s", buf);
}

int acpi_available(void) { return g_available; }

static const struct acpi_sdt_header *acpi_get_table_rsdt(uint32_t index) {
    if (!g_rsdt) return NULL;
    uint32_t entries = (uint32_t)((g_rsdt->length - (uint32_t)sizeof(struct acpi_sdt_header)) / 4U);
    if (index >= entries) return NULL;
    const uint32_t *ptrs = (const uint32_t *)((const uint8_t *)g_rsdt + sizeof(struct acpi_sdt_header));
    return (const struct acpi_sdt_header *)phys_to_virt(ptrs[index]);
}

static const struct acpi_sdt_header *acpi_get_table_xsdt(uint32_t index) {
    if (!g_xsdt) return NULL;
    uint32_t entries = (uint32_t)((g_xsdt->length - (uint32_t)sizeof(struct acpi_sdt_header)) / 8U);
    if (index >= entries) return NULL;
    const uint64_t *ptrs = (const uint64_t *)((const uint8_t *)g_xsdt + sizeof(struct acpi_sdt_header));
    return (const struct acpi_sdt_header *)phys_to_virt(ptrs[index]);
}

static uint32_t acpi_table_count(void) {
    if (g_xsdt) return (g_xsdt->length - (uint32_t)sizeof(struct acpi_sdt_header)) / 8;
    if (g_rsdt) return (g_rsdt->length - (uint32_t)sizeof(struct acpi_sdt_header)) / 4;
    return 0;
}

static const struct acpi_sdt_header *acpi_get_table(uint32_t index) {
    if (g_xsdt) return acpi_get_table_xsdt(index);
    return acpi_get_table_rsdt(index);
}

const struct acpi_sdt_header *acpi_find(const char sig[4]) {
    uint32_t n = acpi_table_count();
    for (uint32_t i = 0; i < n; i++) {
        const struct acpi_sdt_header *h = acpi_get_table(i);
        if (!h) continue;
        if (k_memcmp(h->signature, sig, 4) == 0) return h;
    }
    return NULL;
}

void acpi_init(uint64_t rsdp_addr, uint64_t hhdm_offset) {
    g_hhdm = hhdm_offset;
    g_rsdp = NULL;
    g_rsdt = NULL;
    g_xsdt = NULL;
    g_available = 0;

    if (rsdp_addr == 0) {
        kprintf("[acpi] no RSDP provided by bootloader\n");
        return;
    }

    /*
     * Limine gives an address (may be HHDM-mapped or physical depending on context).
     * If it looks like a HHDM address, use it directly; otherwise convert.
     */
    const struct acpi_rsdp_v2 *rsdp;
    if (rsdp_addr >= g_hhdm) {
        rsdp = (const struct acpi_rsdp_v2 *)(uintptr_t)rsdp_addr;
    } else {
        rsdp = (const struct acpi_rsdp_v2 *)phys_to_virt(rsdp_addr);
    }

    if (k_memcmp(rsdp->signature, "RSD PTR ", 8) != 0) {
        kprintf("[acpi] invalid RSDP signature\n");
        return;
    }

    /* Validate checksum (v1: first 20 bytes) */
    if (checksum8(rsdp, 20) != 0) {
        kprintf("[acpi] RSDP v1 checksum invalid\n");
        return;
    }

    g_rsdp = rsdp;
    char oem[7];
    k_memcpy(oem, rsdp->oemid, 6);
    oem[6] = '\0';
    kprintf("[acpi] RSDP found rev=%u oem='%s'\n", (unsigned)rsdp->revision, oem);

    if (rsdp->revision >= 2 && rsdp->xsdt_address != 0) {
        g_xsdt = (const struct acpi_sdt_header *)phys_to_virt(rsdp->xsdt_address);
        if (checksum8(g_xsdt, g_xsdt->length) != 0) {
            kprintf("[acpi] XSDT checksum invalid\n");
            g_xsdt = NULL;
        }
    }

    if (!g_xsdt && rsdp->rsdt_address != 0) {
        g_rsdt = (const struct acpi_sdt_header *)phys_to_virt((uint64_t)rsdp->rsdt_address);
        if (checksum8(g_rsdt, g_rsdt->length) != 0) {
            kprintf("[acpi] RSDT checksum invalid\n");
            g_rsdt = NULL;
        }
    }

    if (!g_rsdt && !g_xsdt) {
        kprintf("[acpi] no valid RSDT/XSDT\n");
        return;
    }

    g_available = 1;
    uint32_t n = acpi_table_count();
    kprintf("[acpi] %s has %u table(s):",
            g_xsdt ? "XSDT" : "RSDT", (unsigned)n);
    for (uint32_t i = 0; i < n; i++) {
        const struct acpi_sdt_header *h = acpi_get_table(i);
        if (!h) continue;
        kprintf(" ");
        print_sig4(h->signature);
    }
    kprintf("\n");
}

/* -------------------------------------------------------------------------- */
/* MADT parsing                                                               */
/* -------------------------------------------------------------------------- */

int madt_parse(const struct acpi_sdt_header *madt, struct madt_info *out) {
    if (!madt || !out) return -1;
    k_memset(out, 0, sizeof(*out));

    if (k_memcmp(madt->signature, "APIC", 4) != 0) {
        kprintf("[acpi] MADT signature mismatch\n");
        return -1;
    }
    if (madt->length < sizeof(struct acpi_sdt_header) + 8) {
        kprintf("[acpi] MADT too small\n");
        return -1;
    }

    const uint8_t *base = (const uint8_t *)madt;
    /* Local APIC address is at offset 36, flags at 40 */
    uint32_t lapic_addr;
    uint32_t flags;
    k_memcpy(&lapic_addr, base + 36, sizeof(lapic_addr));
    k_memcpy(&flags, base + 40, sizeof(flags));
    out->lapic_address = lapic_addr;
    out->flags = flags;

    size_t off = sizeof(struct acpi_sdt_header) + 8;
    while (off + 2 <= madt->length) {
        uint8_t type = base[off];
        uint8_t len = base[off + 1];
        if (len < 2 || off + len > madt->length) {
            kprintf("[acpi] MADT entry invalid (type=%u len=%u off=%lu)\n",
                    (unsigned)type, (unsigned)len, (unsigned long)off);
            break;
        }

        const uint8_t *e = base + off;
        switch (type) {
            case MADT_ENTRY_LAPIC: {
                if (len >= 8 && out->lapic_count < MADT_MAX_LAPICS) {
                    struct madt_lapic_info *li = &out->lapics[out->lapic_count++];
                    li->processor_id = e[2];
                    li->apic_id = e[3];
                    k_memcpy(&li->flags, e + 4, 4);
                    li->valid = 1;
                }
                break;
            }
            case MADT_ENTRY_IOAPIC: {
                if (len >= 12 && out->ioapic_count < MADT_MAX_IOAPICS) {
                    struct madt_ioapic_info *io = &out->ioapics[out->ioapic_count++];
                    io->id = e[2];
                    /* e[3] reserved */
                    k_memcpy(&io->address, e + 4, 4);
                    k_memcpy(&io->gsi_base, e + 8, 4);
                    io->valid = 1;
                }
                break;
            }
            case MADT_ENTRY_ISO: {
                if (len >= 10 && out->iso_count < MADT_MAX_ISO) {
                    struct madt_iso *iso = &out->isos[out->iso_count++];
                    iso->bus = e[2];
                    iso->irq_source = e[3];
                    k_memcpy(&iso->gsi, e + 4, 4);
                    k_memcpy(&iso->flags, e + 8, 2);
                    iso->valid = 1;
                }
                break;
            }
            case MADT_ENTRY_LAPIC_ADDR_OVR: {
                if (len >= 12) {
                    uint64_t addr64;
                    k_memcpy(&addr64, e + 4, 8);
                    out->lapic_address = (uint32_t)addr64; /* keep low 32; usually <4GiB */
                    kprintf("[acpi] MADT LAPIC address override: 0x%lx\n", (unsigned long)addr64);
                }
                break;
            }
            default:
                /* Ignore other entry types for now (NMI, x2APIC, etc.) */
                break;
        }

        off += len;
    }

    kprintf("[acpi] MADT: lapic=0x%x flags=0x%x ioapics=%lu isos=%lu lapics=%lu\n",
            (unsigned)out->lapic_address, (unsigned)out->flags,
            (unsigned long)out->ioapic_count, (unsigned long)out->iso_count,
            (unsigned long)out->lapic_count);
    for (size_t i = 0; i < out->ioapic_count; i++) {
        const struct madt_ioapic_info *io = &out->ioapics[i];
        kprintf("[acpi]  ioapic id=%u addr=0x%x gsi_base=%u\n",
                (unsigned)io->id, (unsigned)io->address, (unsigned)io->gsi_base);
    }
    for (size_t i = 0; i < out->iso_count; i++) {
        const struct madt_iso *iso = &out->isos[i];
        kprintf("[acpi]  iso bus=%u irq=%u -> gsi=%u flags=0x%x\n",
                (unsigned)iso->bus, (unsigned)iso->irq_source,
                (unsigned)iso->gsi, (unsigned)iso->flags);
    }

    return 0;
}

int acpi_parse_madt(struct madt_info *out) {
    if (!out) return -1;
    k_memset(out, 0, sizeof(*out));
    if (!g_available) return -1;
    const struct acpi_sdt_header *madt = acpi_find("APIC");
    if (!madt) {
        kprintf("[acpi] MADT (APIC) table not found\n");
        return -1;
    }
    return madt_parse(madt, out);
}

uint32_t madt_irq_to_gsi(const struct madt_info *madt, uint8_t irq, uint16_t *out_flags) {
    if (out_flags) *out_flags = 0; /* default: conforming (edge, active high) */
    if (!madt) return irq;
    for (size_t i = 0; i < madt->iso_count; i++) {
        const struct madt_iso *iso = &madt->isos[i];
        if (iso->valid && iso->bus == 0 && iso->irq_source == irq) {
            if (out_flags) *out_flags = iso->flags;
            return iso->gsi;
        }
    }
    return irq;
}

/* -------------------------------------------------------------------------- */
/* HPET parsing                                                               */
/* -------------------------------------------------------------------------- */

int acpi_parse_hpet(const struct acpi_sdt_header *hpet, struct acpi_hpet_info *out) {
    if (!hpet || !out) return -1;
    k_memset(out, 0, sizeof(*out));

    if (k_memcmp(hpet->signature, "HPET", 4) != 0) {
        kprintf("[acpi] HPET signature mismatch\n");
        return -1;
    }
    /* HPET table is 56 bytes minimum (header + 20 bytes body) */
    if (hpet->length < sizeof(struct acpi_sdt_header) + 20) {
        kprintf("[acpi] HPET table too small (%u)\n", (unsigned)hpet->length);
        return -1;
    }

    const uint8_t *base = (const uint8_t *)hpet;
    uint32_t event_timer_block_id;
    k_memcpy(&event_timer_block_id, base + 36, sizeof(event_timer_block_id));

    out->hardware_rev_id = (uint8_t)(event_timer_block_id & 0xFFu);
    out->comparator_count = (uint8_t)((event_timer_block_id >> 8) & 0x1Fu);
    out->counter_size_64 = (uint8_t)((event_timer_block_id >> 13) & 1u);
    out->legacy_replacement = (uint8_t)((event_timer_block_id >> 15) & 1u);
    out->pci_vendor_id = (uint16_t)((event_timer_block_id >> 16) & 0xFFFFu);

    /* Base address GAS at offset 40 (12 bytes): space(1) bit_width(1) bit_off(1) access(1) addr(8) */
    uint8_t address_space_id = base[40];
    /* uint8_t bit_width = base[41]; */
    /* uint8_t bit_offset = base[42]; */
    /* uint8_t access_size = base[43]; */
    uint64_t base_address = 0;
    k_memcpy(&base_address, base + 44, sizeof(base_address));

    if (address_space_id != 0) {
        kprintf("[acpi] HPET unsupported address space %u\n", (unsigned)address_space_id);
        return -1;
    }
    out->base_address = base_address;

    out->hpet_number = base[52];
    k_memcpy(&out->minimum_tick, base + 53, sizeof(out->minimum_tick));
    out->page_protection = base[55];
    out->valid = 1;

    kprintf("[acpi] HPET: base=0x%lx rev=%u comparators=%u %s legacy=%u vendor=0x%04x min_tick=%u\n",
            (unsigned long)out->base_address,
            (unsigned)out->hardware_rev_id,
            (unsigned)out->comparator_count,
            out->counter_size_64 ? "64-bit" : "32-bit",
            (unsigned)out->legacy_replacement,
            (unsigned)out->pci_vendor_id,
            (unsigned)out->minimum_tick);
    return 0;
}

int acpi_parse_hpet_table(struct acpi_hpet_info *out) {
    if (!out) return -1;
    k_memset(out, 0, sizeof(*out));
    if (!g_available) return -1;
    const struct acpi_sdt_header *hpet = acpi_find("HPET");
    if (!hpet) {
        kprintf("[acpi] HPET table not found\n");
        return -1;
    }
    return acpi_parse_hpet(hpet, out);
}

/* -------------------------------------------------------------------------- */
/* MCFG parsing                                                               */
/* -------------------------------------------------------------------------- */

int acpi_parse_mcfg(const struct acpi_sdt_header *mcfg, struct acpi_mcfg_info *out) {
    if (!mcfg || !out) return -1;
    k_memset(out, 0, sizeof(*out));

    if (k_memcmp(mcfg->signature, "MCFG", 4) != 0) {
        kprintf("[acpi] MCFG signature mismatch\n");
        return -1;
    }
    /* Header + 8 reserved bytes */
    if (mcfg->length < sizeof(struct acpi_sdt_header) + 8) {
        kprintf("[acpi] MCFG table too small (%u)\n", (unsigned)mcfg->length);
        return -1;
    }

    const uint8_t *base = (const uint8_t *)mcfg;
    size_t off = sizeof(struct acpi_sdt_header) + 8;
    while (off + 16 <= mcfg->length && out->entry_count < ACPI_MCFG_MAX_ENTRIES) {
        struct acpi_mcfg_entry *e = &out->entries[out->entry_count];
        k_memcpy(&e->base_address, base + off + 0, 8);
        k_memcpy(&e->segment,      base + off + 8, 2);
        e->start_bus = base[off + 10];
        e->end_bus   = base[off + 11];
        /* bytes 12..15 reserved */
        e->valid = 1;
        out->entry_count++;
        off += 16;
    }

    if (out->entry_count == 0) {
        kprintf("[acpi] MCFG has no configuration entries\n");
        return -1;
    }

    kprintf("[acpi] MCFG: %lu entry(ies)\n", (unsigned long)out->entry_count);
    for (size_t i = 0; i < out->entry_count; i++) {
        const struct acpi_mcfg_entry *e = &out->entries[i];
        kprintf("[acpi]  ecam seg=%u bus=%u-%u base=0x%lx\n",
                (unsigned)e->segment, (unsigned)e->start_bus, (unsigned)e->end_bus,
                (unsigned long)e->base_address);
    }
    return 0;
}

int acpi_parse_mcfg_table(struct acpi_mcfg_info *out) {
    if (!out) return -1;
    k_memset(out, 0, sizeof(*out));
    if (!g_available) return -1;
    const struct acpi_sdt_header *mcfg = acpi_find("MCFG");
    if (!mcfg) {
        kprintf("[acpi] MCFG table not found\n");
        return -1;
    }
    return acpi_parse_mcfg(mcfg, out);
}

/* -------------------------------------------------------------------------- */
/* FADT parsing                                                               */
/* -------------------------------------------------------------------------- */

static void acpi_parse_gas(const uint8_t *p, struct acpi_gas *out) {
    out->address_space_id = p[0];
    out->register_bit_width = p[1];
    out->register_bit_offset = p[2];
    out->access_size = p[3];
    k_memcpy(&out->address, p + 4, 8);
}

int acpi_parse_fadt(const struct acpi_sdt_header *fadt, struct acpi_fadt_info *out) {
    if (!fadt || !out) return -1;
    k_memset(out, 0, sizeof(*out));

    if (k_memcmp(fadt->signature, "FACP", 4) != 0) {
        kprintf("[acpi] FADT signature mismatch\n");
        return -1;
    }
    /* Minimum useful FADT: header + fields up to PM_TMR_LEN (offset 92). */
    if (fadt->length < 92) {
        kprintf("[acpi] FADT too small (%u)\n", (unsigned)fadt->length);
        return -1;
    }

    const uint8_t *b = (const uint8_t *)fadt;
    uint32_t len = fadt->length;

    uint32_t dsdt32 = 0;
    k_memcpy(&dsdt32, b + 40, 4);
    out->dsdt_address = dsdt32;

    {
        uint16_t sci = 0;
        k_memcpy(&sci, b + 46, 2);
        out->sci_int = sci;
    }
    k_memcpy(&out->smi_cmd, b + 48, 4);
    out->acpi_enable = b[52];
    out->acpi_disable = b[53];
    k_memcpy(&out->pm1a_cnt_blk, b + 64, 4);
    k_memcpy(&out->pm1b_cnt_blk, b + 68, 4);
    k_memcpy(&out->pm_tmr_blk, b + 76, 4);
    out->pm_tmr_len = b[91];

    if (len >= 109) out->century = b[108];
    if (len >= 112) {
        k_memcpy(&out->iapc_boot_arch, b + 109, 2);
    }
    if (len >= 116) {
        k_memcpy(&out->flags, b + 112, 4);
    }
    if (len >= 129) {
        acpi_parse_gas(b + 116, &out->reset_reg);
        out->reset_value = b[128];
    }
    if (len >= 148) {
        uint64_t x_dsdt = 0;
        k_memcpy(&x_dsdt, b + 140, 8);
        if (x_dsdt != 0) out->dsdt_address = x_dsdt;
    }

    out->valid = 1;

    kprintf("[acpi] FADT: sci_int=%u smi_cmd=0x%x acpi_en=%u/%u pm1a=0x%x pm_tmr=0x%x(len=%u)\n",
            (unsigned)out->sci_int, (unsigned)out->smi_cmd,
            (unsigned)out->acpi_enable, (unsigned)out->acpi_disable,
            (unsigned)out->pm1a_cnt_blk, (unsigned)out->pm_tmr_blk,
            (unsigned)out->pm_tmr_len);
    kprintf("[acpi] FADT: flags=0x%x reset=%s(i/o=%u addr=0x%lx val=0x%x) century=%u dsdt=0x%lx\n",
            (unsigned)out->flags,
            (out->flags & ACPI_FADT_RESET_REG_SUP) ? "supported" : "not-advertised",
            (unsigned)out->reset_reg.address_space_id,
            (unsigned long)out->reset_reg.address,
            (unsigned)out->reset_value,
            (unsigned)out->century,
            (unsigned long)out->dsdt_address);
    kprintf("[acpi] FADT: boot_arch=0x%x (8042=%s legacy=%s vga=%s)\n",
            (unsigned)out->iapc_boot_arch,
            (out->iapc_boot_arch & ACPI_IAPC_8042) ? "yes" : "no",
            (out->iapc_boot_arch & ACPI_IAPC_LEGACY_DEVICES) ? "yes" : "no",
            (out->iapc_boot_arch & ACPI_IAPC_NO_VGA) ? "no" : "yes");

    return 0;
}

int acpi_parse_fadt_table(struct acpi_fadt_info *out) {
    if (!out) return -1;
    k_memset(out, 0, sizeof(*out));
    if (!g_available) return -1;
    const struct acpi_sdt_header *fadt = acpi_find("FACP");
    if (!fadt) {
        kprintf("[acpi] FADT (FACP) table not found\n");
        return -1;
    }
    return acpi_parse_fadt(fadt, out);
}

void acpi_reset(const struct acpi_fadt_info *fadt) {
    if (fadt && fadt->valid && (fadt->flags & ACPI_FADT_RESET_REG_SUP)) {
        const struct acpi_gas *r = &fadt->reset_reg;
        if (r->address_space_id == 1 && r->address <= 0xFFFFu) {
            /* System I/O space */
            uint16_t port = (uint16_t)r->address;
            kprintf("[acpi] reset via FADT reset_reg (io port 0x%x, value 0x%x)\n",
                    (unsigned)port, (unsigned)fadt->reset_value);
            outb(port, fadt->reset_value);
        } else if (r->address_space_id == 0 && r->address != 0 && g_hhdm != 0 &&
                   r->address < 0x100000000ULL) {
            /* System memory space (MMIO) */
            volatile uint8_t *mmio = (volatile uint8_t *)(uintptr_t)(g_hhdm + r->address);
            kprintf("[acpi] reset via FADT reset_reg (mmio 0x%lx, value 0x%x)\n",
                    (unsigned long)r->address, (unsigned)fadt->reset_value);
            *mmio = fadt->reset_value;
        } else {
            kprintf("[acpi] FADT reset_reg unsupported (space=%u addr=0x%lx)\n",
                    (unsigned)r->address_space_id, (unsigned long)r->address);
        }
    } else {
        kprintf("[acpi] FADT reset not available\n");
    }

    /* Fallback: keyboard controller pulse reset */
    kprintf("[acpi] reset fallback: 8042 pulse\n");
    outb(0x64, 0xFE);

    /* Fallback: triple fault */
    kprintf("[acpi] reset fallback: triple fault\n");
    struct {
        uint16_t limit;
        uint64_t base;
    } __attribute__((packed)) null_idt = {0, 0};
    __asm__ volatile ("lidt %0; int $0x03" :: "m"(null_idt));
    for (;;) {
        __asm__ volatile ("hlt");
    }
}
