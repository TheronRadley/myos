/*
 * kernel/arch/x86_64/percpu.c - per-CPU data (single-core baseline)
 *
 * SMP will expand this into GS-base per-CPU areas. For now we keep one
 * instance so kernel code has a stable place for CPU-local state.
 */

#include <kernel/percpu.h>
#include <kernel/string.h>
#include <kernel/printf.h>

static struct cpu_local g_bsp_cpu;

void percpu_init(void) {
    k_memset(&g_bsp_cpu, 0, sizeof(g_bsp_cpu));
    g_bsp_cpu.cpu_index = 0;
    g_bsp_cpu.lapic_id = 0;
    kprintf("[cpu] percpu initialized (bsp index=0)\n");
}

struct cpu_local *percpu_current(void) {
    return &g_bsp_cpu;
}
