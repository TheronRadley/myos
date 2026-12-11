/*
 * kernel/cpu.h - CPU identification and feature detection
 */

#ifndef MYOS_KERNEL_CPU_H
#define MYOS_KERNEL_CPU_H

#include <kernel/types.h>

struct cpu_info {
    char vendor[13];
    char brand[49];
    uint32_t max_basic_leaf;
    uint32_t max_ext_leaf;
    uint32_t family;
    uint32_t model;
    uint32_t stepping;
    bool has_fpu;
    bool has_apic;
    bool has_x2apic;
    bool has_msr;
    bool has_tsc;
    bool has_fxsr;
    bool has_sse;
    bool has_sse2;
    bool has_pat;
};

void cpu_init(void);
const struct cpu_info *cpu_get_info(void);

static inline void cpuid(uint32_t leaf, uint32_t subleaf, uint32_t *eax, uint32_t *ebx, uint32_t *ecx, uint32_t *edx) {
    __asm__ volatile ("cpuid"
        : "=a"(*eax), "=b"(*ebx), "=c"(*ecx), "=d"(*edx)
        : "a"(leaf), "c"(subleaf));
}

static inline uint64_t rdmsr(uint32_t msr) {
    uint32_t lo, hi;
    __asm__ volatile ("rdmsr" : "=a"(lo), "=d"(hi) : "c"(msr));
    return ((uint64_t)hi << 32) | lo;
}

static inline void wrmsr(uint32_t msr, uint64_t value) {
    uint32_t lo = (uint32_t)(value & 0xFFFFFFFFu);
    uint32_t hi = (uint32_t)(value >> 32);
    __asm__ volatile ("wrmsr" : : "a"(lo), "d"(hi), "c"(msr));
}

static inline uint64_t read_cr3(void) {
    uint64_t v;
    __asm__ volatile ("mov %%cr3, %0" : "=r"(v));
    return v;
}

static inline void cpu_halt(void) {
    __asm__ volatile ("hlt");
}

static inline void cpu_cli(void) {
    __asm__ volatile ("cli");
}

static inline void cpu_sti(void) {
    __asm__ volatile ("sti");
}

#endif /* MYOS_KERNEL_CPU_H */
