/*
 * kernel/arch/x86_64/ioapic.c - I/O APIC support
 *
 * Minimal IOAPIC setup for routing ISA IRQs (keyboard/timer) through the
 * IOAPIC + LAPIC path. Uses MADT-provided IOAPIC address/GSI base and
 * interrupt source overrides when available.
 */

#include <kernel/ioapic.h>
#include <kernel/printf.h>
#include <kernel/acpi.h>

#define IOREGSEL 0x00
#define IOWIN    0x10

#define IOAPIC_REG_ID   0x00
#define IOAPIC_REG_VER  0x01
#define IOAPIC_REG_REDIR_BASE 0x10

#define IOAPIC_REDIR_MASK_BIT (1ULL << 16)
#define IOAPIC_REDIR_LEVEL    (1ULL << 15)
#define IOAPIC_REDIR_LOW_ACTIVE (1ULL << 13)
#define IOAPIC_REDIR_LOGICAL  (1ULL << 11)

static volatile uint8_t *g_ioapic = NULL;
static uint64_t g_ioapic_phys = 0;
static uint32_t g_ioapic_gsi_base = 0;
static uint8_t g_ioapic_max_redir = 0;
static int g_ioapic_ready = 0;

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

uint64_t ioapic_read_redir(uint8_t index) {
    uint32_t lo = ioapic_read((uint8_t)(IOAPIC_REG_REDIR_BASE + index * 2));
    uint32_t hi = ioapic_read((uint8_t)(IOAPIC_REG_REDIR_BASE + index * 2 + 1));
    return ((uint64_t)hi << 32) | lo;
}

void ioapic_write_redir(uint8_t index, uint64_t value) {
    ioapic_write((uint8_t)(IOAPIC_REG_REDIR_BASE + index * 2), (uint32_t)(value & 0xFFFFFFFFu));
    ioapic_write((uint8_t)(IOAPIC_REG_REDIR_BASE + index * 2 + 1), (uint32_t)(value >> 32));
}

int ioapic_is_ready(void) {
    return g_ioapic_ready;
}

uint8_t ioapic_max_redir(void) {
    return g_ioapic_max_redir;
}

uint32_t ioapic_gsi_base(void) {
    return g_ioapic_gsi_base;
}

void ioapic_mask(uint8_t index) {
    uint64_t v = ioapic_read_redir(index);
    v |= IOAPIC_REDIR_MASK_BIT;
    ioapic_write_redir(index, v);
}

void ioapic_unmask(uint8_t index) {
    uint64_t v = ioapic_read_redir(index);
    v &= ~IOAPIC_REDIR_MASK_BIT;
    ioapic_write_redir(index, v);
}

static uint64_t build_redir_entry(uint8_t vector, uint8_t dest_apic_id, uint16_t iso_flags, int masked) {
    uint64_t entry = vector; /* delivery=fixed, dest=physical */

    /* Polarity */
    uint8_t polarity = (uint8_t)(iso_flags & 0x3u);
    if (polarity == 0x3) {
        entry |= IOAPIC_REDIR_LOW_ACTIVE;
    }
    /* Trigger mode */
    uint8_t trigger = (uint8_t)((iso_flags >> 2) & 0x3u);
    if (trigger == 0x3) {
        entry |= IOAPIC_REDIR_LEVEL;
    }

    if (masked) {
        entry |= IOAPIC_REDIR_MASK_BIT;
    }

    entry |= ((uint64_t)dest_apic_id) << 56;
    return entry;
}

int ioapic_route_gsi(uint32_t gsi, uint8_t vector, uint8_t dest_apic_id, uint16_t iso_flags, int masked) {
    if (!g_ioapic_ready) return -1;
    if (gsi < g_ioapic_gsi_base) return -1;
    uint32_t index = gsi - g_ioapic_gsi_base;
    if (index > g_ioapic_max_redir) return -1;

    uint64_t entry = build_redir_entry(vector, dest_apic_id, iso_flags, masked);
    ioapic_write_redir((uint8_t)index, entry);

    kprintf("[ioapic] route gsi=%u -> vec=0x%x lapic=%u flags=0x%x %s\n",
            (unsigned)gsi, (unsigned)vector, (unsigned)dest_apic_id,
            (unsigned)iso_flags, masked ? "masked" : "unmasked");
    return 0;
}

void ioapic_init(uint64_t hhdm_offset, uint64_t ioapic_phys, uint32_t gsi_base) {
    g_ioapic_ready = 0;
    g_ioapic = NULL;
    g_ioapic_phys = 0;
    g_ioapic_gsi_base = 0;
    g_ioapic_max_redir = 0;

    if (ioapic_phys == 0) {
        kprintf("[ioapic] no IOAPIC address available (MADT missing?)\n");
        return;
    }

    g_ioapic_phys = ioapic_phys;
    g_ioapic_gsi_base = gsi_base;
    g_ioapic = (volatile uint8_t *)(uintptr_t)(hhdm_offset + ioapic_phys);

    /* Read version register: bits 16-23 = max redirection entry index. */
    uint32_t ver = ioapic_read(IOAPIC_REG_VER);
    g_ioapic_max_redir = (uint8_t)((ver >> 16) & 0xFF);

    /* Mask all entries by default. */
    for (uint8_t i = 0; i <= g_ioapic_max_redir; i++) {
        ioapic_mask(i);
    }

    g_ioapic_ready = 1;
    kprintf("[ioapic] ready phys=0x%lx gsi_base=%u ver=0x%x max_redir=%u\n",
            (unsigned long)g_ioapic_phys, (unsigned)g_ioapic_gsi_base,
            (unsigned)ver, (unsigned)g_ioapic_max_redir);
}


int ioapic_route_isa_irq(uint8_t irq, uint8_t dest_apic_id, const struct madt_info *madt, int masked) {
    uint16_t flags = 0;
    uint32_t gsi = madt_irq_to_gsi(madt, irq, &flags);
    uint8_t vector = (uint8_t)(32 + irq);
    return ioapic_route_gsi(gsi, vector, dest_apic_id, flags, masked);
}
