/*
 * kernel/boot.h - boot information captured from Limine
 *
 * This structure holds the information the kernel needs from the bootloader.
 * It is filled once during early boot and then treated as read-only.
 */
#ifndef MYOS_KERNEL_BOOT_H
#define MYOS_KERNEL_BOOT_H

#include <kernel/types.h>

#define MYOS_BOOTINFO_MAGIC 0x4D594F53424F4F54ULL /* "MYOSBOOT" */

struct boot_memmap_entry {
    uint64_t base;
    uint64_t length;
    uint64_t type; /* Limine memory map type */
};

#define BOOT_MEMMAP_MAX 128

struct boot_info {
    uint64_t magic;
    const char *bootloader_name;
    const char *bootloader_version;
    uint64_t    hhdm_offset;
    uint64_t    kernel_phys_base;
    uint64_t    kernel_virt_base;
    uint64_t    memmap_total_usable;
    uint64_t    memmap_total_bytes;
    uint32_t    memmap_count;
    uint64_t    rsdp_addr; /* virtual/physical address as provided by Limine */
    struct boot_memmap_entry memmap[BOOT_MEMMAP_MAX];
};

extern struct boot_info g_boot_info;

/* C kernel entry point, called from arch/x86_64/entry.S. */
void kmain(void);

#endif /* MYOS_KERNEL_BOOT_H */
