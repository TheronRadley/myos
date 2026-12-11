/*
 * kernel/arch/x86_64/ioapic.c - I/O APIC basics
 *
 * Minimal groundwork: record/map IOAPIC MMIO base.
 * MMIO probing is deferred until ACPI MADT provides a trusted address.
 * Full IRQ routing via IOAPIC requires ACPI/MADT (later phases).
 */

#include <kernel/ioapic.h>
#include <kernel/printf.h>

#define IOREGSEL 0x00
#define IOWIN    0x10

#define IOAPIC_REG_ID  0x00
#define IOAPIC_REG_VER 0x01

static volatile uint8_t *g_ioapic = NULL;
static uint64_t g_ioapic_phys = 0;
static int g_ioapic_mapped = 0;

uint32_t ioapic_read(uint8_t reg) {
    volatile uint32_t *regsel = (volatile uint32_t *)(g_ioapic + IOREGSEL);
    volatile uint32_t *win    = (volatile uint32_t *)(g_ioapic + IOWIN);
    *regsel = reg;
    return *win;
}

void ioapic_write(uint8_t reg, uint32_t value) {
    volatile uint32_t *regsel = (volatile uint32_t *)(g_ioapic + IOREGSEL);
    volatile uint32_t *win    = (volatile uint32_t *)(g_ioapic + IOWIN);
    *regsel = reg;
    *win = value;
}

int ioapic_is_enabled(void) {
    return g_ioapic_mapped;
}

void ioapic_init(uint64_t hhdm_offset, uint64_t ioapic_phys) {
    if (ioapic_phys == 0) {
        /* Fallback: common QEMU/x86 default. Not authoritative without MADT. */
        ioapic_phys = 0xFEC00000ULL;
        kprintf("[ioapic] no MADT address yet; using fallback 0x%lx (not probed)\n", ioapic_phys);
    } else {
        kprintf("[ioapic] IOAPIC address 0x%lx (not probed)\n", ioapic_phys);
    }

    g_ioapic_phys = ioapic_phys;
    g_ioapic = (volatile uint8_t *)(uintptr_t)(hhdm_offset + g_ioapic_phys);
    g_ioapic_mapped = 1;

    /*
     * Do not read MMIO registers here: without ACPI MADT confirmation and
     * explicit MMIO mapping policy, probing may fault. The IOAPIC read/write
     * helpers are ready for use once MADT parsing is implemented.
     */
    kprintf("[ioapic] mapped at virt=%p (deferred probe/routing)\n", (void *)(uintptr_t)g_ioapic);
}
