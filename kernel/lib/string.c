/*
 * kernel/lib/string.c - freestanding string/memory utilities
 *
 * Keep these small, correct, and dependency-free. They are used by early boot
 * code and are also host-tested under tests/host/.
 */

#include <kernel/string.h>

size_t k_strlen(const char *s) {
    size_t n = 0;
    if (s == NULL) {
        return 0;
    }
    while (s[n] != '\0') {
        n++;
    }
    return n;
}

int k_strcmp(const char *a, const char *b) {
    const unsigned char *pa = (const unsigned char *)(a ? a : "");
    const unsigned char *pb = (const unsigned char *)(b ? b : "");
    while (*pa != '\0' && *pa == *pb) {
        pa++;
        pb++;
    }
    return (int)(*pa) - (int)(*pb);
}

int k_strncmp(const char *a, const char *b, size_t n) {
    const unsigned char *pa = (const unsigned char *)(a ? a : "");
    const unsigned char *pb = (const unsigned char *)(b ? b : "");
    for (size_t i = 0; i < n; i++) {
        if (pa[i] != pb[i] || pa[i] == '\0' || pb[i] == '\0') {
            return (int)pa[i] - (int)pb[i];
        }
    }
    return 0;
}

size_t k_strlcpy(char *dst, const char *src, size_t dst_size) {
    size_t src_len = k_strlen(src);
    if (dst == NULL || dst_size == 0) {
        return src_len;
    }
    size_t copy = src_len;
    if (copy >= dst_size) {
        copy = dst_size - 1;
    }
    for (size_t i = 0; i < copy; i++) {
        dst[i] = src[i];
    }
    dst[copy] = '\0';
    return src_len;
}

void *k_memset(void *dst, int c, size_t n) {
    unsigned char *p = (unsigned char *)dst;
    for (size_t i = 0; i < n; i++) {
        p[i] = (unsigned char)c;
    }
    return dst;
}

void *k_memcpy(void *dst, const void *src, size_t n) {
    unsigned char *d = (unsigned char *)dst;
    const unsigned char *s = (const unsigned char *)src;
    for (size_t i = 0; i < n; i++) {
        d[i] = s[i];
    }
    return dst;
}

void *k_memmove(void *dst, const void *src, size_t n) {
    unsigned char *d = (unsigned char *)dst;
    const unsigned char *s = (const unsigned char *)src;
    if (d == s || n == 0) {
        return dst;
    }
    if (d < s) {
        for (size_t i = 0; i < n; i++) {
            d[i] = s[i];
        }
    } else {
        for (size_t i = n; i > 0; i--) {
            d[i - 1] = s[i - 1];
        }
    }
    return dst;
}

int k_memcmp(const void *a, const void *b, size_t n) {
    const unsigned char *pa = (const unsigned char *)a;
    const unsigned char *pb = (const unsigned char *)b;
    for (size_t i = 0; i < n; i++) {
        if (pa[i] != pb[i]) {
            return (int)pa[i] - (int)pb[i];
        }
    }
    return 0;
}

char *k_utoa(uint64_t value, char *dst, size_t dst_size, unsigned base) {
    static const char digits[] = "0123456789abcdef";
    char tmp[65];
    size_t i = 0;

    if (dst == NULL || dst_size == 0) {
        return dst;
    }
    if (base < 2 || base > 16) {
        dst[0] = '\0';
        return dst;
    }

    if (value == 0) {
        tmp[i++] = '0';
    } else {
        while (value != 0 && i < sizeof(tmp)) {
            tmp[i++] = digits[value % base];
            value /= base;
        }
    }

    if (i + 1 > dst_size) {
        /* Not enough space: return truncated empty string to be safe. */
        dst[0] = '\0';
        return dst;
    }

    size_t out = 0;
    while (i > 0) {
        dst[out++] = tmp[--i];
    }
    dst[out] = '\0';
    return dst;
}

char *k_itoa(int64_t value, char *dst, size_t dst_size) {
    if (dst == NULL || dst_size == 0) {
        return dst;
    }
    if (value < 0) {
        /* Handle INT64_MIN safely. */
        uint64_t mag = (uint64_t)(-(value + 1)) + 1U;
        if (dst_size < 2) {
            dst[0] = '\0';
            return dst;
        }
        dst[0] = '-';
        k_utoa(mag, dst + 1, dst_size - 1, 10);
        return dst;
    }
    return k_utoa((uint64_t)value, dst, dst_size, 10);
}

/*
 * Provide standard symbol names for the freestanding kernel build.
 * The compiler may emit calls to memcpy/memset/memmove/memcmp.
 * We do not expose these in host tests to avoid clashing with libc.
 */
#ifndef HOST_TEST

void *memset(void *dst, int c, size_t n) { return k_memset(dst, c, n); }
void *memcpy(void *dst, const void *src, size_t n) { return k_memcpy(dst, src, n); }
void *memmove(void *dst, const void *src, size_t n) { return k_memmove(dst, src, n); }
int   memcmp(const void *a, const void *b, size_t n) { return k_memcmp(a, b, n); }

#endif /* HOST_TEST */
