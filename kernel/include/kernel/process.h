/*
 * kernel/process.h - process model groundwork (Phase 5/6 boundary)
 *
 * Minimal process abstraction. For now processes are kernel-only and share the
 * kernel address space (pml4_phys == 0 means "use kernel/global mapping").
 * This is groundwork for real user processes (per-process address spaces,
 * syscall entry, ELF loading) in later phases.
 */

#ifndef MYOS_KERNEL_PROCESS_H
#define MYOS_KERNEL_PROCESS_H

#include <kernel/types.h>

#define PROC_NAME_MAX 32
#define PROC_MAX      16

typedef enum {
    PROC_UNUSED = 0,
    PROC_KERNEL,
    PROC_USER
} proc_kind_t;

typedef enum {
    PROC_STATE_UNUSED = 0,
    PROC_STATE_READY,
    PROC_STATE_RUNNING,
    PROC_STATE_BLOCKED,
    PROC_STATE_ZOMBIE
} proc_state_t;

typedef struct process {
    uint32_t pid;
    proc_kind_t kind;
    proc_state_t state;
    char name[PROC_NAME_MAX];
    uint64_t pml4_phys;      /* 0 => kernel/global address space (no per-proc CR3 yet) */
    int32_t exit_code;
    uint32_t parent_pid;
} process_t;

void process_init(void);
process_t *process_current(void);
process_t *process_create_kernel(const char *name);
process_t *process_find(uint32_t pid);
void process_set_current(process_t *proc);
void process_exit(int32_t code);
void process_dump(void);

#endif /* MYOS_KERNEL_PROCESS_H */
