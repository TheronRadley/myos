/*
 * kernel/mm/pmm.c - Physical Memory Manager (bitmap allocator)
 *
 * Allocates/frees 4 KiB physical frames. The bitmap is static (BSS) and
 * supports up to PMM_MAX_PHYS_GIB GiB of physical address space.
 *
 * Policy:
 * - All frames start as RESERVED.
 * - Only Limine USABLE memory map entries are marked FREE.
 * - Low memory (< 1 MiB), the kernel image, and bitmap-covered out-of-range
 *   frames remain reserved.
 * - Bootloader-reclaimable memory is intentionally left reserved for now
 *   (it may still contain page tables / stacks used during early boot).
 */

#include <kernel/pmm.h>
#include <kernel/printf.h>
#include <kernel/string.h>
#include <limine.h>


#define PMM_MAX_PHYS_GIB   4ULL
#define PMM_MAX_PHYS       (PMM_MAX_PHYS_GIB * 1024ULL * 1024ULL * 1024ULL)
#define PMM_MAX_FRAMES     (PMM_MAX_PHYS / PMM_PAGE_SIZE)
#define PMM_BITMAP_QWORDS  (PMM_MAX_FRAMES / 64ULL)

static uint64_t g_bitmap[PMM_BITMAP_QWORDS];
static uint64_t g_total_frames = 0;    /* frames within managed range */
static uint64_t g_free_frames  = 0;
static uint64_t g_bitmap_end_phys = 0; /* highest physical byte managed (exclusive) */

static inline void bitmap_set(uint64_t frame) {
    g_bitmap[frame / 64ULL] |= (1ULL << (frame % 64ULL));
}

static inline void bitmap_clear(uint64_t frame) {
    g_bitmap[frame / 64ULL] &= ~(1ULL << (frame % 64ULL));
}

static inline int bitmap_test(uint64_t frame) {
    return (g_bitmap[frame / 64ULL] & (1ULL << (frame % 64ULL))) != 0;
}

static void mark_region_used(uint64_t base, uint64_t length) {
    if (length == 0) return;
    uint64_t end = base + length;
    if (end < base) end = (uint64_t)-1; /* overflow guard */

    uint64_t first = base / PMM_PAGE_SIZE;
    uint64_t last  = (end - 1) / PMM_PAGE_SIZE;

    if (first >= g_total_frames) return;
    if (last >= g_total_frames) last = g_total_frames - 1;

    for (uint64_t f = first; f <= last; f++) {
        if (!bitmap_test(f)) {
            bitmap_set(f);
            if (g_free_frames > 0) g_free_frames--;
        }
    }
}

static void mark_region_free(uint64_t base, uint64_t length) {
    if (length == 0) return;
    uint64_t end = base + length;
    if (end < base) end = (uint64_t)-1;

    uint64_t first = (base + PMM_PAGE_SIZE - 1) / PMM_PAGE_SIZE; /* round up */
    uint64_t last_exclusive = end / PMM_PAGE_SIZE; /* round down */
    if (last_exclusive == 0) return;
    uint64_t last = last_exclusive - 1;

    if (first >= g_total_frames) return;
    if (last >= g_total_frames) last = g_total_frames - 1;
    if (first > last) return;

    for (uint64_t f = first; f <= last; f++) {
        if (bitmap_test(f)) {
            bitmap_clear(f);
            g_free_frames++;
        }
    }
}

void pmm_init(const struct boot_info *bi, uint64_t kernel_phys_start, uint64_t kernel_phys_end) {
    /* Mark everything reserved by default. */
    for (uint64_t i = 0; i < PMM_BITMAP_QWORDS; i++) {
        g_bitmap[i] = ~0ULL;
    }
    g_free_frames = 0;

    /* Determine managed physical range (capped at PMM_MAX_PHYS). */
    uint64_t max_phys = 0;
    for (uint32_t i = 0; i < bi->memmap_count; i++) {
        const struct boot_memmap_entry *e = &bi->memmap[i];
        uint64_t end = e->base + e->length;
        if (end > max_phys) max_phys = end;
    }
    if (max_phys > PMM_MAX_PHYS) {
        max_phys = PMM_MAX_PHYS;
    }
    g_total_frames = max_phys / PMM_PAGE_SIZE;
    if (g_total_frames > PMM_MAX_FRAMES) {
        g_total_frames = PMM_MAX_FRAMES;
    }
    g_bitmap_end_phys = g_total_frames * PMM_PAGE_SIZE;

    /* Free usable regions. */
    for (uint32_t i = 0; i < bi->memmap_count; i++) {
        const struct boot_memmap_entry *e = &bi->memmap[i];
        if (e->type == LIMINE_MEMMAP_USABLE) {
            mark_region_free(e->base, e->length);
        }
    }

    /* Reserve low memory (first 1 MiB) for safety. */
    mark_region_used(0x0, 0x100000);

    /* Reserve kernel physical image. */
    if (kernel_phys_end > kernel_phys_start) {
        mark_region_used(kernel_phys_start, kernel_phys_end - kernel_phys_start);
    }

    /* Reserve the bitmap's own storage (it lives in kernel BSS, so this is
     * already covered by the kernel range; keep as an explicit no-op guard). */
    (void)bitmap_set;

    kprintf("[pmm] managed=%lu frames (%lu MiB), free=%lu frames (%lu MiB), used=%lu frames\n",
            (unsigned long)g_total_frames,
            (unsigned long)((g_total_frames * PMM_PAGE_SIZE) / (1024ULL * 1024ULL)),
            (unsigned long)g_free_frames,
            (unsigned long)((g_free_frames * PMM_PAGE_SIZE) / (1024ULL * 1024ULL)),
            (unsigned long)(g_total_frames - g_free_frames));
}

uint64_t pmm_alloc_frame(void) {
    /* Simple first-fit scan. */
    for (uint64_t q = 0; q < PMM_BITMAP_QWORDS; q++) {
        if (g_bitmap[q] == ~0ULL) {
            continue;
        }
        for (uint64_t bit = 0; bit < 64; bit++) {
            uint64_t frame = q * 64ULL + bit;
            if (frame >= g_total_frames) {
                return 0;
            }
            if (!bitmap_test(frame)) {
                bitmap_set(frame);
                if (g_free_frames > 0) g_free_frames--;
                return frame * PMM_PAGE_SIZE;
            }
        }
    }
    return 0;
}

void pmm_free_frame(uint64_t phys) {
    uint64_t frame = phys / PMM_PAGE_SIZE;
    if (frame == 0 || frame >= g_total_frames) {
        return; /* refuse to free frame 0 or out-of-range */
    }
    if (bitmap_test(frame)) {
        bitmap_clear(frame);
        g_free_frames++;
    }
    /* Double-free is ignored (idempotent) for safety. */
}

uint64_t pmm_alloc_frames(size_t count) {
    if (count == 0) return 0;
    if (count == 1) return pmm_alloc_frame();

    uint64_t run = 0;
    uint64_t start = 0;
    for (uint64_t frame = 0; frame < g_total_frames; frame++) {
        if (!bitmap_test(frame)) {
            if (run == 0) start = frame;
            run++;
            if (run == (uint64_t)count) {
                for (uint64_t f = start; f < start + run; f++) {
                    bitmap_set(f);
                    if (g_free_frames > 0) g_free_frames--;
                }
                return start * PMM_PAGE_SIZE;
            }
        } else {
            run = 0;
        }
    }
    return 0;
}

void pmm_free_frames(uint64_t phys, size_t count) {
    for (size_t i = 0; i < count; i++) {
        pmm_free_frame(phys + (uint64_t)i * PMM_PAGE_SIZE);
    }
}

uint64_t pmm_total_frames(void)     { return g_total_frames; }
uint64_t pmm_free_frame_count(void) { return g_free_frames; }
uint64_t pmm_used_frame_count(void) { return g_total_frames - g_free_frames; }
uint64_t pmm_total_memory(void)     { return g_total_frames * PMM_PAGE_SIZE; }
uint64_t pmm_free_memory(void)      { return g_free_frames * PMM_PAGE_SIZE; }
uint64_t pmm_bitmap_end_phys(void)  { return g_bitmap_end_phys; }
