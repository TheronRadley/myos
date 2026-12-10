/*
 * tests/host/harness.h - minimal host-side test harness
 *
 * Used by host-compiled unit tests (normal Linux binaries). Each test file is
 * compiled as its own executable and returns non-zero on failure.
 */
#ifndef MYOS_TEST_HARNESS_H
#define MYOS_TEST_HARNESS_H

#include <stdio.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>

static int g_test_assertions = 0;
static int g_test_failures = 0;
static int g_test_cases = 0;
static int g_test_case_failures = 0;

#define TEST(name) static void name(void)

#define RUN(name) do { \
    int _before = g_test_failures; \
    g_test_cases++; \
    printf("  [RUN ] %s\n", #name); \
    name(); \
    if (g_test_failures == _before) { \
        printf("  [ OK ] %s\n", #name); \
    } else { \
        g_test_case_failures++; \
        printf("  [FAIL] %s\n", #name); \
    } \
} while (0)

#define ASSERT_TRUE(expr) do { \
    g_test_assertions++; \
    if (!(expr)) { \
        g_test_failures++; \
        fprintf(stderr, "    %s:%d: ASSERT_TRUE failed: %s\n", __FILE__, __LINE__, #expr); \
    } \
} while (0)

#define ASSERT_FALSE(expr) do { \
    g_test_assertions++; \
    if ((expr)) { \
        g_test_failures++; \
        fprintf(stderr, "    %s:%d: ASSERT_FALSE failed: %s\n", __FILE__, __LINE__, #expr); \
    } \
} while (0)

#define ASSERT_EQ_INT(got, want) do { \
    long long _got = (long long)(got); \
    long long _want = (long long)(want); \
    g_test_assertions++; \
    if (_got != _want) { \
        g_test_failures++; \
        fprintf(stderr, "    %s:%d: ASSERT_EQ_INT failed: got=%lld want=%lld\n", \
                __FILE__, __LINE__, _got, _want); \
    } \
} while (0)

#define ASSERT_EQ_U64(got, want) do { \
    unsigned long long _got = (unsigned long long)(got); \
    unsigned long long _want = (unsigned long long)(want); \
    g_test_assertions++; \
    if (_got != _want) { \
        g_test_failures++; \
        fprintf(stderr, "    %s:%d: ASSERT_EQ_U64 failed: got=%llu want=%llu\n", \
                __FILE__, __LINE__, _got, _want); \
    } \
} while (0)

#define ASSERT_EQ_PTR(got, want) do { \
    const void *_got = (const void *)(got); \
    const void *_want = (const void *)(want); \
    g_test_assertions++; \
    if (_got != _want) { \
        g_test_failures++; \
        fprintf(stderr, "    %s:%d: ASSERT_EQ_PTR failed: got=%p want=%p\n", \
                __FILE__, __LINE__, _got, _want); \
    } \
} while (0)

#define ASSERT_EQ_STR(got, want) do { \
    const char *_got = (const char *)(got); \
    const char *_want = (const char *)(want); \
    g_test_assertions++; \
    if ((_got == NULL && _want != NULL) || (_got != NULL && _want == NULL) || \
        (_got != NULL && _want != NULL && strcmp(_got, _want) != 0)) { \
        g_test_failures++; \
        fprintf(stderr, "    %s:%d: ASSERT_EQ_STR failed: got=\"%s\" want=\"%s\"\n", \
                __FILE__, __LINE__, _got ? _got : "(null)", _want ? _want : "(null)"); \
    } \
} while (0)

#define ASSERT_EQ_MEM(got, want, n) do { \
    const void *_got = (const void *)(got); \
    const void *_want = (const void *)(want); \
    size_t _n = (size_t)(n); \
    g_test_assertions++; \
    if (memcmp(_got, _want, _n) != 0) { \
        g_test_failures++; \
        fprintf(stderr, "    %s:%d: ASSERT_EQ_MEM failed (%zu bytes)\n", \
                __FILE__, __LINE__, _n); \
    } \
} while (0)

static inline int test_summary(const char *suite_name) {
    printf("%s: %d cases, %d assertions, %d failures\n",
           suite_name, g_test_cases, g_test_assertions, g_test_failures);
    return (g_test_failures == 0) ? 0 : 1;
}

#endif /* MYOS_TEST_HARNESS_H */
