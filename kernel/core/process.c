/*
 * kernel/core/process.c - process model groundwork
 *
 * Minimal fixed-table process registry. No user-mode processes yet.
 * The scheduler still owns execution context switching; this module owns
 * process identity/metadata so later phases can attach address spaces,
 * file descriptors, and syscall context to a real process object.
 */

#include <kernel/process.h>
#include <kernel/printf.h>
#include <kernel/string.h>

static process_t g_procs[PROC_MAX];
static process_t *g_current_proc = NULL;
static uint32_t g_next_pid = 1;

static process_t *proc_alloc_slot(void) {
    for (int i = 0; i < PROC_MAX; i++) {
        if (g_procs[i].state == PROC_STATE_UNUSED) {
            return &g_procs[i];
        }
    }
    return NULL;
}

static void proc_set_name(process_t *p, const char *name) {
    size_t i = 0;
    if (!name) name = "?";
    while (name[i] && i + 1 < PROC_NAME_MAX) {
        p->name[i] = name[i];
        i++;
    }
    p->name[i] = '\0';
}

static const char *proc_kind_str(proc_kind_t k) {
    switch (k) {
        case PROC_KERNEL: return "kernel";
        case PROC_USER: return "user";
        default: return "?";
    }
}

static const char *proc_state_str(proc_state_t s) {
    switch (s) {
        case PROC_STATE_READY: return "ready";
        case PROC_STATE_RUNNING: return "running";
        case PROC_STATE_BLOCKED: return "blocked";
        case PROC_STATE_ZOMBIE: return "zombie";
        default: return "unused";
    }
}

void process_init(void) {
    k_memset(g_procs, 0, sizeof(g_procs));
    g_current_proc = NULL;
    g_next_pid = 1;

    /* PID 0: bootstrap/kernel process (represents current execution). */
    process_t *k = &g_procs[0];
    k->pid = 0;
    k->kind = PROC_KERNEL;
    k->state = PROC_STATE_RUNNING;
    proc_set_name(k, "kernel");
    k->pml4_phys = 0; /* use active kernel/global mapping */
    k->exit_code = 0;
    k->parent_pid = 0;

    g_current_proc = k;

    kprintf("[proc] initialized (pid0 kernel, max=%u)\n", (unsigned)PROC_MAX);
}

process_t *process_current(void) {
    return g_current_proc;
}

void process_set_current(process_t *proc) {
    g_current_proc = proc;
}

process_t *process_find(uint32_t pid) {
    for (int i = 0; i < PROC_MAX; i++) {
        if (g_procs[i].state != PROC_STATE_UNUSED && g_procs[i].pid == pid) {
            return &g_procs[i];
        }
    }
    return NULL;
}

process_t *process_create_kernel(const char *name) {
    process_t *p = proc_alloc_slot();
    if (!p) {
        kprintf("[proc] no free process slot for '%s'\n", name ? name : "?");
        return NULL;
    }

    k_memset(p, 0, sizeof(*p));
    p->pid = g_next_pid++;
    p->kind = PROC_KERNEL;
    p->state = PROC_STATE_READY;
    proc_set_name(p, name);
    p->pml4_phys = 0;
    p->exit_code = 0;
    p->parent_pid = g_current_proc ? g_current_proc->pid : 0;

    kprintf("[proc] created kernel process pid=%u name='%s' parent=%u\n",
            (unsigned)p->pid, p->name, (unsigned)p->parent_pid);
    return p;
}

void process_exit(int32_t code) {
    if (!g_current_proc) return;
    g_current_proc->state = PROC_STATE_ZOMBIE;
    g_current_proc->exit_code = code;
    kprintf("[proc] process pid=%u '%s' exited code=%ld\n",
            (unsigned)g_current_proc->pid, g_current_proc->name, (long)code);
}

void process_dump(void) {
    kprintf("PID  KIND    STATE    PML4               NAME\n");
    for (int i = 0; i < PROC_MAX; i++) {
        process_t *p = &g_procs[i];
        if (p->state == PROC_STATE_UNUSED) continue;
        kprintf("%-4u %-7s %-8s 0x%016lx %s\n",
                (unsigned)p->pid,
                proc_kind_str(p->kind),
                proc_state_str(p->state),
                (unsigned long)p->pml4_phys,
                p->name);
    }
}
