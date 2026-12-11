/*
 * kernel/pmm.h - physical memory manager (bitmap allocator)
 *
 * Manages 4 KiB physical frames. Initialized from the Limine memory map.
 */

#ifndef MYOS_KERNEL_PMM_H
#define MYOS_KERNEL_PMM_H

#include <kernel/types.h>
#include <kernel/boot.h>

#define PMM_PAGE_SIZE 4096ULL

void     pmm_init(const struct boot_info *bi, uint64_t kernel_phys_start, uint64_t kernel_phys_end);
uint64_t pmm_alloc_frame(void);
uint64_t pmm_alloc_frames(size_t count);
void     pmm_free_frame(uint64_t phys);
void     pmm_free_frames(uint64_t phys, size_t count);

uint64_t pmm_total_frames(void);
uint64_t pmm_free_frame_count(void);
uint64_t pmm_used_frame_count(void);
uint64_t pmm_total_memory(void);
uint64_t pmm_free_memory(void);
uint64_t pmm_bitmap_end_phys(void);

#endif /* MYOS_KERNEL_PMM_H */
