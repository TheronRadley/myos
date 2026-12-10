/*
 * kernel/string.h - minimal freestanding string/memory utilities
 *
 * These functions are provided because the kernel does not link against a
 * hosted C library. The compiler may also emit calls to memcpy/memset/memmove
 * in freestanding mode, so kernel builds provide those standard symbols too.
 */
#ifndef MYOS_KERNEL_STRING_H
#define MYOS_KERNEL_STRING_H

#include <kernel/types.h>

size_t k_strlen(const char *s);
int    k_strcmp(const char *a, const char *b);
int    k_strncmp(const char *a, const char *b, size_t n);
size_t k_strlcpy(char *dst, const char *src, size_t dst_size);

void  *k_memset(void *dst, int c, size_t n);
void  *k_memcpy(void *dst, const void *src, size_t n);
void  *k_memmove(void *dst, const void *src, size_t n);
int    k_memcmp(const void *a, const void *b, size_t n);

/* Convert unsigned value to string. Returns pointer to dst (NUL-terminated).
 * base must be 2..16. */
char *k_utoa(uint64_t value, char *dst, size_t dst_size, unsigned base);

/* Convert signed value to string. Returns pointer to dst. */
char *k_itoa(int64_t value, char *dst, size_t dst_size);

/*
 * Standard names required by freestanding compiler-generated calls.
 * Only declared in kernel builds (HOST_TEST builds use the host libc).
 */
#ifndef HOST_TEST
void *memset(void *dst, int c, size_t n);
void *memcpy(void *dst, const void *src, size_t n);
void *memmove(void *dst, const void *src, size_t n);
int   memcmp(const void *a, const void *b, size_t n);
#endif

#endif /* MYOS_KERNEL_STRING_H */
