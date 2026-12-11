/*
 * kernel/core/syscall.c - syscall dispatch groundwork
 *
 * Kernel-side syscall table/dispatch. Not exposed to user mode yet.
 * The goal is to stabilize syscall IDs and handler wiring before ring-3
 * entry (SYSCALL/SYSRET or int 0x80) and ELF userland exist.
 */

#include <kernel/syscall.h>
#include <kernel/sched.h>
#include <kernel/process.h>
#include <kernel/printf.h>
#include <kernel/pit.h>

static syscall_fn_t g_syscalls[SYS_MAX];
static size_t g_syscall_count = 0;

static int64_t sys_unimplemented(uint64_t n, uint64_t a1, uint64_t a2,
                                 uint64_t a3, uint64_t a4, uint64_t a5) {
    (void)a1; (void)a2; (void)a3; (void)a4; (void)a5;
    kprintf("[syscall] unimplemented syscall %lu\n", (unsigned long)n);
    return -38; /* -ENOSYS placeholder */
}

static int64_t sys_debug_write(uint64_t buf, uint64_t len, uint64_t a2,
                               uint64_t a3, uint64_t a4, uint64_t a5) {
    (void)a2; (void)a3; (void)a4; (void)a5;
    const char *s = (const char *)(uintptr_t)buf;
    size_t n = (size_t)len;
    if (!s) return -14; /* -EFAULT placeholder */
    /* Kernel-internal debug use only for now (no user pointer validation). */
    for (size_t i = 0; i < n; i++) {
        char c[2];
        c[0] = s[i];
        c[1] = '\0';
        kprintf("%s", c);
    }
    return (int64_t)n;
}

static int64_t sys_exit(uint64_t status, uint64_t a1, uint64_t a2,
                        uint64_t a3, uint64_t a4, uint64_t a5) {
    (void)a1; (void)a2; (void)a3; (void)a4; (void)a5;
    process_t *p = process_current();
    if (p) {
        p->state = PROC_STATE_ZOMBIE;
        p->exit_code = (int32_t)status;
    }
    /* For now, exit current kernel thread context. */
    sched_exit();
    return 0; /* not reached */
}

static int64_t sys_yield(uint64_t a0, uint64_t a1, uint64_t a2,
                         uint64_t a3, uint64_t a4, uint64_t a5) {
    (void)a0; (void)a1; (void)a2; (void)a3; (void)a4; (void)a5;
    sched_yield();
    return 0;
}

static int64_t sys_getpid(uint64_t a0, uint64_t a1, uint64_t a2,
                          uint64_t a3, uint64_t a4, uint64_t a5) {
    (void)a0; (void)a1; (void)a2; (void)a3; (void)a4; (void)a5;
    process_t *p = process_current();
    return p ? (int64_t)p->pid : 0;
}

static int64_t sys_sleep_ticks(uint64_t ticks, uint64_t a1, uint64_t a2,
                               uint64_t a3, uint64_t a4, uint64_t a5) {
    (void)a1; (void)a2; (void)a3; (void)a4; (void)a5;
    sched_sleep_ticks(ticks);
    return 0;
}

static void register_syscall(uint64_t num, syscall_fn_t fn) {
    if (num >= SYS_MAX || !fn) return;
    g_syscalls[num] = fn;
    if (num >= g_syscall_count) g_syscall_count = (size_t)num + 1;
}

void syscall_init(void) {
    for (size_t i = 0; i < SYS_MAX; i++) g_syscalls[i] = NULL;
    g_syscall_count = 0;

    register_syscall(SYS_DEBUG_WRITE, sys_debug_write);
    register_syscall(SYS_EXIT,        sys_exit);
    register_syscall(SYS_YIELD,       sys_yield);
    register_syscall(SYS_GETPID,      sys_getpid);
    register_syscall(SYS_SLEEP_TICKS, sys_sleep_ticks);

    kprintf("[syscall] initialized (max=%u, registered=%lu)\n",
            (unsigned)SYS_MAX, (unsigned long)syscall_registered_count());
}

int64_t syscall_dispatch(uint64_t num, uint64_t arg0, uint64_t arg1, uint64_t arg2,
                         uint64_t arg3, uint64_t arg4, uint64_t arg5) {
    if (num >= SYS_MAX || g_syscalls[num] == NULL) {
        return sys_unimplemented(num, arg0, arg1, arg2, arg3, arg4);
    }
    return g_syscalls[num](arg0, arg1, arg2, arg3, arg4, arg5);
}

size_t syscall_registered_count(void) {
    size_t n = 0;
    for (size_t i = 0; i < SYS_MAX; i++) {
        if (g_syscalls[i]) n++;
    }
    return n;
}
