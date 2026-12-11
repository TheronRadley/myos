/*
 * kernel/mm/heap.c - simple kernel heap allocator (first-fit, coalescing)
 *
 * Backed by VMM-mapped pages. Single-core, no locking.
 */

#include <kernel/heap.h>
#include <kernel/vmm.h>
#include <kernel/pmm.h>
#include <kernel/printf.h>
#include <kernel/string.h>

#define HEAP_ALIGN 16ULL
#define HEAP_MIN_SPLIT 32ULL

struct heap_block {
    size_t size;              /* payload size (bytes) */
    uint8_t free;
    uint8_t _pad[7];
    struct heap_block *next;  /* next block in address order */
} __attribute__((aligned(16)));

_Static_assert(sizeof(struct heap_block) % 16 == 0, "heap_block must be 16-byte aligned");

static uint64_t g_heap_base = 0;
static uint64_t g_heap_mapped_end = 0;
static uint64_t g_heap_max_end = 0;
static struct heap_block *g_head = NULL;

static inline size_t align_up_size(size_t v) {
    return (size_t)(((uint64_t)v + (HEAP_ALIGN - 1)) & ~(HEAP_ALIGN - 1));
}

static int map_range(uint64_t start, uint64_t end) {
    for (uint64_t va = start; va < end; va += PAGE_SIZE_4K) {
        uint64_t phys = pmm_alloc_frame();
        if (phys == 0) {
            kprintf("[heap] OOM: cannot allocate frame for heap va=0x%lx\n", va);
            return -1;
        }
        int r = vmm_map_page(va, phys, PTE_WRITABLE);
        if (r != 0) {
            kprintf("[heap] vmm_map_page failed va=0x%lx phys=0x%lx (%d)\n", va, phys, r);
            pmm_free_frame(phys);
            return -1;
        }
        /* Zero the new page. */
        k_memset((void *)(uintptr_t)va, 0, PAGE_SIZE_4K);
    }
    return 0;
}

static void coalesce(void) {
    struct heap_block *cur = g_head;
    while (cur && cur->next) {
        if (cur->free && cur->next->free) {
            uintptr_t cur_end = (uintptr_t)cur + sizeof(struct heap_block) + cur->size;
            if (cur_end == (uintptr_t)cur->next) {
                cur->size += sizeof(struct heap_block) + cur->next->size;
                cur->next = cur->next->next;
                continue;
            }
        }
        cur = cur->next;
    }
}

static int heap_grow(size_t needed) {
    uint64_t new_end = g_heap_mapped_end + (uint64_t)align_up_size(needed);
    new_end = page_align_up(new_end);
    if (new_end > g_heap_max_end) {
        new_end = g_heap_max_end;
    }
    if (new_end <= g_heap_mapped_end) {
        return -1;
    }

    size_t new_bytes = (size_t)(new_end - g_heap_mapped_end);
    if (new_bytes <= sizeof(struct heap_block)) {
        return -1;
    }

    if (map_range(g_heap_mapped_end, new_end) != 0) {
        return -1;
    }

    struct heap_block *blk = (struct heap_block *)(uintptr_t)g_heap_mapped_end;
    blk->size = new_bytes - sizeof(struct heap_block);
    blk->free = 1;
    blk->next = NULL;

    if (g_head == NULL) {
        g_head = blk;
    } else {
        struct heap_block *cur = g_head;
        while (cur->next != NULL) cur = cur->next;
        cur->next = blk;
    }

    g_heap_mapped_end = new_end;
    coalesce();
    return 0;
}

void heap_init(uint64_t heap_base, uint64_t initial_bytes, uint64_t max_bytes) {
    g_heap_base = page_align_up(heap_base);
    g_heap_mapped_end = g_heap_base;
    g_heap_max_end = g_heap_base + page_align_up(max_bytes);
    g_head = NULL;

    if (initial_bytes == 0) initial_bytes = PAGE_SIZE_4K;
    if (heap_grow(initial_bytes) != 0) {
        kprintf("[heap] init failed\n");
        return;
    }

    kprintf("[heap] initialized base=0x%lx mapped=%lu KiB max=%lu KiB\n",
            g_heap_base,
            (unsigned long)((g_heap_mapped_end - g_heap_base) / 1024ULL),
            (unsigned long)((g_heap_max_end - g_heap_base) / 1024ULL));
}

void *kmalloc(size_t size) {
    if (size == 0) return NULL;
    size = align_up_size(size);

    for (int pass = 0; pass < 2; pass++) {
        struct heap_block *cur = g_head;
        while (cur) {
            if (cur->free && cur->size >= size) {
                size_t remaining = cur->size - size;
                if (remaining > sizeof(struct heap_block) + HEAP_MIN_SPLIT) {
                    struct heap_block *next = (struct heap_block *)((uint8_t *)cur + sizeof(struct heap_block) + size);
                    next->size = remaining - sizeof(struct heap_block);
                    next->free = 1;
                    next->next = cur->next;
                    cur->size = size;
                    cur->next = next;
                }
                cur->free = 0;
                return (void *)((uint8_t *)cur + sizeof(struct heap_block));
            }
            cur = cur->next;
        }
        if (pass == 0) {
            size_t grow_by = size + sizeof(struct heap_block) + PAGE_SIZE_4K;
            if (heap_grow(grow_by) != 0) {
                break;
            }
        }
    }

    kprintf("[heap] kmalloc OOM size=%lu\n", (unsigned long)size);
    return NULL;
}

void kfree(void *ptr) {
    if (ptr == NULL) return;
    struct heap_block *blk = (struct heap_block *)((uint8_t *)ptr - sizeof(struct heap_block));

    if ((uintptr_t)blk < g_heap_base || (uintptr_t)blk >= g_heap_mapped_end) {
        kprintf("[heap] kfree: pointer out of heap range %p\n", ptr);
        return;
    }
    if (blk->free) {
        kprintf("[heap] kfree: double free detected %p\n", ptr);
        return;
    }

    blk->free = 1;
    coalesce();
}

void *kzalloc(size_t size) {
    void *p = kmalloc(size);
    if (p) {
        k_memset(p, 0, size);
    }
    return p;
}

size_t heap_total_bytes(void) {
    size_t total = 0;
    struct heap_block *cur = g_head;
    while (cur) { total += cur->size; cur = cur->next; }
    return total;
}

size_t heap_free_bytes(void) {
    size_t free = 0;
    struct heap_block *cur = g_head;
    while (cur) { if (cur->free) free += cur->size; cur = cur->next; }
    return free;
}

size_t heap_used_bytes(void) {
    size_t total = 0, free = 0;
    struct heap_block *cur = g_head;
    while (cur) { total += cur->size; if (cur->free) free += cur->size; cur = cur->next; }
    return (total >= free) ? (total - free) : 0;
}
