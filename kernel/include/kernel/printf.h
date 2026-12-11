/*
 * kernel/printf.h - minimal kernel printf
 *
 * Small formatting helper for early boot and diagnostics.
 * Supported specifiers: %s %c %d %i %u %x %X %p %lu %ld %lx %llu %lld
 * No floating point, no width/precision (kept intentionally small).
 */
#ifndef MYOS_KERNEL_PRINTF_H
#define MYOS_KERNEL_PRINTF_H

#include <kernel/types.h>
#include <stdarg.h>

typedef void (*kputc_fn)(char c, void *ctx);

void kvprintf(kputc_fn putc, void *ctx, const char *fmt, va_list ap);
void kprintf(const char *fmt, ...);
void ksnprintf(char *buf, size_t buf_size, const char *fmt, ...);

#endif /* MYOS_KERNEL_PRINTF_H */
