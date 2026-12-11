/*
 * kernel/arch/x86_64/boot.c - early kernel entry (C side)
 *
 * This file owns the Limine boot-protocol requests and the first C code that
 * runs after _start. It captures boot information, initializes early output
 * (serial + framebuffer console), prints diagnostics, and then halts.
 *
 * Target bootloader: Limine v8.x (binary branch).
 * Protocol header: kernel/include/limine.h (vendored from Limine v8.x-binary).
 *
 * Current phase: Phase 1 skeleton. This is real boot code, but it has not yet
 * been runtime-verified in QEMU in this environment (see ROADMAP blocker B-001).
 */

#include <limine.h>
#include <kernel/boot.h>
#include <kernel/console.h>
#include <kernel/io.h>
#include <kernel/serial.h>
#include <kernel/string.h>
#include <kernel/types.h>
#include <kernel/gdt.h>
#include <kernel/idt.h>
#include <kernel/pic.h>
#include <kernel/pit.h>
#include <kernel/cpu.h>
#include <kernel/apic.h>
#include <kernel/ioapic.h>
#include <kernel/percpu.h>
#include <kernel/printf.h>
#include <kernel/pmm.h>
#include <kernel/vmm.h>
#include <kernel/heap.h>
#include <kernel/keyboard.h>
#include <kernel/rtc.h>
#include <kernel/pci.h>
#include <kernel/acpi.h>
#include <kernel/vga_text.h>
#include <kernel/device.h>
#include <kernel/block.h>
#include <kernel/virtio_blk.h>
#include <kernel/sched.h>
#include <kernel/process.h>
#include <kernel/syscall.h>
#include <kernel/vfs.h>

extern char __kernel_start[];
extern char __kernel_end[];

/* -------------------------------------------------------------------------- */
/* Limine protocol requests (v8 API style)                                    */
/* -------------------------------------------------------------------------- */

/*
 * Base revision. We request revision 2 (supported by Limine v8.x).
 * Limine writes 0 into revision[2] if it supports the requested revision.
 */
__attribute__((used, section(".limine_requests")))
static volatile LIMINE_BASE_REVISION(2)

__attribute__((used, section(".limine_requests")))
static volatile struct limine_framebuffer_request framebuffer_request = {
    .id = LIMINE_FRAMEBUFFER_REQUEST,
    .revision = 0,
    .response = NULL
};

__attribute__((used, section(".limine_requests")))
static volatile struct limine_memmap_request memmap_request = {
    .id = LIMINE_MEMMAP_REQUEST,
    .revision = 0,
    .response = NULL
};

__attribute__((used, section(".limine_requests")))
static volatile struct limine_hhdm_request hhdm_request = {
    .id = LIMINE_HHDM_REQUEST,
    .revision = 0,
    .response = NULL
};

__attribute__((used, section(".limine_requests")))
static volatile struct limine_kernel_address_request kernel_address_request = {
    .id = LIMINE_KERNEL_ADDRESS_REQUEST,
    .revision = 0,
    .response = NULL
};

__attribute__((used, section(".limine_requests")))
static volatile struct limine_bootloader_info_request bootloader_info_request = {
    .id = LIMINE_BOOTLOADER_INFO_REQUEST,
    .revision = 0,
    .response = NULL
};

__attribute__((used, section(".limine_requests")))
static volatile struct limine_rsdp_request rsdp_request = {
    .id = LIMINE_RSDP_REQUEST,
    .revision = 0,
    .response = NULL
};

__attribute__((used, section(".limine_requests_start")))
static volatile LIMINE_REQUESTS_START_MARKER

__attribute__((used, section(".limine_requests_end")))
static volatile LIMINE_REQUESTS_END_MARKER

/* -------------------------------------------------------------------------- */
/* Boot info                                                                  */
/* -------------------------------------------------------------------------- */

struct boot_info g_boot_info;

/* -------------------------------------------------------------------------- */
/* Early panic / halt                                                         */
/* -------------------------------------------------------------------------- */

static void hcf(void) {
    for (;;) {
        __asm__ volatile ("cli; hlt" ::: "memory");
    }
}

static void early_puts(const char *s) {
    /* Write to both serial and console. Console is a no-op if not ready. */
    serial_log(s);
    console_write(s);
}

static void early_put_hex64(uint64_t value) {
    char buf[32];
    char out[20];
    out[0] = '0';
    out[1] = 'x';
    k_utoa(value, buf, sizeof(buf), 16);
    /* Zero-pad to 16 digits for consistent formatting. */
    size_t len = k_strlen(buf);
    size_t pad = (len < 16) ? (16 - len) : 0;
    size_t pos = 2;
    for (size_t i = 0; i < pad && pos < sizeof(out) - 1; i++) {
        out[pos++] = '0';
    }
    for (size_t i = 0; i < len && pos < sizeof(out) - 1; i++) {
        out[pos++] = buf[i];
    }
    out[pos] = '\0';
    early_puts(out);
}

static void early_put_dec(uint64_t value) {
    char buf[32];
    k_utoa(value, buf, sizeof(buf), 10);
    early_puts(buf);
}

static void early_put_size(uint64_t bytes) {
    /* Print bytes as a human-readable size (MiB) plus raw bytes. */
    char buf[32];
    uint64_t mib = bytes / (1024ULL * 1024ULL);
    k_utoa(mib, buf, sizeof(buf), 10);
    early_puts(buf);
    early_puts(" MiB (");
    k_utoa(bytes, buf, sizeof(buf), 10);
    early_puts(buf);
    early_puts(" bytes)");
}

static const char *memmap_type_name(uint64_t type) {
    switch (type) {
        case LIMINE_MEMMAP_USABLE:                 return "usable";
        case LIMINE_MEMMAP_RESERVED:               return "reserved";
        case LIMINE_MEMMAP_ACPI_RECLAIMABLE:       return "acpi_reclaimable";
        case LIMINE_MEMMAP_ACPI_NVS:               return "acpi_nvs";
        case LIMINE_MEMMAP_BAD_MEMORY:             return "bad_memory";
        case LIMINE_MEMMAP_BOOTLOADER_RECLAIMABLE: return "bootloader_reclaimable";
        case LIMINE_MEMMAP_KERNEL_AND_MODULES:     return "kernel/modules";
        case LIMINE_MEMMAP_FRAMEBUFFER:            return "framebuffer";
        default:                                   return "unknown";
    }
}

static void panic(const char *msg) {
    early_puts("\n[KERNEL PANIC] ");
    early_puts(msg ? msg : "(no message)");
    early_puts("\nSystem halted.\n");
    hcf();
}

/* -------------------------------------------------------------------------- */
/* Boot info capture                                                          */
/* -------------------------------------------------------------------------- */

static void capture_boot_info(void) {
    k_memset(&g_boot_info, 0, sizeof(g_boot_info));
    g_boot_info.magic = MYOS_BOOTINFO_MAGIC;

    if (bootloader_info_request.response != NULL) {
        g_boot_info.bootloader_name = bootloader_info_request.response->name;
        g_boot_info.bootloader_version = bootloader_info_request.response->version;
    } else {
        g_boot_info.bootloader_name = "(unknown)";
        g_boot_info.bootloader_version = "(unknown)";
    }

    if (hhdm_request.response != NULL) {
        g_boot_info.hhdm_offset = hhdm_request.response->offset;
    }

    if (kernel_address_request.response != NULL) {
        g_boot_info.kernel_phys_base = kernel_address_request.response->physical_base;
        g_boot_info.kernel_virt_base = kernel_address_request.response->virtual_base;
    }

    if (rsdp_request.response != NULL) {
        g_boot_info.rsdp_addr = (uint64_t)(uintptr_t)rsdp_request.response->address;
    }

    g_boot_info.memmap_count = 0;
    g_boot_info.memmap_total_usable = 0;
    g_boot_info.memmap_total_bytes = 0;

    if (memmap_request.response != NULL) {
        uint64_t count = memmap_request.response->entry_count;
        for (uint64_t i = 0; i < count; i++) {
            struct limine_memmap_entry *e = memmap_request.response->entries[i];
            if (e == NULL) {
                continue;
            }
            g_boot_info.memmap_total_bytes += e->length;
            if (e->type == LIMINE_MEMMAP_USABLE) {
                g_boot_info.memmap_total_usable += e->length;
            }
            if (g_boot_info.memmap_count < BOOT_MEMMAP_MAX) {
                struct boot_memmap_entry *dst =
                    &g_boot_info.memmap[g_boot_info.memmap_count++];
                dst->base = e->base;
                dst->length = e->length;
                dst->type = e->type;
            }
        }
    }
}

/* -------------------------------------------------------------------------- */
/* Diagnostics                                                                */
/* -------------------------------------------------------------------------- */

static void print_boot_diagnostics(void) {
    early_puts("========================================\n");
    early_puts(" MyOS kernel\n");
    early_puts("========================================\n");
    early_puts("Bootloader: ");
    early_puts(g_boot_info.bootloader_name ? g_boot_info.bootloader_name : "(null)");
    early_puts(" ");
    early_puts(g_boot_info.bootloader_version ? g_boot_info.bootloader_version : "(null)");
    early_puts("\n");

    early_puts("Kernel phys base: ");
    early_put_hex64(g_boot_info.kernel_phys_base);
    early_puts("\n");

    early_puts("Kernel virt base: ");
    early_put_hex64(g_boot_info.kernel_virt_base);
    early_puts("\n");

    early_puts("HHDM offset:      ");
    early_put_hex64(g_boot_info.hhdm_offset);
    early_puts("\n");

    early_puts("Memory map entries: ");
    early_put_dec(g_boot_info.memmap_count);
    early_puts("\n");

    early_puts("Usable memory:    ");
    early_put_size(g_boot_info.memmap_total_usable);
    early_puts("\n");

    early_puts("Total mapped:     ");
    early_put_size(g_boot_info.memmap_total_bytes);
    early_puts("\n");

    /* Print a compact memory map. */
    early_puts("\nMemory map:\n");
    for (uint32_t i = 0; i < g_boot_info.memmap_count; i++) {
        struct boot_memmap_entry *e = &g_boot_info.memmap[i];
        early_puts("  [");
        early_put_dec(i);
        early_puts("] ");
        early_put_hex64(e->base);
        early_puts(" - ");
        early_put_hex64(e->base + e->length);
        early_puts(" (");
        early_put_size(e->length);
        early_puts(") ");
        early_puts(memmap_type_name(e->type));
        early_puts("\n");
    }

    if (memmap_request.response != NULL &&
        memmap_request.response->entry_count > BOOT_MEMMAP_MAX) {
        early_puts("  ... (truncated, ");
        early_put_dec(memmap_request.response->entry_count - BOOT_MEMMAP_MAX);
        early_puts(" more entries)\n");
    }
}

/* -------------------------------------------------------------------------- */
/* Framebuffer setup                                                          */
/* -------------------------------------------------------------------------- */

static void init_console_from_limine(void) {
    struct console_fb fb;
    k_memset(&fb, 0, sizeof(fb));

    if (framebuffer_request.response == NULL ||
        framebuffer_request.response->framebuffer_count < 1) {
        console_init(NULL);
        return;
    }

    struct limine_framebuffer *lfb = framebuffer_request.response->framebuffers[0];
    if (lfb == NULL || lfb->address == NULL) {
        console_init(NULL);
        return;
    }

    /* Only RGB framebuffers are supported by the early console. */
    if (lfb->memory_model != LIMINE_FRAMEBUFFER_RGB) {
        console_init(NULL);
        return;
    }

    fb.addr = lfb->address;
    fb.width = lfb->width;
    fb.height = lfb->height;
    fb.pitch = lfb->pitch;
    fb.bpp = lfb->bpp;
    fb.red_mask_size = lfb->red_mask_size;
    fb.red_mask_shift = lfb->red_mask_shift;
    fb.green_mask_size = lfb->green_mask_size;
    fb.green_mask_shift = lfb->green_mask_shift;
    fb.blue_mask_size = lfb->blue_mask_size;
    fb.blue_mask_shift = lfb->blue_mask_shift;

    console_init(&fb);
    console_set_color(0xE6E6E6, 0x111111);
    console_clear();
}

/* -------------------------------------------------------------------------- */
/* Phase 2 init                                                               */
/* -------------------------------------------------------------------------- */

static void phase2_init(void) {
    kprintf("\n[phase2] initializing CPU/interrupt subsystems...\n");

    cpu_init();

    gdt_init();
    kprintf("[gdt] GDT loaded (kernel/user segments + TSS)\n");

    idt_init();
    kprintf("[idt] IDT loaded (256 gates)\n");

    pic_init();
    kprintf("[pic] PIC remapped to vectors 32-47 and masked\n");

    pit_init(100);
    kprintf("[pit] PIT initialized at %u Hz\n", pit_hz());

    /*
     * LAPIC/IOAPIC groundwork: detect/report only. Full MMIO enable/routing
     * is done in Phase 4 after ACPI MADT parsing.
     */
    lapic_init(g_boot_info.hhdm_offset, 0);

    percpu_init();

    /* Self-test: breakpoint exception (vector 3) should be handled and return. */
    kprintf("[selftest] triggering breakpoint exception (int3)...\n");
    __asm__ volatile ("int3");
    kprintf("[selftest] breakpoint handled; resumed execution\n");

    /* Self-test: enable interrupts and confirm PIT IRQ0 ticks. */
    kprintf("[selftest] enabling interrupts for timer tick test...\n");
    uint64_t start = pit_ticks();
    __asm__ volatile ("sti");
    for (volatile uint64_t spin = 0; (pit_ticks() - start) < 10 && spin < 200000000ULL; spin++) {
        __asm__ volatile ("pause");
    }
    __asm__ volatile ("cli");
    uint64_t elapsed = pit_ticks() - start;
    int timer_ok = (elapsed >= 10);
    if (timer_ok) {
        kprintf("[selftest] PIT ticks observed: %lu (ok)\n", (unsigned long)elapsed);
    } else {
        kprintf("[selftest] PIT ticks observed: %lu (INSUFFICIENT - timer IRQ not firing)\n",
                (unsigned long)elapsed);
    }

    if (timer_ok) {
        kprintf("MYOS: phase2 ok\n");
    } else {
        kprintf("MYOS: phase2 FAIL (timer IRQ not observed)\n");
    }
}

/* -------------------------------------------------------------------------- */
/* Phase 3 init                                                               */
/* -------------------------------------------------------------------------- */

static int phase3_selftest(void) {
    int ok = 1;

    /* PMM self-test: allocate and free frames. */
    uint64_t free_before = pmm_free_frame_count();
    uint64_t a = pmm_alloc_frame();
    uint64_t b = pmm_alloc_frame();
    uint64_t c = pmm_alloc_frame();
    if (a == 0 || b == 0 || c == 0) {
        kprintf("[selftest] PMM alloc failed (a=0x%lx b=0x%lx c=0x%lx)\n", a, b, c);
        ok = 0;
    }
    if ((a & 0xFFF) || (b & 0xFFF) || (c & 0xFFF)) {
        kprintf("[selftest] PMM alignment failed\n");
        ok = 0;
    }
    if (a == b || b == c || a == c) {
        kprintf("[selftest] PMM returned duplicate frames\n");
        ok = 0;
    }
    /* Write/read through HHDM to confirm frames are usable RAM. */
    volatile uint64_t *pa = (volatile uint64_t *)(uintptr_t)(g_boot_info.hhdm_offset + a);
    volatile uint64_t *pb = (volatile uint64_t *)(uintptr_t)(g_boot_info.hhdm_offset + b);
    *pa = 0x1122334455667788ULL;
    *pb = 0x8877665544332211ULL;
    if (*pa != 0x1122334455667788ULL || *pb != 0x8877665544332211ULL) {
        kprintf("[selftest] PMM frame R/W failed\n");
        ok = 0;
    }
    pmm_free_frame(a);
    pmm_free_frame(b);
    pmm_free_frame(c);
    uint64_t free_after = pmm_free_frame_count();
    if (free_after != free_before) {
        kprintf("[selftest] PMM leak: free_before=%lu free_after=%lu\n",
                (unsigned long)free_before, (unsigned long)free_after);
        ok = 0;
    }
    kprintf("[selftest] PMM alloc/free ok (3 frames)\n");

    /* VMM self-test: map a page, access it, unmap. */
    uint64_t frame = pmm_alloc_frame();
    if (frame == 0) {
        kprintf("[selftest] VMM test: no frame\n");
        return 0;
    }
    uint64_t test_va = 0xFFFFA00000001000ULL;
    int mr = vmm_map_page(test_va, frame, PTE_WRITABLE);
    if (mr != 0) {
        kprintf("[selftest] vmm_map_page failed (%d)\n", mr);
        pmm_free_frame(frame);
        return 0;
    }
    volatile uint32_t *p = (volatile uint32_t *)(uintptr_t)test_va;
    p[0] = 0xDEADBEEF;
    p[1] = 0xCAFEBABE;
    if (p[0] != 0xDEADBEEF || p[1] != 0xCAFEBABE) {
        kprintf("[selftest] VMM mapped page R/W failed\n");
        ok = 0;
    } else {
        kprintf("[selftest] VMM map/write/read ok (va=0x%lx -> pa=0x%lx)\n", test_va, frame);
    }
    vmm_unmap_page(test_va);
    pmm_free_frame(frame);

    /* Heap self-test: kmalloc/kfree/kzalloc. */
    char *s1 = (char *)kmalloc(64);
    char *s2 = (char *)kmalloc(128);
    uint8_t *z = (uint8_t *)kzalloc(64);
    if (!s1 || !s2 || !z) {
        kprintf("[selftest] kmalloc/kzalloc returned NULL\n");
        ok = 0;
    } else {
        for (int i = 0; i < 63; i++) s1[i] = (char)('A' + (i % 26));
        s1[63] = '\0';
        for (int i = 0; i < 127; i++) s2[i] = (char)('a' + (i % 26));
        s2[127] = '\0';
        int zero_ok = 1;
        for (int i = 0; i < 64; i++) { if (z[i] != 0) { zero_ok = 0; break; } }
        if (!zero_ok) {
            kprintf("[selftest] kzalloc memory not zeroed\n");
            ok = 0;
        }
        if (s1[0] != 'A' || s1[25] != 'Z' || s1[26] != 'A') {
            kprintf("[selftest] kmalloc buffer corrupted\n");
            ok = 0;
        }
        kprintf("[selftest] kmalloc/kzalloc ok\n");
    }
    kfree(s1);
    kfree(s2);
    kfree(z);

    /* Allocate a larger block to exercise growth/fit. */
    void *big = kmalloc(8192);
    if (!big) {
        kprintf("[selftest] kmalloc(8192) failed\n");
        ok = 0;
    } else {
        k_memset(big, 0x5A, 8192);
        uint8_t *bb = (uint8_t *)big;
        if (bb[0] != 0x5A || bb[8191] != 0x5A) {
            kprintf("[selftest] large kmalloc buffer corrupted\n");
            ok = 0;
        }
        kfree(big);
        kprintf("[selftest] large kmalloc ok\n");
    }

    return ok;
}

static void phase3_init(void) {
    kprintf("\n[phase3] initializing memory management...\n");

    pmm_init(&g_boot_info,
             g_boot_info.kernel_phys_base,
             g_boot_info.kernel_phys_base + (uint64_t)(__kernel_end - __kernel_start));
    vmm_init(&g_boot_info);
    heap_init(0xFFFF900000000000ULL, 2 * 1024 * 1024, 16 * 1024 * 1024);

    int ok = phase3_selftest();

    kprintf("[pmm] total=%lu MiB free=%lu MiB used=%lu MiB\n",
            (unsigned long)(pmm_total_memory() / (1024ULL * 1024ULL)),
            (unsigned long)(pmm_free_memory() / (1024ULL * 1024ULL)),
            (unsigned long)((pmm_total_memory() - pmm_free_memory()) / (1024ULL * 1024ULL)));
    kprintf("[heap] total=%lu bytes free=%lu bytes used=%lu bytes\n",
            (unsigned long)heap_total_bytes(),
            (unsigned long)heap_free_bytes(),
            (unsigned long)heap_used_bytes());

    if (ok) {
        kprintf("MYOS: phase3 ok\n");
    } else {
        kprintf("MYOS: phase3 FAIL (self-test failure)\n");
    }
}

/* -------------------------------------------------------------------------- */
/* Phase 4 init                                                               */
/* -------------------------------------------------------------------------- */

static struct acpi_fadt_info g_fadt_info;
static int g_have_fadt = 0;

static void hpet_probe_counter(const struct acpi_hpet_info *hpet, uint64_t hhdm_offset) {
    if (!hpet || !hpet->valid || hpet->base_address == 0) {
        kprintf("[hpet] no valid HPET to probe\n");
        return;
    }
    if (hpet->base_address >= 0x100000000ULL) {
        kprintf("[hpet] base 0x%lx above 4GiB HHDM window (probe skipped)\n",
                (unsigned long)hpet->base_address);
        return;
    }

    volatile uint8_t *base = (volatile uint8_t *)(uintptr_t)(hhdm_offset + hpet->base_address);
    uint64_t caps = *(volatile uint64_t *)(base + 0x00);
    uint64_t period_fs = (caps >> 32) & 0xFFFFFFFFu; /* femtoseconds per tick */
    uint64_t config = *(volatile uint64_t *)(base + 0x10);

    /* Read main counter (offset 0xF0). Enable counter temporarily if needed. */
    int enabled_by_us = 0;
    if ((config & 1u) == 0) {
        *(volatile uint64_t *)(base + 0x10) = config | 1u;
        enabled_by_us = 1;
    }

    uint64_t c1 = *(volatile uint64_t *)(base + 0xF0);
    for (volatile int i = 0; i < 100000; i++) {
        __asm__ volatile ("pause");
    }
    uint64_t c2 = *(volatile uint64_t *)(base + 0xF0);

    if (enabled_by_us) {
        /* Restore original config (leave disabled if it was disabled). */
        *(volatile uint64_t *)(base + 0x10) = config;
    }

    kprintf("[hpet] caps=0x%lx period_fs=%lu (%lu ns/tick) config=0x%lx\n",
            (unsigned long)caps, (unsigned long)period_fs,
            (unsigned long)(period_fs / 1000000ULL),
            (unsigned long)config);
    kprintf("[hpet] counter=%lu -> %lu (delta=%lu)%s\n",
            (unsigned long)c1, (unsigned long)c2,
            (unsigned long)(c2 - c1),
            (c2 > c1) ? " advancing" : " (not advancing)");

    if (c2 > c1) {
        kprintf("[selftest] HPET: counter read ok\n");
    } else {
        kprintf("[selftest] HPET: counter did not advance (unexpected)\n");
    }
}

static void phase4_init(void) {
    kprintf("\n[phase4] initializing hardware/driver foundations...\n");
    device_registry_init();

    /* ACPI discovery (RSDP/RSDT/XSDT). */
    acpi_init(g_boot_info.rsdp_addr, g_boot_info.hhdm_offset);
    if (acpi_available()) {
        device_register("acpi", DEVICE_TYPE_ACPI, "acpi", 0xFFFF);
    }

    /* Parse MADT for LAPIC/IOAPIC/ISA IRQ overrides. */
    struct madt_info madt;
    k_memset(&madt, 0, sizeof(madt));
    int have_madt = (acpi_parse_madt(&madt) == 0);

    /* Parse HPET/MCFG (informational + basic HPET MMIO probe). */
    struct acpi_hpet_info hpet_info;
    k_memset(&hpet_info, 0, sizeof(hpet_info));
    int have_hpet = (acpi_parse_hpet_table(&hpet_info) == 0);
    if (have_hpet) {
        device_register("hpet", DEVICE_TYPE_TIMER, "hpet", 0xFFFF);
        hpet_probe_counter(&hpet_info, g_boot_info.hhdm_offset);
    }

    struct acpi_mcfg_info mcfg_info;
    k_memset(&mcfg_info, 0, sizeof(mcfg_info));
    int have_mcfg = (acpi_parse_mcfg_table(&mcfg_info) == 0);
    if (have_mcfg) {
        device_register("pcie-ecam", DEVICE_TYPE_PCI, "mcfg-ecam", 0xFFFF);
        /* Use the first segment-0 ECAM window that covers bus 0. */
        for (size_t i = 0; i < mcfg_info.entry_count; i++) {
            const struct acpi_mcfg_entry *e = &mcfg_info.entries[i];
            if (!e->valid) continue;
            if (e->segment != 0) continue;
            if (e->start_bus != 0) continue;
            pci_ecam_configure(e->base_address, e->start_bus, e->end_bus,
                               g_boot_info.hhdm_offset);
            break;
        }
        if (!pci_ecam_active()) {
            kprintf("[pci] ECAM not configured (no usable segment-0 bus-0 window)\n");
        }
    }

    k_memset(&g_fadt_info, 0, sizeof(g_fadt_info));
    g_have_fadt = (acpi_parse_fadt_table(&g_fadt_info) == 0);
    if (g_have_fadt) {
        device_register("fadt", DEVICE_TYPE_ACPI, "acpi-fadt", 0xFFFF);
        if (g_fadt_info.pm_tmr_blk != 0 && g_fadt_info.pm_tmr_len >= 4) {
            uint32_t t1 = inl((uint16_t)g_fadt_info.pm_tmr_blk);
            for (volatile int i = 0; i < 100000; i++) {
                __asm__ volatile ("pause");
            }
            uint32_t t2 = inl((uint16_t)g_fadt_info.pm_tmr_blk);
            uint32_t mask = (g_fadt_info.flags & ACPI_FADT_TMR_VAL_EXT) ? 0xFFFFFFFFu : 0x00FFFFFFu;
            uint32_t delta = (t2 - t1) & mask;
            kprintf("[acpi] PM timer: port=0x%x bits=%u t1=0x%x t2=0x%x delta=%u%s\n",
                    (unsigned)g_fadt_info.pm_tmr_blk,
                    (g_fadt_info.flags & ACPI_FADT_TMR_VAL_EXT) ? 32u : 24u,
                    (unsigned)t1, (unsigned)t2, (unsigned)delta,
                    (delta > 0) ? " advancing" : " (not advancing)");
            if (delta > 0) {
                kprintf("[selftest] PM timer: counter read ok\n");
            } else {
                kprintf("[selftest] PM timer: counter did not advance (unexpected)\n");
            }
            device_register("pm-timer", DEVICE_TYPE_TIMER, "acpi-pm", 0xFFFF);
        } else {
            kprintf("[acpi] PM timer: not available\n");
        }
    }

    /*
     * Prefer IOAPIC+LAPIC routing when MADT provides an IOAPIC.
     * This keeps PIC as fallback for systems without a usable MADT/IOAPIC.
     */
    int apic_routing = 0;
    if (have_madt && madt.ioapic_count > 0) {
        uint64_t lapic_phys = madt.lapic_address ? (uint64_t)madt.lapic_address : lapic_phys_addr();
        lapic_init(g_boot_info.hhdm_offset, lapic_phys);
        if (lapic_enable() == 0) {
            const struct madt_ioapic_info *io = &madt.ioapics[0];
            ioapic_init(g_boot_info.hhdm_offset, io->address, io->gsi_base);
            if (ioapic_is_ready()) {
                uint8_t dest = (uint8_t)lapic_id();
                /* Route PIT (IRQ0). Handler was registered in Phase 2. */
                ioapic_route_isa_irq(0, dest, &madt, 0);
                /* IRQ1 routed after keyboard handler registration below. */
                pic_disable();
                apic_routing = 1;
                kprintf("[irq] using IOAPIC+LAPIC routing (PIC disabled)\n");
                device_register("lapic", DEVICE_TYPE_INTERRUPT, "lapic", 0xFFFF);
                device_register("ioapic", DEVICE_TYPE_INTERRUPT, "ioapic", 0xFFFF);
            }
        }
    }
    if (!apic_routing) {
        kprintf("[irq] using legacy PIC routing\n");
        device_register("pic", DEVICE_TYPE_INTERRUPT, "pic8259", 0xFFFF);
    }

    pci_init();
    device_register("pci", DEVICE_TYPE_PCI, "pci", 0xFFFF);

    /* Block devices (optional): probe virtio-blk and run a read self-test. */
    block_init();
    if (virtio_blk_init(g_boot_info.hhdm_offset) == 0) {
        struct block_device *bd = block_get(0);
        if (bd) {
            device_register(bd->name, DEVICE_TYPE_STORAGE, "virtio-blk", 0xFFFF);
            uint8_t sector[512];
            k_memset(sector, 0, sizeof(sector));
            if (block_read(bd, 0, 1, sector) == 0) {
                kprintf("[block] read LBA0 ok sig=%02x %02x first8=%02x %02x %02x %02x %02x %02x %02x %02x\n",
                        (unsigned)sector[510], (unsigned)sector[511],
                        (unsigned)sector[0], (unsigned)sector[1], (unsigned)sector[2], (unsigned)sector[3],
                        (unsigned)sector[4], (unsigned)sector[5], (unsigned)sector[6], (unsigned)sector[7]);
                if (sector[510] == 0x55 && sector[511] == 0xAA) {
                    kprintf("MYOS: block ok\n");
                } else {
                    kprintf("[block] LBA0 read succeeded but MBR signature missing\n");
                }
            } else {
                kprintf("[block] read LBA0 failed\n");
            }
        }
    } else {
        kprintf("[block] no virtio-blk device (skipping block self-test)\n");
    }

    rtc_init();
    device_register("rtc", DEVICE_TYPE_RTC, "cmos-rtc", 0xFFFF);

    keyboard_init();
    device_register("keyboard", DEVICE_TYPE_KEYBOARD, "ps2kbd", 1);

    /* Unmask keyboard IRQ1 via IOAPIC after handler is registered. */
    if (apic_routing && ioapic_is_ready()) {
        uint8_t dest = (uint8_t)lapic_id();
        ioapic_route_isa_irq(1, dest, &madt, 0);
    }

    device_register("com1", DEVICE_TYPE_SERIAL, "uart16550", 4);
    device_register("console", DEVICE_TYPE_CONSOLE, "fbcon+vgatext", 0xFFFF);
    device_register("pit", DEVICE_TYPE_TIMER, "pit8254", 0);

    device_dump();

    int ok = 1;
    if (pci_device_count() == 0) {
        kprintf("[selftest] PCI: no devices found (unexpected on QEMU)\n");
        ok = 0;
    } else {
        kprintf("[selftest] PCI: %lu device(s) found\n", (unsigned long)pci_device_count());
    }

    struct rtc_time t;
    if (rtc_read(&t) != 0) {
        kprintf("[selftest] RTC: read failed\n");
        ok = 0;
    } else {
        /* Basic sanity: month 1-12, day 1-31, hour <= 23, min/sec <= 59 */
        if (t.month < 1 || t.month > 12 || t.day < 1 || t.day > 31 ||
            t.hour > 23 || t.minute > 59 || t.second > 59) {
            kprintf("[selftest] RTC: invalid time %04u-%02u-%02u %02u:%02u:%02u\n",
                    (unsigned)t.year, (unsigned)t.month, (unsigned)t.day,
                    (unsigned)t.hour, (unsigned)t.minute, (unsigned)t.second);
            ok = 0;
        } else {
            kprintf("[selftest] RTC: read ok (%04u-%02u-%02u %02u:%02u:%02u)\n",
                    (unsigned)t.year, (unsigned)t.month, (unsigned)t.day,
                    (unsigned)t.hour, (unsigned)t.minute, (unsigned)t.second);
        }
    }

    /* Keyboard: controller status port should be readable. */
    uint8_t kbd_status = inb(0x64);
    kprintf("[selftest] keyboard: status=0x%02x irq_count=%lu (driver initialized)\n",
            (unsigned)kbd_status, (unsigned long)keyboard_irq_count());

    if (ok) {
        kprintf("MYOS: phase4 ok\n");
    } else {
        kprintf("MYOS: phase4 FAIL\n");
    }
}

static void cmd_help(void) {
    kprintf("Commands: help clear ticks uptime mem pci lsdev lspci ps tasks ls cat echo mkdir touch reboot halt\n");
}

static void cmd_meminfo(void) {
    uint64_t total = pmm_total_frames();
    uint64_t freef = pmm_free_frame_count();
    uint64_t usedf = (total >= freef) ? (total - freef) : 0;
    kprintf("pmm: total=%lu frames (%lu MiB) free=%lu (%lu MiB) used=%lu (%lu MiB)\n",
            (unsigned long)total, (unsigned long)((total * 4096ULL) / (1024ULL * 1024ULL)),
            (unsigned long)freef, (unsigned long)((freef * 4096ULL) / (1024ULL * 1024ULL)),
            (unsigned long)usedf, (unsigned long)((usedf * 4096ULL) / (1024ULL * 1024ULL)));
    kprintf("heap: total=%lu bytes free=%lu bytes used=%lu bytes\n",
            (unsigned long)heap_total_bytes(),
            (unsigned long)heap_free_bytes(),
            (unsigned long)heap_used_bytes());
}

static void cmd_lspci(void) {
    size_t n = pci_device_count();
    kprintf("pci devices: %lu\n", (unsigned long)n);
    for (size_t i = 0; i < n; i++) {
        const struct pci_device *d = pci_get_device(i);
        if (!d) continue;
        kprintf(" %02x:%02x.%u vendor=%04x device=%04x class=%02x/%02x irq=%u\n",
                (unsigned)d->bus, (unsigned)d->slot, (unsigned)d->func,
                (unsigned)d->vendor_id, (unsigned)d->device_id,
                (unsigned)d->class_code, (unsigned)d->subclass,
                (unsigned)d->irq_line);
    }
}

static void cmd_ls(const char *path) {
    if (!path || path[0] == '\0') {
        vfs_dump();
        return;
    }
    vfs_node_t *n = vfs_lookup(path);
    if (!n) {
        kprintf("ls: not found: %s\n", path);
        return;
    }
    if (n->type == VFS_NODE_FILE) {
        kprintf("%s (%lu bytes)\n", path, (unsigned long)n->size);
        return;
    }
    vfs_dirent_t e;
    for (size_t i = 0; ; i++) {
        if (vfs_readdir(n, i, &e) != 0) break;
        kprintf("%s%s\n", e.name, (e.type == VFS_NODE_DIR) ? "/" : "");
    }
}

static void cmd_cat(const char *path) {
    if (!path || path[0] == '\0') {
        kprintf("cat: missing path\n");
        return;
    }
    vfs_node_t *n = vfs_lookup(path);
    if (!n) { kprintf("cat: not found: %s\n", path); return; }
    if (n->type != VFS_NODE_FILE) { kprintf("cat: not a file: %s\n", path); return; }
    char buf[128];
    size_t off = 0;
    char last = '\n';
    while (off < n->size) {
        size_t nr = 0;
        size_t want = n->size - off;
        if (want > sizeof(buf)) want = sizeof(buf);
        if (vfs_read(n, off, buf, want, &nr) != 0 || nr == 0) break;
        for (size_t i = 0; i < nr; i++) {
            kprintf("%c", buf[i]);
            last = buf[i];
        }
        off += nr;
    }
    if (n->size == 0 || last != '\n') {
        kprintf("\n");
    }
}

static void cmd_mkdir(const char *path) {
    if (!path || path[0] == '\0') { kprintf("mkdir: missing path\n"); return; }
    if (!vfs_mkdir(path)) kprintf("mkdir: failed: %s\n", path);
}

static void cmd_touch(const char *path) {
    if (!path || path[0] == '\0') { kprintf("touch: missing path\n"); return; }
    if (!vfs_create(path)) kprintf("touch: failed: %s\n", path);
}

static int streq(const char *a, const char *b) {
    if (!a || !b) return 0;
    while (*a && *b) {
        if (*a != *b) return 0;
        a++; b++;
    }
    return *a == *b;
}

static void run_debug_command(char *line) {
    if (!line) return;
    /* skip leading spaces */
    while (*line == ' ') line++;
    if (line[0] == '\0') return;

    /* split command and arg */
    char *cmd = line;
    char *arg = NULL;
    for (char *p = line; *p; p++) {
        if (*p == ' ') {
            *p = '\0';
            arg = p + 1;
            while (*arg == ' ') arg++;
            if (*arg == '\0') arg = NULL;
            break;
        }
    }

    if (streq(cmd, "help")) {
        cmd_help();
    } else if (streq(cmd, "clear")) {
        console_clear();
        vga_text_clear();
    } else if (streq(cmd, "ticks")) {
        kprintf("pit ticks: %lu (100 Hz)\n", (unsigned long)pit_ticks());
    } else if (streq(cmd, "uptime")) {
        uint64_t t = pit_ticks();
        kprintf("uptime: %lu.%02lu s (%lu ticks @ 100Hz)\n",
                (unsigned long)(t / 100ULL),
                (unsigned long)(t % 100ULL),
                (unsigned long)t);
    } else if (streq(cmd, "mem")) {
        cmd_meminfo();
    } else if (streq(cmd, "pci") || streq(cmd, "lspci")) {
        cmd_lspci();
    } else if (streq(cmd, "lsdev")) {
        device_dump();
    } else if (streq(cmd, "ps")) {
        process_dump();
    } else if (streq(cmd, "tasks")) {
        sched_dump();
    } else if (streq(cmd, "ls")) {
        cmd_ls(arg);
    } else if (streq(cmd, "cat")) {
        cmd_cat(arg);
    } else if (streq(cmd, "echo")) {
        if (arg) kprintf("%s\n", arg);
        else kprintf("\n");
    } else if (streq(cmd, "mkdir")) {
        cmd_mkdir(arg);
    } else if (streq(cmd, "touch")) {
        cmd_touch(arg);
    } else if (streq(cmd, "reboot")) {
        kprintf("Rebooting...\n");
        acpi_reset(g_have_fadt ? &g_fadt_info : NULL);
    } else if (streq(cmd, "halt")) {
        kprintf("Halting.\n");
        for (;;) { __asm__ volatile ("cli; hlt"); }
    } else {
        kprintf("unknown command: %s (try 'help')\n", cmd);
    }
}

static void demo_thread_a(void *arg) {
    (void)arg;
    for (int i = 0; i < 5; i++) {
        kprintf("[task A] hello %d (tick=%lu)\n", i, (unsigned long)pit_ticks());
        sched_sleep_ticks(100);
    }
    kprintf("[task A] done\n");
}

static void demo_thread_b(void *arg) {
    (void)arg;
    for (int i = 0; i < 5; i++) {
        kprintf("[task B] hello %d (tick=%lu)\n", i, (unsigned long)pit_ticks());
        sched_sleep_ticks(150);
    }
    kprintf("[task B] done\n");
}

static void kernel_debug_prompt(void) {
    char line[128];
    size_t len = 0;
    line[0] = '\0';

    kprintf("\n[dbg] Kernel debug prompt (minimal). Type 'help' for commands; ESC to halt.\n");
    kprintf("[dbg] (In graphical QEMU window, focus the window and type.)\nmyos> ");
    __asm__ volatile ("sti");
    for (;;) {
        __asm__ volatile ("hlt");
        struct key_event ev;
        while (keyboard_poll(&ev)) {
            if (!ev.pressed) continue;
            if (ev.key == KEY_ESCAPE) {
                kprintf("\n[dbg] ESC pressed. Halting.\n");
                return;
            }
            if (ev.key == KEY_ENTER) {
                kprintf("\n");
                line[len] = '\0';
                run_debug_command(line);
                len = 0;
                line[0] = '\0';
                kprintf("myos> ");
                continue;
            }
            if (ev.key == KEY_BACKSPACE) {
                if (len > 0) {
                    len--;
                    line[len] = '\0';
                    kprintf("\b");
                }
                continue;
            }
            if (ev.key >= 0x20 && ev.key <= 0x7E) {
                if (len + 1 < sizeof(line)) {
                    line[len++] = (char)ev.key;
                    line[len] = '\0';
                    kprintf("%c", (char)ev.key);
                }
                continue;
            }
            /* ignore other keys */
        }
    }
}

/* -------------------------------------------------------------------------- */
/* Kernel main                                                                */
/* -------------------------------------------------------------------------- */

void kmain(void) {
    /* Serial first so we can report errors even if framebuffer setup fails. */
    serial_init(COM1_PORT);
    serial_log("\nMYOS: serial initialized\n");

    /* Validate Limine base revision before trusting responses. */
    if (LIMINE_BASE_REVISION_SUPPORTED == false) {
        panic("Unsupported Limine base revision");
    }

    /* Set up framebuffer console (no-op if unavailable). */
    init_console_from_limine();

    /* Capture boot information from Limine responses. */
    capture_boot_info();

    /* Initialize VGA text-mode console (visible in BIOS/VGA text boot). */
    vga_text_init(g_boot_info.hhdm_offset);
    kprintf("[vga] VGA text mode initialized (80x25 @ 0xB8000 via HHDM)\n");

    /* Print diagnostics to serial and console. */
    print_boot_diagnostics();

    early_puts("\nMYOS: boot ok\n");

    /* Phase 2: CPU/interrupt subsystem initialization + self-tests. */
    phase2_init();

    /* Phase 3: memory management (PMM/VMM/heap) + self-tests. */
    phase3_init();

    /* Phase 4: hardware/driver foundations + self-tests. */
    phase4_init();

    /* Process model groundwork (Phase 5/6 boundary). */
    process_init();

    /* Syscall ABI groundwork (dispatch table / IDs only; no ring-3 entry yet). */
    syscall_init();

    /* VFS/ramfs groundwork (Phase 6 bootstrap). */
    vfs_init();
    /* Seed a tiny in-memory root filesystem (initramfs groundwork). */
    vfs_mkdir("/bin");
    vfs_mkdir("/etc");
    vfs_mkdir("/dev");
    vfs_mkdir("/tmp");
    {
        vfs_node_t *motd = vfs_create("/etc/motd");
        if (motd) {
            const char *msg = "Welcome to MyOS (ramfs)\n";
            size_t nw = 0;
            (void)vfs_write(motd, 0, msg, k_strlen(msg), &nw);
        }
    }

    /* Phase 5 groundwork: minimal scheduler + kernel threads demo. */
    sched_init();
    sched_create_kernel_thread("demo-a", demo_thread_a, NULL);
    sched_create_kernel_thread("demo-b", demo_thread_b, NULL);
    kprintf("[sched] kernel threads created (demo-a/demo-b)\n");

    /* Minimal interactive debug prompt (kernel-mode; not Phase 8 shell). */
    kernel_debug_prompt();

    early_puts("Halting (scheduler not implemented yet).\n");
    hcf();
}
