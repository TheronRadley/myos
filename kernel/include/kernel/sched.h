/*
 * kernel/sched.h - minimal round-robin scheduler (Phase 5 groundwork)
 */

#ifndef MYOS_KERNEL_SCHED_H
#define MYOS_KERNEL_SCHED_H

#include <kernel/task.h>

void sched_init(void);
struct task *sched_current(void);
int sched_create_kernel_thread(const char *name, void (*entry)(void *arg), void *arg);
void sched_yield(void);
void sched_sleep_ticks(uint64_t ticks);
void sched_tick(void); /* called from timer IRQ context (after EOI) */
void sched_exit(void);
void sched_dump(void);

#endif /* MYOS_KERNEL_SCHED_H */
