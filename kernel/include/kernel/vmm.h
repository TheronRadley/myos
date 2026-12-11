/*
 * kernel/vmm.h - virtual memory manager / paging (x86_64 4-level)
 */

#ifndef MYOS_KERNEL_VMM_H
#define MYOS_KERNEL_VMM_H

#include <kernel/types.h>
#include <kernel/boot.h>

#define PAGE_SIZE_4K  0x1000ULL
#define PAGE_SIZE_2M  0x200000ULL

/* Page table entry flags */
#define PTE_PRESENT   (1ULL << 0)
#define PTE_WRITABLE  (1ULL << 1)
#define PTE_USER      (1ULL << 2)
#define PTE_PWT       (1ULL << 3)
#define PTE_PCD       (1ULL << 4)
#define PTE_ACCESSED  (1ULL << 5)
#define PTE_DIRTY     (1ULL << 6)
#define PTE_HUGE      (1ULL << 7)  /* PS: 2MiB page in PD, 1GiB in PDPT */
#define PTE_GLOBAL    (1ULL << 8)
#define PTE_NX        (1ULL << 63)

#define PTE_ADDR_MASK 0x000FFFFFFFFFF000ULL

void     vmm_init(const struct boot_info *bi);
int      vmm_map_page(uint64_t virt, uint64_t phys, uint64_t flags);
int      vmm_map_2mb(uint64_t virt, uint64_t phys, uint64_t flags);
int      vmm_unmap_page(uint64_t virt);
uint64_t vmm_virt_to_phys(uint64_t virt);
uint64_t vmm_get_pml4_phys(void);

static inline uint64_t pml4_index(uint64_t v) { return (v >> 39) & 0x1FF; }
static inline uint64_t pdpt_index(uint64_t v) { return (v >> 30) & 0x1FF; }
static inline uint64_t pd_index(uint64_t v)   { return (v >> 21) & 0x1FF; }
static inline uint64_t pt_index(uint64_t v)   { return (v >> 12) & 0x1FF; }
static inline uint64_t page_align_down(uint64_t v) { return v & ~(PAGE_SIZE_4K - 1); }
static inline uint64_t page_align_up(uint64_t v)   { return (v + PAGE_SIZE_4K - 1) & ~(PAGE_SIZE_4K - 1); }

#endif /* MYOS_KERNEL_VMM_H */
