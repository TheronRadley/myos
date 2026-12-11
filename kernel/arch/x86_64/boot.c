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

    lapic_init(g_boot_info.hhdm_offset);
    ioapic_init(g_boot_info.hhdm_offset, 0);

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

    /* Print diagnostics to serial and console. */
    print_boot_diagnostics();

    early_puts("\nMYOS: boot ok\n");

    /* Phase 2: CPU/interrupt subsystem initialization + self-tests. */
    phase2_init();

    early_puts("Halting (scheduler not implemented yet).\n");
    hcf();
}
