#include "harness.h"
#include <kernel/string.h>

TEST(test_strlen_basic) {
    ASSERT_EQ_U64(k_strlen(""), 0);
    ASSERT_EQ_U64(k_strlen("a"), 1);
    ASSERT_EQ_U64(k_strlen("hello"), 5);
    ASSERT_EQ_U64(k_strlen("hello world"), 11);
}

TEST(test_strlen_null) {
    /* Our implementation returns 0 for NULL to be defensive in early boot. */
    ASSERT_EQ_U64(k_strlen(NULL), 0);
}

TEST(test_strcmp_basic) {
    ASSERT_EQ_INT(k_strcmp("", ""), 0);
    ASSERT_EQ_INT(k_strcmp("abc", "abc"), 0);
    ASSERT_TRUE(k_strcmp("abc", "abd") < 0);
    ASSERT_TRUE(k_strcmp("abd", "abc") > 0);
    ASSERT_TRUE(k_strcmp("abc", "ab") > 0);
    ASSERT_TRUE(k_strcmp("ab", "abc") < 0);
}

TEST(test_strcmp_null_treated_as_empty) {
    ASSERT_EQ_INT(k_strcmp(NULL, NULL), 0);
    ASSERT_EQ_INT(k_strcmp(NULL, ""), 0);
    ASSERT_TRUE(k_strcmp(NULL, "a") < 0);
    ASSERT_TRUE(k_strcmp("a", NULL) > 0);
}

TEST(test_strncmp_basic) {
    ASSERT_EQ_INT(k_strncmp("abc", "abd", 2), 0);
    ASSERT_TRUE(k_strncmp("abc", "abd", 3) < 0);
    ASSERT_EQ_INT(k_strncmp("abc", "xyz", 0), 0);
    ASSERT_EQ_INT(k_strncmp("same", "same", 100), 0);
}

TEST(test_strlcpy_basic) {
    char buf[8];
    size_t r = k_strlcpy(buf, "hello", sizeof(buf));
    ASSERT_EQ_U64(r, 5);
    ASSERT_EQ_STR(buf, "hello");
}

TEST(test_strlcpy_truncates) {
    char buf[4];
    size_t r = k_strlcpy(buf, "hello", sizeof(buf));
    ASSERT_EQ_U64(r, 5); /* returns source length */
    ASSERT_EQ_STR(buf, "hel"); /* truncated with NUL */
}

TEST(test_strlcpy_empty_dst_size) {
    char buf[4] = {'X', 'X', 'X', 'X'};
    size_t r = k_strlcpy(buf, "hello", 0);
    ASSERT_EQ_U64(r, 5);
    /* buffer must be unchanged when dst_size == 0 */
    ASSERT_TRUE(buf[0] == 'X');
}

TEST(test_strlcpy_null_dst) {
    size_t r = k_strlcpy(NULL, "hello", 0);
    ASSERT_EQ_U64(r, 5);
}

TEST(test_memset_basic) {
    unsigned char buf[8];
    k_memset(buf, 0xAB, sizeof(buf));
    for (size_t i = 0; i < sizeof(buf); i++) {
        ASSERT_EQ_INT(buf[i], 0xAB);
    }
}

TEST(test_memset_zero) {
    unsigned char buf[8] = {1,2,3,4,5,6,7,8};
    k_memset(buf, 0, sizeof(buf));
    for (size_t i = 0; i < sizeof(buf); i++) {
        ASSERT_EQ_INT(buf[i], 0);
    }
}

TEST(test_memcpy_basic) {
    const unsigned char src[] = {1,2,3,4,5};
    unsigned char dst[5] = {0};
    void *ret = k_memcpy(dst, src, sizeof(src));
    ASSERT_EQ_PTR(ret, dst);
    ASSERT_EQ_MEM(dst, src, sizeof(src));
}

TEST(test_memmove_non_overlap) {
    const char src[] = "abcdef";
    char dst[8] = {0};
    k_memmove(dst, src, sizeof(src));
    ASSERT_EQ_STR(dst, "abcdef");
}

TEST(test_memmove_overlap_forward) {
    /* dst < src: copy forward */
    char buf[16] = "abcdefgh";
    k_memmove(buf, buf + 2, 6); /* move "cdefgh" to start */
    ASSERT_EQ_STR(buf, "cdefghgh"); /* first 6 replaced, last 2 remain */
}

TEST(test_memmove_overlap_backward) {
    /* dst > src: copy backward */
    char buf[16] = "abcdefgh";
    k_memmove(buf + 2, buf, 6); /* move "abcdef" to offset 2 */
    /* result: "ababcd" + "ef"? Let's compute: original "abcdefgh"
     * move 6 bytes from buf[0..5]="abcdef" to buf[2..7]
     * => buf becomes "ababcdef" */
    ASSERT_TRUE(buf[0] == 'a');
    ASSERT_TRUE(buf[1] == 'b');
    ASSERT_TRUE(buf[2] == 'a');
    ASSERT_TRUE(buf[3] == 'b');
    ASSERT_TRUE(buf[4] == 'c');
    ASSERT_TRUE(buf[5] == 'd');
    ASSERT_TRUE(buf[6] == 'e');
    ASSERT_TRUE(buf[7] == 'f');
}

TEST(test_memcmp_basic) {
    unsigned char a[] = {1,2,3,4};
    unsigned char b[] = {1,2,3,4};
    unsigned char c[] = {1,2,3,5};
    unsigned char d[] = {1,2,3,3};
    ASSERT_EQ_INT(k_memcmp(a, b, sizeof(a)), 0);
    ASSERT_TRUE(k_memcmp(a, c, sizeof(a)) < 0);
    ASSERT_TRUE(k_memcmp(a, d, sizeof(a)) > 0);
    ASSERT_EQ_INT(k_memcmp(a, c, 3), 0); /* first 3 bytes equal */
}

TEST(test_utoa_decimal) {
    char buf[32];
    ASSERT_EQ_STR(k_utoa(0, buf, sizeof(buf), 10), "0");
    ASSERT_EQ_STR(k_utoa(1, buf, sizeof(buf), 10), "1");
    ASSERT_EQ_STR(k_utoa(42, buf, sizeof(buf), 10), "42");
    ASSERT_EQ_STR(k_utoa(1234567890ULL, buf, sizeof(buf), 10), "1234567890");
    ASSERT_EQ_STR(k_utoa(UINT64_MAX, buf, sizeof(buf), 10), "18446744073709551615");
}

TEST(test_utoa_hex) {
    char buf[32];
    ASSERT_EQ_STR(k_utoa(0, buf, sizeof(buf), 16), "0");
    ASSERT_EQ_STR(k_utoa(0xABCD, buf, sizeof(buf), 16), "abcd");
    ASSERT_EQ_STR(k_utoa(0xFFFFFFFFULL, buf, sizeof(buf), 16), "ffffffff");
    ASSERT_EQ_STR(k_utoa(UINT64_MAX, buf, sizeof(buf), 16), "ffffffffffffffff");
}

TEST(test_utoa_binary) {
    char buf[80];
    ASSERT_EQ_STR(k_utoa(0, buf, sizeof(buf), 2), "0");
    ASSERT_EQ_STR(k_utoa(5, buf, sizeof(buf), 2), "101");
    ASSERT_EQ_STR(k_utoa(255, buf, sizeof(buf), 2), "11111111");
}

TEST(test_utoa_invalid_base) {
    char buf[32];
    buf[0] = 'X';
    k_utoa(42, buf, sizeof(buf), 1);
    ASSERT_EQ_STR(buf, "");
    buf[0] = 'X';
    k_utoa(42, buf, sizeof(buf), 17);
    ASSERT_EQ_STR(buf, "");
}

TEST(test_utoa_small_buffer) {
    char buf[2];
    /* "123" needs 4 bytes including NUL, buffer is 2 => should fail safely */
    k_utoa(123, buf, sizeof(buf), 10);
    ASSERT_EQ_STR(buf, "");
}

TEST(test_itoa_basic) {
    char buf[32];
    ASSERT_EQ_STR(k_itoa(0, buf, sizeof(buf)), "0");
    ASSERT_EQ_STR(k_itoa(42, buf, sizeof(buf)), "42");
    ASSERT_EQ_STR(k_itoa(-1, buf, sizeof(buf)), "-1");
    ASSERT_EQ_STR(k_itoa(-42, buf, sizeof(buf)), "-42");
    ASSERT_EQ_STR(k_itoa(9223372036854775807LL, buf, sizeof(buf)), "9223372036854775807");
}

TEST(test_itoa_int64_min) {
    char buf[32];
    /* INT64_MIN is -9223372036854775808 */
    ASSERT_EQ_STR(k_itoa((int64_t)INT64_MIN, buf, sizeof(buf)), "-9223372036854775808");
}

int main(void) {
    RUN(test_strlen_basic);
    RUN(test_strlen_null);
    RUN(test_strcmp_basic);
    RUN(test_strcmp_null_treated_as_empty);
    RUN(test_strncmp_basic);
    RUN(test_strlcpy_basic);
    RUN(test_strlcpy_truncates);
    RUN(test_strlcpy_empty_dst_size);
    RUN(test_strlcpy_null_dst);
    RUN(test_memset_basic);
    RUN(test_memset_zero);
    RUN(test_memcpy_basic);
    RUN(test_memmove_non_overlap);
    RUN(test_memmove_overlap_forward);
    RUN(test_memmove_overlap_backward);
    RUN(test_memcmp_basic);
    RUN(test_utoa_decimal);
    RUN(test_utoa_hex);
    RUN(test_utoa_binary);
    RUN(test_utoa_invalid_base);
    RUN(test_utoa_small_buffer);
    RUN(test_itoa_basic);
    RUN(test_itoa_int64_min);
    return test_summary("test_string");
}
