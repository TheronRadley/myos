#include "harness.h"
#include <kernel/printf.h>
#include <kernel/types.h>

/* Stubs required by printf.c's kernel_putc(). Not used by ksnprintf tests. */
void serial_putc(uint16_t port, char c) { (void)port; (void)c; }
void console_putc(char c) { (void)c; }

TEST(test_snprintf_basic) {
    char buf[64];
    ksnprintf(buf, sizeof(buf), "hello %s", "world");
    ASSERT_EQ_STR(buf, "hello world");
}

TEST(test_snprintf_integers) {
    char buf[64];
    ksnprintf(buf, sizeof(buf), "%d %ld %lld", -1, -2L, -3LL);
    ASSERT_EQ_STR(buf, "-1 -2 -3");
}

TEST(test_snprintf_unsigned_hex) {
    char buf[64];
    ksnprintf(buf, sizeof(buf), "%u %x %X", 42u, 0xabcdu, 0xabcdu);
    ASSERT_EQ_STR(buf, "42 abcd ABCD");
}

TEST(test_snprintf_pointer) {
    char buf[64];
    ksnprintf(buf, sizeof(buf), "%p", (void *)(uintptr_t)0x1234);
    ASSERT_EQ_STR(buf, "0x0000000000001234");
}

TEST(test_snprintf_percent_and_char) {
    char buf[32];
    ksnprintf(buf, sizeof(buf), "%% %c", 'Z');
    ASSERT_EQ_STR(buf, "% Z");
}

TEST(test_snprintf_null_string) {
    char buf[32];
    ksnprintf(buf, sizeof(buf), "%s", (const char *)0);
    ASSERT_EQ_STR(buf, "(null)");
}

TEST(test_snprintf_truncates) {
    char buf[6];
    ksnprintf(buf, sizeof(buf), "hello world");
    ASSERT_EQ_STR(buf, "hello");
}

TEST(test_snprintf_width_zero_pad) {
    char buf[64];
    ksnprintf(buf, sizeof(buf), "%02x:%02x.%u vendor=%04x device=%04x", 0x00u, 0x1fu, 3u, 0x8086u, 0x1234u);
    ASSERT_EQ_STR(buf, "00:1f.3 vendor=8086 device=1234");
}

TEST(test_snprintf_zero_size) {
    char buf[4] = {'X','Y','Z','W'};
    /* Should not crash or write. */
    ksnprintf(buf, 0, "hello");
    ASSERT_TRUE(buf[0] == 'X');
}

int main(void) {
    RUN(test_snprintf_basic);
    RUN(test_snprintf_integers);
    RUN(test_snprintf_unsigned_hex);
    RUN(test_snprintf_pointer);
    RUN(test_snprintf_percent_and_char);
    RUN(test_snprintf_null_string);
    RUN(test_snprintf_truncates);
    RUN(test_snprintf_width_zero_pad);
    RUN(test_snprintf_zero_size);
    return test_summary("test_printf");
}
