/*
 * kernel/arch/x86_64/apic.c - Local APIC (LAPIC) support
 *
 * Phase 2: detect LAPIC via CPUID/MSR and record physical address.
 * Phase 4: enable LAPIC MMIO (SVR/TPR/EOI) when IOAPIC routing is used.
 *
 * MMIO access is safe once the kernel's own PML4 maps the HHDM for the
 * physical range containing the LAPIC (we map first 4GiB in vmm.c).
 */

#include <kernel/apic.h>
#include <kernel/cpu.h>
#include <kernel/printf.h>

#define IA32_APIC_BASE_MSR   0x1B
#define LAPIC_MSR_ENABLE_BIT (1ULL << 11)

#define LAPIC_REG_ID       0x20
#define LAPIC_REG_TPR      0x80
#define LAPIC_REG_EOI      0xB0
#define LAPIC_REG_SVR      0xF0

#define LAPIC_SVR_ENABLE   0x100
#define LAPIC_SPURIOUS_VEC 0xFF

static volatile uint32_t *g_lapic = NULL;
static uint64_t g_lapic_phys = 0;
static int g_lapic_detected = 0;
static int g_lapic_enabled = 0;

static inline uint32_t lapic_read(uint32_t reg) {
    return *(volatile uint32_t *)((volatile uint8_t *)g_lapic + reg);
}

static inline void lapic_write(uint32_t reg, uint32_t value) {
    *(volatile uint32_t *)((volatile uint8_t *)g_lapic + reg) = value;
    /* Read back to serialize (common LAPIC practice). */
    (void)lapic_read(LAPIC_REG_ID);
}

int lapic_is_enabled(void) {
    return g_lapic_enabled;
}

uint64_t lapic_phys_addr(void) {
    return g_lapic_phys;
}

uint32_t lapic_id(void) {
    if (!g_lapic_enabled || g_lapic == NULL) return 0;
    return lapic_read(LAPIC_REG_ID) >> 24;
}

void lapic_eoi(void) {
    if (!g_lapic_enabled || g_lapic == NULL) return;
    lapic_write(LAPIC_REG_EOI, 0);
}

void lapic_init(uint64_t hhdm_offset, uint64_t lapic_phys_override) {
    const struct cpu_info *cpu = cpu_get_info();
    g_lapic_detected = 0;
    g_lapic_enabled = 0;
    g_lapic = NULL;
    g_lapic_phys = 0;

    if (!cpu || !cpu->has_apic || !cpu->has_msr) {
        kprintf("[apic] LAPIC not available (cpu/apic/msr missing)\n");
        return;
    }

    uint64_t apic_base_msr = rdmsr(IA32_APIC_BASE_MSR);
    uint64_t phys = lapic_phys_override ? lapic_phys_override : (apic_base_msr & 0xFFFFF000ULL);
    g_lapic_phys = phys;
    g_lapic = (volatile uint32_t *)(uintptr_t)(hhdm_offset + phys);
    g_lapic_detected = 1;

    kprintf("[apic] LAPIC detected phys=0x%lx msr_enabled=%s (MMIO %s)\n",
            g_lapic_phys,
            (apic_base_msr & LAPIC_MSR_ENABLE_BIT) ? "yes" : "no",
            "deferred until lapic_enable");
}

int lapic_enable(void) {
    if (!g_lapic_detected || g_lapic == NULL) {
        kprintf("[apic] cannot enable LAPIC: not detected\n");
        return -1;
    }

    const struct cpu_info *cpu = cpu_get_info();
    if (cpu && cpu->has_msr) {
        uint64_t msr = rdmsr(IA32_APIC_BASE_MSR);
        if ((msr & LAPIC_MSR_ENABLE_BIT) == 0) {
            msr |= LAPIC_MSR_ENABLE_BIT;
            wrmsr(IA32_APIC_BASE_MSR, msr);
            kprintf("[apic] LAPIC enabled via IA32_APIC_BASE MSR\n");
        }
    }

    /* Set TPR to 0 to accept all priority interrupts. */
    lapic_write(LAPIC_REG_TPR, 0);

    /* Enable LAPIC and set spurious vector. */
    uint32_t svr = lapic_read(LAPIC_REG_SVR);
    svr |= LAPIC_SVR_ENABLE;
    svr = (svr & 0xFFFFFF00u) | LAPIC_SPURIOUS_VEC;
    lapic_write(LAPIC_REG_SVR, svr);

    g_lapic_enabled = 1;
    kprintf("[apic] LAPIC enabled (id=%u svr=0x%x)\n",
            (unsigned)lapic_id(), (unsigned)lapic_read(LAPIC_REG_SVR));
    return 0;
}
