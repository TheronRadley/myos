/*
 * kernel/arch/x86_64/apic.c - Local APIC basics
 *
 * Minimal single-core LAPIC groundwork: detect via CPUID/MSR and record the
 * LAPIC physical base. MMIO register access is deferred until paging/MMIO
 * mapping policy is explicit (Limine HHDM guarantees coverage for memory-map
 * regions, not necessarily MMIO like LAPIC/IOAPIC).
 */

#include <kernel/apic.h>
#include <kernel/cpu.h>
#include <kernel/printf.h>

#define IA32_APIC_BASE_MSR 0x1B
#define LAPIC_ENABLE_BIT   (1u << 11)

static volatile uint32_t *g_lapic = NULL;
static uint64_t g_lapic_phys = 0;
static int g_lapic_detected = 0;
static int g_lapic_mmio_enabled = 0;

int lapic_is_enabled(void) {
    return g_lapic_mmio_enabled;
}

uint32_t lapic_id(void) {
    /* MMIO access deferred; return 0 until MMIO mapping is confirmed. */
    return 0;
}

void lapic_eoi(void) {
    if (!g_lapic_mmio_enabled || g_lapic == NULL) {
        return;
    }
    /* LAPIC EOI register is at offset 0xB0. */
    volatile uint32_t *eoi = (volatile uint32_t *)((uintptr_t)g_lapic + 0xB0);
    *eoi = 0;
}

void lapic_init(uint64_t hhdm_offset) {
    const struct cpu_info *cpu = cpu_get_info();
    if (!cpu->has_apic || !cpu->has_msr) {
        kprintf("[apic] LAPIC not available (apic=%s msr=%s)\n",
                cpu->has_apic ? "yes" : "no",
                cpu->has_msr ? "yes" : "no");
        return;
    }

    uint64_t apic_base = rdmsr(IA32_APIC_BASE_MSR);
    g_lapic_phys = apic_base & 0xFFFFF000ULL;
    g_lapic = (volatile uint32_t *)(uintptr_t)(hhdm_offset + g_lapic_phys);
    g_lapic_detected = 1;

    /*
     * Detection/MSR-read only for now. We do not force-enable or program LAPIC
     * MMIO registers here because HHDM MMIO coverage is not guaranteed and PIC
     * remains the active IRQ controller in Phase 2.
     */
    kprintf("[apic] LAPIC detected phys=0x%lx msr_enabled=%s (MMIO deferred)\n",
            g_lapic_phys, (apic_base & LAPIC_ENABLE_BIT) ? "yes" : "no");
    (void)g_lapic; /* mapped address recorded for future use */
}
