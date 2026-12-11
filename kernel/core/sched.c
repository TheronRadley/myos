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
#include <kernel/process.h>

#define SCHED_TIMESLICE_TICKS 10

static struct task g_tasks[TASK_MAX];
static struct task *g_current = NULL;
static struct task *g_idle = NULL;
static int g_scheduler_ready = 0;
static uint32_t g_next_id = 1;
static uint32_t g_timeslice_left = SCHED_TIMESLICE_TICKS;

extern void context_switch(uint64_t *old_rsp, uint64_t new_rsp);

static void task_trampoline(void);
static void idle_task_entry(void *arg);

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

static void wake_sleepers(uint64_t now) {
    for (int i = 0; i < TASK_MAX; i++) {
        struct task *t = &g_tasks[i];
        if (t->state == TASK_SLEEPING && now >= t->wake_tick) {
            t->state = TASK_RUNNABLE;
            t->wake_tick = 0;
        }
    }
}

static int task_is_runnable(const struct task *t) {
    return t && (t->state == TASK_RUNNABLE || t->state == TASK_RUNNING);
}

static struct task *pick_next(void) {
    if (!g_current) return g_idle;

    int start = (int)(g_current - g_tasks);
    for (int off = 1; off <= TASK_MAX; off++) {
        int idx = (start + off) % TASK_MAX;
        struct task *t = &g_tasks[idx];
        if (t == g_idle) continue; /* prefer real tasks over idle */
        if (t->state == TASK_RUNNABLE) return t;
    }

    /* Current can continue if it's runnable/running. */
    if (g_current != g_idle && task_is_runnable(g_current)) {
        return g_current;
    }

    /* Fall back to idle if available. */
    if (g_idle && (g_idle->state == TASK_RUNNABLE || g_idle->state == TASK_RUNNING)) {
        return g_idle;
    }
    if (g_current->state == TASK_RUNNABLE) {
        g_current->state = TASK_RUNNING;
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

static void reap_zombies(void) {
    for (int i = 0; i < TASK_MAX; i++) {
        struct task *t = &g_tasks[i];
        if (t->state == TASK_ZOMBIE && t != g_current && t->stack_base) {
            kfree(t->stack_base);
            t->stack_base = NULL;
            t->stack_size = 0;
            t->rsp = 0;
            t->entry = NULL;
            t->arg = NULL;
            t->name[0] = '\0';
            t->state = TASK_UNUSED;
        }
    }
}

static void schedule(void) {
    if (!g_scheduler_ready || !g_current) return;
    reap_zombies();
    struct task *next = pick_next();
    if (!next) return;
    if (next == g_current) {
        if (g_current->state == TASK_RUNNABLE) g_current->state = TASK_RUNNING;
        return;
    }
    switch_to(next);
}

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

static int create_thread_internal(const char *name, void (*entry)(void *arg), void *arg, struct task **out) {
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

    /* Process-model groundwork: each kernel thread gets a kernel process record. */
    process_t *proc = process_create_kernel(name);
    uint32_t pid = proc ? proc->pid : 0;

    k_memset(t, 0, sizeof(*t));
    t->id = g_next_id++;
    t->pid = pid;
    t->state = TASK_RUNNABLE;
    task_set_name(t, name);
    t->stack_base = stack;
    t->stack_size = TASK_STACK_SIZE;
    t->entry = entry;
    t->arg = arg;
    t->wake_tick = 0;
    t->run_ticks = 0;
    t->rsp = make_initial_stack(stack + TASK_STACK_SIZE);

    if (out) *out = t;

    kprintf("[sched] created task %u pid=%u '%s' rsp=0x%lx stack=0x%lx..0x%lx\n",
            (unsigned)t->id, (unsigned)t->pid, t->name, (unsigned long)t->rsp,
            (unsigned long)(uintptr_t)stack,
            (unsigned long)(uintptr_t)(stack + TASK_STACK_SIZE));
    return (int)t->id;
}

static void idle_task_entry(void *arg) {
    (void)arg;
    for (;;) {
        __asm__ volatile ("sti; hlt");
    }
}

void sched_init(void) {
    k_memset(g_tasks, 0, sizeof(g_tasks));

    /* Task 0 represents the current bootstrap/kernel-main context. */
    struct task *boot = &g_tasks[0];
    boot->id = 0;
    boot->pid = 0;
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
    g_idle = NULL;
    g_next_id = 1;
    g_timeslice_left = SCHED_TIMESLICE_TICKS;
    g_scheduler_ready = 1;

    /* Dedicated idle task so sleeping/runnable transitions always have a fallback. */
    if (create_thread_internal("idle", idle_task_entry, NULL, &g_idle) < 0) {
        g_idle = NULL;
        kprintf("[sched] WARNING: idle task not created\n");
    }

    kprintf("[sched] initialized (bootstrap task id=0, timeslice=%u ticks)\n",
            (unsigned)SCHED_TIMESLICE_TICKS);
}

int sched_create_kernel_thread(const char *name, void (*entry)(void *arg), void *arg) {
    return create_thread_internal(name, entry, arg, NULL);
}

void sched_yield(void) {
    if (!g_scheduler_ready) return;
    __asm__ volatile ("cli");
    schedule();
    __asm__ volatile ("sti");
}

void sched_sleep_ticks(uint64_t ticks) {
    if (!g_scheduler_ready || !g_current) return;
    if (ticks == 0) {
        sched_yield();
        return;
    }
    if (g_current == g_idle) {
        /* Idle task must never sleep; just yield to others. */
        sched_yield();
        return;
    }

    __asm__ volatile ("cli");
    g_current->wake_tick = pit_ticks() + ticks;
    g_current->state = TASK_SLEEPING;
    schedule();
    /* If no other task was runnable, schedule() may have returned without
     * switching; keep this task runnable rather than running while marked sleeping. */
    if (g_current->state == TASK_SLEEPING) {
        g_current->state = TASK_RUNNING;
        g_current->wake_tick = 0;
    }
    __asm__ volatile ("sti");
}

void sched_tick(void) {
    if (!g_scheduler_ready || !g_current) return;
    g_current->run_ticks++;
    wake_sleepers(pit_ticks());

    if (g_timeslice_left > 0) g_timeslice_left--;
    if (g_timeslice_left == 0) {
        g_timeslice_left = SCHED_TIMESLICE_TICKS;
        struct task *next = pick_next();
        if (next && next != g_current) {
            /* IRQ context (interrupt gate disabled interrupts). */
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
        for (;;) {
            __asm__ volatile ("cli; hlt");
        }
    }
    __asm__ volatile ("cli");
    kprintf("[sched] task %u pid=%u (%s) exited\n",
            (unsigned)g_current->id, (unsigned)g_current->pid, g_current->name);
    /* Mark owning process as zombie (groundwork; no wait()/reap syscall yet). */
    process_t *proc = process_find(g_current->pid);
    if (proc && proc->pid != 0) {
        proc->state = PROC_STATE_ZOMBIE;
        proc->exit_code = 0;
    }
    g_current->state = TASK_ZOMBIE;
    schedule();
    /* Should not return; if it does, park safely. */
    for (;;) {
        __asm__ volatile ("sti; hlt");
    }
}

static const char *task_state_str(task_state_t s) {
    switch (s) {
        case TASK_RUNNABLE: return "runnable";
        case TASK_RUNNING:  return "running";
        case TASK_SLEEPING: return "sleeping";
        case TASK_ZOMBIE:   return "zombie";
        default:            return "unused";
    }
}

void sched_dump(void) {
    kprintf("ID   PID  STATE    RUN_TICKS   WAKE_TICK   RSP                NAME\n");
    for (int i = 0; i < TASK_MAX; i++) {
        struct task *t = &g_tasks[i];
        if (t->state == TASK_UNUSED) continue;
        kprintf("%-4u %-4u %-8s %-11lu %-11lu 0x%016lx %s%s\n",
                (unsigned)t->id,
                (unsigned)t->pid,
                task_state_str(t->state),
                (unsigned long)t->run_ticks,
                (unsigned long)t->wake_tick,
                (unsigned long)t->rsp,
                t->name,
                (t == g_current) ? " *" : "");
    }
}

static void task_trampoline(void) {
    /* Fresh task starts here after context_switch `ret`.
     * If resumed from IRQ-driven preemption, interrupts may be disabled. */
    __asm__ volatile ("sti");
    struct task *t = g_current;
    if (t && t->entry) {
        t->entry(t->arg);
    }
    sched_exit();
}
