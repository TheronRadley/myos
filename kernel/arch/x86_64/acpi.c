/*
 * kernel/arch/x86_64/acpi.c - minimal ACPI foundation (RSDP/RSDT/XSDT)
 */

#include <kernel/acpi.h>
#include <kernel/printf.h>
#include <kernel/string.h>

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
