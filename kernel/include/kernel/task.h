/*
 * kernel/task.h - kernel task/thread structures (Phase 5 groundwork)
 */

#ifndef MYOS_KERNEL_TASK_H
#define MYOS_KERNEL_TASK_H

#include <kernel/types.h>

#define TASK_NAME_MAX 32
#define TASK_MAX 16
#define TASK_STACK_SIZE (16 * 1024)

typedef enum {
    TASK_UNUSED = 0,
    TASK_RUNNABLE,
    TASK_RUNNING,
    TASK_SLEEPING,
    TASK_ZOMBIE
} task_state_t;

struct task {
    uint32_t id;
    uint32_t pid;           /* owning process id (0 = bootstrap kernel process) */
    task_state_t state;
    char name[TASK_NAME_MAX];
    uint64_t rsp;           /* saved kernel stack pointer */
    uint8_t *stack_base;    /* allocated stack base (low address) */
    size_t stack_size;
    void (*entry)(void *arg);
    void *arg;
    uint64_t wake_tick;     /* for sleep */
    uint64_t run_ticks;
};

#endif /* MYOS_KERNEL_TASK_H */
