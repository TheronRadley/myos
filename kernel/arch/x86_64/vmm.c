/*
 * kernel/arch/x86_64/vmm.c - x86_64 4-level paging / VMM
 *
 * Builds a kernel page table hierarchy and switches CR3 to it.
 * Uses PMM for page-table page allocation and HHDM for physical access.
 */

#include <kernel/vmm.h>
#include <kernel/pmm.h>
#include <kernel/printf.h>
#include <kernel/string.h>
#include <limine.h>

extern char __kernel_start[];
extern char __kernel_end[];

static uint64_t g_hhdm_offset = 0;
static uint64_t g_pml4_phys = 0;

static inline uint64_t *phys_to_virt(uint64_t phys) {
    return (uint64_t *)(uintptr_t)(g_hhdm_offset + phys);
}

static uint64_t alloc_table(void) {
    uint64_t phys = pmm_alloc_frame();
    if (phys == 0) {
        return 0;
    }
    k_memset(phys_to_virt(phys), 0, PAGE_SIZE_4K);
    return phys;
}

static inline uint64_t read_cr3(void) {
    uint64_t v;
    __asm__ volatile ("mov %%cr3, %0" : "=r"(v));
    return v;
}

static inline void write_cr3(uint64_t v) {
    __asm__ volatile ("mov %0, %%cr3" : : "r"(v) : "memory");
}

static inline void invlpg_addr(uint64_t virt) {
    __asm__ volatile ("invlpg (%0)" : : "r"(virt) : "memory");
}

uint64_t vmm_get_pml4_phys(void) {
    return g_pml4_phys;
}

static uint64_t *ensure_next_table(uint64_t *table, uint64_t index, uint64_t flags) {
    uint64_t entry = table[index];
    if (entry & PTE_PRESENT) {
        if (entry & PTE_HUGE) {
            return NULL; /* conflict: huge page where table expected */
        }
        /* Ensure requested permissions are not weaker than existing? Keep permissive. */
        uint64_t phys = entry & PTE_ADDR_MASK;
        /* Upgrade flags if needed (e.g. WRITABLE/USER) */
        uint64_t want = flags & (PTE_WRITABLE | PTE_USER);
        if (want) {
            table[index] = entry | want;
        }
        return phys_to_virt(phys);
    }

    uint64_t new_phys = alloc_table();
    if (new_phys == 0) {
        return NULL;
    }
    uint64_t entry_flags = PTE_PRESENT | PTE_WRITABLE;
    if (flags & PTE_USER) {
        entry_flags |= PTE_USER;
    }
    table[index] = (new_phys & PTE_ADDR_MASK) | entry_flags;
    return phys_to_virt(new_phys);
}

int vmm_map_page(uint64_t virt, uint64_t phys, uint64_t flags) {
    virt = page_align_down(virt);
    phys = page_align_down(phys);

    uint64_t *pml4 = phys_to_virt(g_pml4_phys);
    uint64_t *pdpt = ensure_next_table(pml4, pml4_index(virt), flags);
    if (!pdpt) return -1;
    uint64_t *pd = ensure_next_table(pdpt, pdpt_index(virt), flags);
    if (!pd) return -1;

    uint64_t pdi = pd_index(virt);
    if ((pd[pdi] & PTE_PRESENT) && (pd[pdi] & PTE_HUGE)) {
        return -2; /* conflict with 2MB mapping */
    }

    uint64_t *pt = ensure_next_table(pd, pdi, flags);
    if (!pt) return -1;

    uint64_t pti = pt_index(virt);
    pt[pti] = (phys & PTE_ADDR_MASK) | (flags & (~PTE_HUGE)) | PTE_PRESENT;
    invlpg_addr(virt);
    return 0;
}

int vmm_map_2mb(uint64_t virt, uint64_t phys, uint64_t flags) {
    if ((virt & (PAGE_SIZE_2M - 1)) != 0 || (phys & (PAGE_SIZE_2M - 1)) != 0) {
        return -3; /* not aligned */
    }

    uint64_t *pml4 = phys_to_virt(g_pml4_phys);
    uint64_t *pdpt = ensure_next_table(pml4, pml4_index(virt), flags);
    if (!pdpt) return -1;
    uint64_t *pd = ensure_next_table(pdpt, pdpt_index(virt), flags);
    if (!pd) return -1;

    uint64_t pdi = pd_index(virt);
    if (pd[pdi] & PTE_PRESENT) {
        /* Already mapped. If it's the same huge mapping, treat as ok. */
        uint64_t want = (phys & PTE_ADDR_MASK) | (flags & ~PTE_ADDR_MASK) | PTE_PRESENT | PTE_HUGE;
        if ((pd[pdi] & (PTE_ADDR_MASK | PTE_HUGE | PTE_PRESENT)) == ((phys & PTE_ADDR_MASK) | PTE_HUGE | PTE_PRESENT)) {
            pd[pdi] = want;
            invlpg_addr(virt);
            return 0;
        }
        return -2; /* conflict */
    }

    pd[pdi] = (phys & PTE_ADDR_MASK) | (flags & ~PTE_ADDR_MASK) | PTE_PRESENT | PTE_HUGE;
    invlpg_addr(virt);
    return 0;
}

int vmm_unmap_page(uint64_t virt) {
    virt = page_align_down(virt);
    uint64_t *pml4 = phys_to_virt(g_pml4_phys);

    uint64_t pml4e = pml4[pml4_index(virt)];
    if (!(pml4e & PTE_PRESENT)) return -1;
    uint64_t *pdpt = phys_to_virt(pml4e & PTE_ADDR_MASK);

    uint64_t pdpte = pdpt[pdpt_index(virt)];
    if (!(pdpte & PTE_PRESENT)) return -1;
    if (pdpte & PTE_HUGE) return -2; /* 1GiB huge page not supported here */
    uint64_t *pd = phys_to_virt(pdpte & PTE_ADDR_MASK);

    uint64_t pde = pd[pd_index(virt)];
    if (!(pde & PTE_PRESENT)) return -1;
    if (pde & PTE_HUGE) {
        pd[pd_index(virt)] = 0;
        invlpg_addr(virt);
        return 0;
    }
    uint64_t *pt = phys_to_virt(pde & PTE_ADDR_MASK);

    uint64_t pti = pt_index(virt);
    if (!(pt[pti] & PTE_PRESENT)) return -1;
    pt[pti] = 0;
    invlpg_addr(virt);
    return 0;
}

uint64_t vmm_virt_to_phys(uint64_t virt) {
    uint64_t *pml4 = phys_to_virt(g_pml4_phys);
    uint64_t pml4e = pml4[pml4_index(virt)];
    if (!(pml4e & PTE_PRESENT)) return 0;

    uint64_t *pdpt = phys_to_virt(pml4e & PTE_ADDR_MASK);
    uint64_t pdpte = pdpt[pdpt_index(virt)];
    if (!(pdpte & PTE_PRESENT)) return 0;
    if (pdpte & PTE_HUGE) {
        /* 1GiB page */
        uint64_t base = pdpte & 0x000FFFFFC0000000ULL;
        return base + (virt & 0x3FFFFFFFULL);
    }

    uint64_t *pd = phys_to_virt(pdpte & PTE_ADDR_MASK);
    uint64_t pde = pd[pd_index(virt)];
    if (!(pde & PTE_PRESENT)) return 0;
    if (pde & PTE_HUGE) {
        /* 2MiB page */
        uint64_t base = pde & 0x000FFFFFFFE00000ULL;
        return base + (virt & 0x1FFFFFULL);
    }

    uint64_t *pt = phys_to_virt(pde & PTE_ADDR_MASK);
    uint64_t pte = pt[pt_index(virt)];
    if (!(pte & PTE_PRESENT)) return 0;
    return (pte & PTE_ADDR_MASK) + (virt & 0xFFFULL);
}

static void map_kernel(const struct boot_info *bi) {
    uint64_t kstart = page_align_down((uint64_t)__kernel_start);
    uint64_t kend   = page_align_up((uint64_t)__kernel_end);
    uint64_t phys_base = bi->kernel_phys_base;
    uint64_t virt_base = bi->kernel_virt_base;

    for (uint64_t va = kstart; va < kend; va += PAGE_SIZE_4K) {
        uint64_t pa = phys_base + (va - virt_base);
        int r = vmm_map_page(va, pa, PTE_WRITABLE);
        if (r != 0) {
            kprintf("[vmm] ERROR: failed to map kernel page va=0x%lx pa=0x%lx (%d)\n", va, pa, r);
        }
    }
}

static void map_hhdm_4gb(void) {
    /* Map first 4 GiB of physical memory at HHDM using 2 MiB pages. */
    for (uint64_t phys = 0; phys < 0x100000000ULL; phys += PAGE_SIZE_2M) {
        uint64_t virt = g_hhdm_offset + phys;
        int r = vmm_map_2mb(virt, phys, PTE_WRITABLE);
        if (r != 0) {
            kprintf("[vmm] ERROR: failed to map HHDM 2MB va=0x%lx pa=0x%lx (%d)\n", virt, phys, r);
        }
    }
}

static void map_framebuffer(const struct boot_info *bi) {
    (void)bi;
    /*
     * The framebuffer is typically inside the HHDM-mapped first 4GB.
     * If a framebuffer address was provided by Limine, ensure it's mapped.
     * We don't have the raw virtual address stored in boot_info, but the
     * console already uses it. As a safety net we also map the framebuffer
     * physical range via HHDM (covered by map_hhdm_4gb) and map the physical
     * memory-map framebuffer entries.
     */
    for (uint32_t i = 0; i < bi->memmap_count; i++) {
        const struct boot_memmap_entry *e = &bi->memmap[i];
        if (e->type != LIMINE_MEMMAP_FRAMEBUFFER) continue;
        uint64_t start = page_align_down(e->base);
        uint64_t end = page_align_up(e->base + e->length);
        for (uint64_t pa = start; pa < end; pa += PAGE_SIZE_2M) {
            /* Already covered by HHDM map; this is defensive. */
            (void)vmm_map_2mb(g_hhdm_offset + pa, pa, PTE_WRITABLE | PTE_PCD);
        }
    }
}

void vmm_init(const struct boot_info *bi) {
    g_hhdm_offset = bi->hhdm_offset;
    g_pml4_phys = alloc_table();
    if (g_pml4_phys == 0) {
        kprintf("[vmm] FATAL: cannot allocate PML4\n");
        return;
    }

    map_kernel(bi);
    map_hhdm_4gb();
    map_framebuffer(bi);

    write_cr3(g_pml4_phys);
    kprintf("[vmm] switched to kernel PML4 at phys=0x%lx (HHDM 4GiB mapped, kernel mapped)\n",
            g_pml4_phys);
}
