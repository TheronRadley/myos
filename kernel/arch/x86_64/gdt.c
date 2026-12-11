/*
 * kernel/arch/x86_64/gdt.c - GDT/TSS setup
 *
 * We install our own GDT instead of relying on Limine's GDT so we control
 * selectors and can add a TSS (required for IST and later user mode).
 */

#include <kernel/gdt.h>
#include <kernel/string.h>

static struct gdt_entry gdt[7];
static struct tss g_tss;
static struct gdt_ptr g_gdt_ptr;

/* Double-fault stack (small dedicated stack used via IST1 later). */
static uint8_t g_df_stack[4096] __attribute__((aligned(16)));

static void gdt_set_entry(int idx, uint32_t base, uint32_t limit, uint8_t access, uint8_t gran) {
    gdt[idx].limit_low    = (uint16_t)(limit & 0xFFFF);
    gdt[idx].base_low     = (uint16_t)(base & 0xFFFF);
    gdt[idx].base_mid     = (uint8_t)((base >> 16) & 0xFF);
    gdt[idx].access       = access;
    gdt[idx].granularity  = (uint8_t)((limit >> 16) & 0x0F);
    gdt[idx].granularity |= (uint8_t)(gran & 0xF0);
    gdt[idx].base_high    = (uint8_t)((base >> 24) & 0xFF);
}

static void gdt_set_tss(int idx, uint64_t base, uint32_t limit) {
    struct gdt_tss_entry *t = (struct gdt_tss_entry *)&gdt[idx];
    t->limit_low   = (uint16_t)(limit & 0xFFFF);
    t->base_low    = (uint16_t)(base & 0xFFFF);
    t->base_mid    = (uint8_t)((base >> 16) & 0xFF);
    t->access      = 0x89; /* Present, 64-bit available TSS */
    t->granularity = (uint8_t)((limit >> 16) & 0x0F);
    t->base_high   = (uint8_t)((base >> 24) & 0xFF);
    t->base_upper  = (uint32_t)((base >> 32) & 0xFFFFFFFF);
    t->reserved    = 0;
}

void gdt_init(void) {
    k_memset(&gdt, 0, sizeof(gdt));
    k_memset(&g_tss, 0, sizeof(g_tss));

    /* 0: null */
    gdt_set_entry(0, 0, 0, 0, 0);
    /* 1: kernel code (0x08) */
    gdt_set_entry(1, 0, 0x00000, 0x9A, 0x20); /* L=1 */
    /* 2: kernel data (0x10) */
    gdt_set_entry(2, 0, 0x00000, 0x92, 0x00);
    /* 3: user data (0x18) */
    gdt_set_entry(3, 0, 0x00000, 0xF2, 0x00);
    /* 4: user code (0x20) */
    gdt_set_entry(4, 0, 0x00000, 0xFA, 0x20); /* L=1 */
    /* 5-6: TSS (0x28) */
    g_tss.iomap_base = sizeof(g_tss);
    /* IST1 for double fault (safe stack). */
    g_tss.ist1 = (uint64_t)(g_df_stack + sizeof(g_df_stack));
    gdt_set_tss(5, (uint64_t)&g_tss, (uint32_t)(sizeof(g_tss) - 1));

    g_gdt_ptr.limit = (uint16_t)(sizeof(gdt) - 1);
    g_gdt_ptr.base  = (uint64_t)&gdt;

    gdt_flush((uint64_t)&g_gdt_ptr);
    tss_flush(GDT_TSS);
}

void gdt_set_kernel_stack(uint64_t rsp0) {
    g_tss.rsp0 = rsp0;
}
