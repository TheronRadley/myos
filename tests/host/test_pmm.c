#include "harness.h"
#include <kernel/pmm.h>
#include <kernel/boot.h>
#include <limine.h>

/* kprintf stub (used by pmm.c). */
#include <stdarg.h>
void kprintf(const char *fmt, ...) { (void)fmt; }

static struct boot_info make_bi(void) {
    struct boot_info bi;
    memset(&bi, 0, sizeof(bi));
    bi.magic = MYOS_BOOTINFO_MAGIC;
    bi.hhdm_offset = 0xffff800000000000ULL;
    bi.kernel_phys_base = 0x100000; /* 1 MiB */
    bi.kernel_virt_base = 0xffffffff80000000ULL;

    /* Two usable regions: 0-640K and 1M-9M */
    bi.memmap[0].base = 0x0000;
    bi.memmap[0].length = 0x9FC00; /* 639K */
    bi.memmap[0].type = LIMINE_MEMMAP_USABLE;
    bi.memmap[1].base = 0x100000;
    bi.memmap[1].length = 0x800000; /* 8 MiB */
    bi.memmap[1].type = LIMINE_MEMMAP_USABLE;
    bi.memmap_count = 2;
    bi.memmap_total_usable = 0x9FC00 + 0x800000;
    return bi;
}

TEST(test_pmm_init_counts) {
    struct boot_info bi = make_bi();
    pmm_init(&bi, 0x100000, 0x101000); /* 1 page kernel */
    ASSERT_TRUE(pmm_total_frames() > 0);
    ASSERT_TRUE(pmm_free_frame_count() > 0);
    ASSERT_TRUE(pmm_free_frame_count() < pmm_total_frames());
    /* Low 1MiB reserved, plus kernel reserved */
}

TEST(test_pmm_alloc_free) {
    struct boot_info bi = make_bi();
    pmm_init(&bi, 0x100000, 0x101000); /* 1 page kernel */
    uint64_t before = pmm_free_frame_count();
    uint64_t a = pmm_alloc_frame();
    uint64_t b = pmm_alloc_frame();
    uint64_t c = pmm_alloc_frame();
    ASSERT_TRUE(a != 0);
    ASSERT_TRUE(b != 0);
    ASSERT_TRUE(c != 0);
    ASSERT_TRUE(a != b);
    ASSERT_TRUE(b != c);
    ASSERT_TRUE((a % 4096) == 0);
    ASSERT_TRUE((b % 4096) == 0);
    ASSERT_EQ_U64(pmm_free_frame_count(), before - 3);
    pmm_free_frame(a);
    pmm_free_frame(b);
    pmm_free_frame(c);
    ASSERT_EQ_U64(pmm_free_frame_count(), before);
}

TEST(test_pmm_double_free_safe) {
    struct boot_info bi = make_bi();
    pmm_init(&bi, 0x100000, 0x101000); /* 1 page kernel */
    uint64_t a = pmm_alloc_frame();
    ASSERT_TRUE(a != 0);
    uint64_t before = pmm_free_frame_count();
    pmm_free_frame(a);
    uint64_t after = pmm_free_frame_count();
    pmm_free_frame(a); /* double free */
    ASSERT_EQ_U64(pmm_free_frame_count(), after);
    ASSERT_EQ_U64(after, before + 1);
}

TEST(test_pmm_frame0_reserved) {
    struct boot_info bi = make_bi();
    pmm_init(&bi, 0x100000, 0x101000); /* 1 page kernel */
    /* Frame 0 should never be allocated */
    /* Allocate many frames and ensure none are 0 */
    for (int i = 0; i < 100; i++) {
        uint64_t f = pmm_alloc_frame();
        ASSERT_TRUE(f != 0);
    }
}

TEST(test_pmm_alloc_frames_contiguous) {
    struct boot_info bi = make_bi();
    pmm_init(&bi, 0x100000, 0x101000); /* 1 page kernel */
    uint64_t base = pmm_alloc_frames(4);
    ASSERT_TRUE(base != 0);
    ASSERT_TRUE((base % 4096) == 0);
    /* Verify we can use them as contiguous */
    uint64_t before = pmm_free_frame_count();
    pmm_free_frames(base, 4);
    ASSERT_EQ_U64(pmm_free_frame_count(), before + 4);
}

int main(void) {
    RUN(test_pmm_init_counts);
    RUN(test_pmm_alloc_free);
    RUN(test_pmm_double_free_safe);
    RUN(test_pmm_frame0_reserved);
    RUN(test_pmm_alloc_frames_contiguous);
    return test_summary("test_pmm");
}
