/*
 * kernel/syscall.h - syscall ABI groundwork (Phase 5/7 boundary)
 *
 * Defines syscall numbers and the kernel-side dispatch interface.
 * No user-mode entry (int 0x80 / SYSCALL/SYSRET) is wired yet; this is
 * groundwork so kernel components can agree on IDs and handlers.
 */

#ifndef MYOS_KERNEL_SYSCALL_H
#define MYOS_KERNEL_SYSCALL_H

#include <kernel/types.h>
#include <kernel/isr.h>

/* Syscall numbers (MyOS ABI v0, subject to change before userland stability). */
#define SYS_DEBUG_WRITE  0  /* (const char *buf, size_t len) -> ssize_t */
#define SYS_EXIT         1  /* (int status) -> noreturn */
#define SYS_YIELD        2  /* () -> 0 */
#define SYS_GETPID       3  /* () -> pid */
#define SYS_SLEEP_TICKS  4  /* (uint64_t ticks) -> 0 */
#define SYS_MAX          16

typedef int64_t (*syscall_fn_t)(uint64_t arg0, uint64_t arg1, uint64_t arg2,
                                uint64_t arg3, uint64_t arg4, uint64_t arg5);

void syscall_init(void);
int64_t syscall_dispatch(uint64_t num, uint64_t arg0, uint64_t arg1, uint64_t arg2,
                         uint64_t arg3, uint64_t arg4, uint64_t arg5);

/* Introspection for debug/selftests */
size_t syscall_registered_count(void);

#endif /* MYOS_KERNEL_SYSCALL_H */
