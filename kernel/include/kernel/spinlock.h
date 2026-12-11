/*
 * kernel/spinlock.h - minimal spinlock (single-core friendly)
 *
 * Disables interrupts while held to avoid preemption deadlocks on a single CPU.
 * The atomic flag is still present for correctness and future SMP work.
 */

#ifndef MYOS_KERNEL_SPINLOCK_H
#define MYOS_KERNEL_SPINLOCK_H

#include <kernel/types.h>

typedef struct {
    volatile uint32_t locked;
} spinlock_t;

#define SPINLOCK_INIT { 0u }

static inline uint64_t irq_save(void) {
#ifdef HOST_TEST
    return 0;
#else
    uint64_t flags;
    __asm__ volatile (
        "pushfq\n\t"
        "pop %0\n\t"
        "cli"
        : "=r"(flags)
        :
        : "memory");
    return flags;
#endif
}

static inline void irq_restore(uint64_t flags) {
#ifdef HOST_TEST
    (void)flags;
#else
    __asm__ volatile (
        "push %0\n\t"
        "popfq"
        :
        : "r"(flags)
        : "memory", "cc");
#endif
}

static inline void spinlock_init(spinlock_t *l) {
    __atomic_store_n(&l->locked, 0u, __ATOMIC_RELAXED);
}

static inline int spin_trylock(spinlock_t *l) {
    return !__atomic_test_and_set(&l->locked, __ATOMIC_ACQUIRE);
}

static inline void spin_lock(spinlock_t *l) {
    while (!spin_trylock(l)) {
        __asm__ volatile ("pause");
    }
}

static inline void spin_unlock(spinlock_t *l) {
    __atomic_clear(&l->locked, __ATOMIC_RELEASE);
}

static inline int spin_lock_irqsave(spinlock_t *l, uint64_t *flags) {
    uint64_t f = irq_save();
    int got = spin_trylock(l);
    *flags = f;
    return got;
}

static inline void spin_unlock_irqrestore(spinlock_t *l, int got, uint64_t flags) {
    if (got) {
        spin_unlock(l);
    }
    irq_restore(flags);
}

#endif /* MYOS_KERNEL_SPINLOCK_H */
