/*
 * kernel/arch/x86_64/cpu.c - CPU feature detection
 */

#include <kernel/cpu.h>
#include <kernel/string.h>
#include <kernel/printf.h>

static struct cpu_info g_cpu;

const struct cpu_info *cpu_get_info(void) {
    return &g_cpu;
}


void cpu_init(void) {
    k_memset(&g_cpu, 0, sizeof(g_cpu));
    k_strlcpy(g_cpu.vendor, "Unknown", sizeof(g_cpu.vendor));
    k_strlcpy(g_cpu.brand, "Unknown", sizeof(g_cpu.brand));

    uint32_t a, b, c, d;
    cpuid(0, 0, &a, &b, &c, &d);
    g_cpu.max_basic_leaf = a;

    /* Vendor string: EBX, EDX, ECX */
    uint32_t vend[3] = { b, d, c };
    k_memcpy(g_cpu.vendor, vend, 12);
    g_cpu.vendor[12] = '\0';

    if (g_cpu.max_basic_leaf >= 1) {
        cpuid(1, 0, &a, &b, &c, &d);
        g_cpu.stepping = a & 0xF;
        g_cpu.model = (a >> 4) & 0xF;
        g_cpu.family = (a >> 8) & 0xF;
        uint32_t ext_model = (a >> 16) & 0xF;
        uint32_t ext_family = (a >> 20) & 0xFF;

        if (g_cpu.family == 0xF) {
            g_cpu.family += ext_family;
        }
        if (g_cpu.family == 0x6 || g_cpu.family == 0xF) {
            g_cpu.model += (ext_model << 4);
        }

        g_cpu.has_fpu = (d & (1u << 0)) != 0;
        g_cpu.has_msr = (d & (1u << 5)) != 0;
        g_cpu.has_apic = (d & (1u << 9)) != 0;
        g_cpu.has_tsc = (d & (1u << 4)) != 0;
        g_cpu.has_fxsr = (d & (1u << 24)) != 0;
        g_cpu.has_sse = (d & (1u << 25)) != 0;
        g_cpu.has_sse2 = (d & (1u << 26)) != 0;
        g_cpu.has_pat = (d & (1u << 16)) != 0;

        g_cpu.has_x2apic = (c & (1u << 21)) != 0;
    }

    cpuid(0x80000000u, 0, &a, &b, &c, &d);
    g_cpu.max_ext_leaf = a;

    if (g_cpu.max_ext_leaf >= 0x80000004u) {
        uint32_t brand[12];
        cpuid(0x80000002u, 0, &brand[0], &brand[1], &brand[2], &brand[3]);
        cpuid(0x80000003u, 0, &brand[4], &brand[5], &brand[6], &brand[7]);
        cpuid(0x80000004u, 0, &brand[8], &brand[9], &brand[10], &brand[11]);
        k_memcpy(g_cpu.brand, brand, 48);
        g_cpu.brand[48] = '\0';
        /* Trim leading spaces */
        char *p = g_cpu.brand;
        while (*p == ' ') p++;
        if (p != g_cpu.brand) {
            size_t len = k_strlen(p);
            for (size_t i = 0; i <= len; i++) {
                g_cpu.brand[i] = p[i];
            }
        }
    }

    kprintf("[cpu] vendor=%s family=%u model=%u stepping=%u\n",
            g_cpu.vendor, g_cpu.family, g_cpu.model, g_cpu.stepping);
    kprintf("[cpu] brand=%s\n", g_cpu.brand);
    kprintf("[cpu] features: apic=%s x2apic=%s msr=%s tsc=%s sse2=%s\n",
            g_cpu.has_apic ? "yes" : "no",
            g_cpu.has_x2apic ? "yes" : "no",
            g_cpu.has_msr ? "yes" : "no",
            g_cpu.has_tsc ? "yes" : "no",
            g_cpu.has_sse2 ? "yes" : "no");
}
