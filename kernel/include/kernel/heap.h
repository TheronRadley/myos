/*
 * kernel/heap.h - kernel heap allocator (kmalloc/kfree)
 */

#ifndef MYOS_KERNEL_HEAP_H
#define MYOS_KERNEL_HEAP_H

#include <kernel/types.h>

void  heap_init(uint64_t heap_base, uint64_t initial_bytes, uint64_t max_bytes);
void *kmalloc(size_t size);
void *kzalloc(size_t size);
void  kfree(void *ptr);
size_t heap_total_bytes(void);
size_t heap_free_bytes(void);
size_t heap_used_bytes(void);

#endif /* MYOS_KERNEL_HEAP_H */
