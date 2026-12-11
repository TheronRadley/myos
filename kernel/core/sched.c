/*
 * kernel/core/sched.c - minimal round-robin kernel scheduler (Phase 5 groundwork)
 *
 * Single-core, kernel-thread only. Preemptive via PIT tick (sched_tick)
 * and cooperative via sched_yield()/sched_sleep_ticks().
 */

#include <kernel/sched.h>
#include <kernel/heap.h>
#include <kernel/printf.h>
#include <kernel/string.h>
#include <kernel/pit.h>
#include <kernel/context.h>

#define SCHED_TIMESLICE_TICKS 10

static struct task g_tasks[TASK_MAX];
static struct task *g_current = NULL;
static int g_scheduler_ready = 0;
static uint32_t g_next_id = 1;
static uint32_t g_timeslice_left = SCHED_TIMESLICE_TICKS;

extern void context_switch(uint64_t *old_rsp, uint64_t new_rsp);

static void task_trampoline(void);

static struct task *task_alloc_slot(void) {
    for (int i = 0; i < TASK_MAX; i++) {
        if (g_tasks[i].state == TASK_UNUSED) {
            return &g_tasks[i];
        }
    }
    return NULL;
}

static void task_set_name(struct task *t, const char *name) {
    size_t i = 0;
    if (!name) name = "?";
    while (name[i] && i + 1 < TASK_NAME_MAX) {
        t->name[i] = name[i];
        i++;
    }
    t->name[i] = '\0';
}

struct task *sched_current(void) {
    return g_current;
}

void sched_init(void) {
    k_memset(g_tasks, 0, sizeof(g_tasks));

    /* Task 0 represents the current bootstrap/kernel-main context. */
    struct task *boot = &g_tasks[0];
    boot->id = 0;
    boot->state = TASK_RUNNING;
    task_set_name(boot, "bootstrap");
    boot->rsp = 0; /* will be filled on first context switch out */
    boot->stack_base = NULL;
    boot->stack_size = 0;
    boot->entry = NULL;
    boot->arg = NULL;
    boot->wake_tick = 0;
    boot->run_ticks = 0;

    g_current = boot;
    g_next_id = 1;
    g_timeslice_left = SCHED_TIMESLICE_TICKS;
    g_scheduler_ready = 1;

    kprintf("[sched] initialized (bootstrap task id=0, timeslice=%u ticks)\n",
            (unsigned)SCHED_TIMESLICE_TICKS);
}

static void wake_sleepers(uint64_t now) {
    for (int i = 0; i < TASK_MAX; i++) {
        struct task *t = &g_tasks[i];
        if (t->state == TASK_SLEEPING && now >= t->wake_tick) {
            t->state = TASK_RUNNABLE;
            t->wake_tick = 0;
        }
    }
}

static struct task *pick_next(void) {
    if (!g_current) return NULL;
    int start = (int)(g_current - g_tasks);
    for (int off = 1; off <= TASK_MAX; off++) {
        int idx = (start + off) % TASK_MAX;
        struct task *t = &g_tasks[idx];
        if (t->state == TASK_RUNNABLE) return t;
    }
    /* No other runnable task; keep current if still runnable/running. */
    if (g_current->state == TASK_RUNNING || g_current->state == TASK_RUNNABLE) {
        return g_current;
    }
    return NULL;
}

static void switch_to(struct task *next) {
    if (!next || next == g_current) return;
    struct task *prev = g_current;
    if (prev->state == TASK_RUNNING) {
        prev->state = TASK_RUNNABLE;
    }
    next->state = TASK_RUNNING;
    g_current = next;
    g_timeslice_left = SCHED_TIMESLICE_TICKS;
    context_switch(&prev->rsp, next->rsp);
}

static void schedule(void) {
    if (!g_scheduler_ready || !g_current) return;

    /* Clean up zombies (free stacks) except current (shouldn't happen). */
    for (int i = 0; i < TASK_MAX; i++) {
        struct task *t = &g_tasks[i];
        if (t->state == TASK_ZOMBIE && t != g_current && t->stack_base) {
            kfree(t->stack_base);
            t->stack_base = NULL;
            t->stack_size = 0;
            t->state = TASK_UNUSED;
        }
    }

    struct task *next = pick_next();
    if (!next) return;
    if (next == g_current) {
        if (g_current->state == TASK_RUNNABLE) g_current->state = TASK_RUNNING;
        return;
    }
    switch_to(next);
}

void sched_yield(void) {
    if (!g_scheduler_ready) return;
    __asm__ volatile ("cli");
    schedule();
    __asm__ volatile ("sti");
}

void sched_sleep_ticks(uint64_t ticks) {
    if (!g_scheduler_ready || !g_current) return;
    if (ticks == 0) { sched_yield(); return; }
    __asm__ volatile ("cli");
    g_current->wake_tick = pit_ticks() + ticks;
    g_current->state = TASK_SLEEPING;
    schedule();
    __asm__ volatile ("sti");
}

void sched_tick(void) {
    if (!g_scheduler_ready || !g_current) return;
    g_current->run_ticks++;
    wake_sleepers(pit_ticks());
    if (g_timeslice_left > 0) g_timeslice_left--;
    if (g_timeslice_left == 0) {
        /* Time slice expired: preempt. */
        g_timeslice_left = SCHED_TIMESLICE_TICKS;
        /* Only preempt if another task is runnable. */
        struct task *next = pick_next();
        if (next && next != g_current) {
            /* We are in IRQ context (interrupts disabled by interrupt gate). */
            struct task *prev = g_current;
            if (prev->state == TASK_RUNNING) prev->state = TASK_RUNNABLE;
            next->state = TASK_RUNNING;
            g_current = next;
            g_timeslice_left = SCHED_TIMESLICE_TICKS;
            context_switch(&prev->rsp, next->rsp);
            return;
        }
    }
}

void sched_exit(void) {
    if (!g_scheduler_ready || !g_current) {
        for (;;) { __asm__ volatile ("cli; hlt"); }
    }
    __asm__ volatile ("cli");
    kprintf("[sched] task %u (%s) exited\n", (unsigned)g_current->id, g_current->name);
    g_current->state = TASK_ZOMBIE;
    schedule();
    /* Should not return. */
    for (;;) { __asm__ volatile ("cli; hlt"); }
}

static void task_trampoline(void) {
    /* We're now running on the new task's stack. Interrupts may be disabled
     * if we were switched from IRQ context; enable them for normal execution. */
    __asm__ volatile ("sti");
    struct task *t = g_current;
    if (t && t->entry) {
        t->entry(t->arg);
    }
    sched_exit();
}

/*
 * Initial stack layout for a new kernel thread (grows down):
 *
 *   [higher addresses]
 *   (stack top, 16-byte aligned)
 *   ret addr = task_trampoline      <- popped by context_switch's `ret`
 *   rbp = 0
 *   rbx = 0
 *   r12 = 0
 *   r13 = 0
 *   r14 = 0
 *   r15 = 0                         <- new_rsp
 *   [lower addresses]
 *
 * context_switch pops r15..rbp then rets to task_trampoline.
 * With this layout, trampoline sees RSP % 16 == 8 on entry (ABI-correct).
 */
static uint64_t make_initial_stack(uint8_t *stack_top) {
    uint64_t sp = (uint64_t)(uintptr_t)stack_top;
    /* 16-byte align the top */
    sp &= ~(uint64_t)0xF;
    /* Reserve space for r15,r14,r13,r12,rbx,rbp,ret */
    sp -= 8 * 7;
    uint64_t *frame = (uint64_t *)(uintptr_t)sp;
    frame[0] = 0; /* r15 */
    frame[1] = 0; /* r14 */
    frame[2] = 0; /* r13 */
    frame[3] = 0; /* r12 */
    frame[4] = 0; /* rbx */
    frame[5] = 0; /* rbp */
    frame[6] = (uint64_t)(uintptr_t)&task_trampoline; /* ret */
    return sp;
}

int sched_create_kernel_thread(const char *name, void (*entry)(void *arg), void *arg) {
    if (!entry) return -1;
    struct task *t = task_alloc_slot();
    if (!t) {
        kprintf("[sched] no free task slot for '%s'\n", name ? name : "?");
        return -1;
    }

    uint8_t *stack = (uint8_t *)kmalloc(TASK_STACK_SIZE);
    if (!stack) {
        kprintf("[sched] stack alloc failed for '%s'\n", name ? name : "?");
        return -1;
    }
    k_memset(stack, 0, TASK_STACK_SIZE);

    k_memset(t, 0, sizeof(*t));
    t->id = g_next_id++;
    t->state = TASK_RUNNABLE;
    task_set_name(t, name);
    t->stack_base = stack;
    t->stack_size = TASK_STACK_SIZE;
    t->entry = entry;
    t->arg = arg;
    t->wake_tick = 0;
    t->run_ticks = 0;
    t->rsp = make_initial_stack(stack + TASK_STACK_SIZE);

    kprintf("[sched] created task %u '%s' rsp=0x%lx stack=0x%lx..0x%lx\n",
            (unsigned)t->id, t->name, (unsigned long)t->rsp,
            (unsigned long)(uintptr_t)stack,
            (unsigned long)(uintptr_t)(stack + TASK_STACK_SIZE));
    return (int)t->id;
}
