#include "harness.h"

TEST(harness_basic_assertions) {
    ASSERT_TRUE(1 == 1);
    ASSERT_FALSE(0 == 1);
    ASSERT_EQ_INT(42, 42);
    ASSERT_EQ_INT(-7, -7);
    ASSERT_EQ_U64(0xFFFFFFFFFFFFFFFFULL, 0xFFFFFFFFFFFFFFFFULL);
    ASSERT_EQ_STR("myos", "myos");
}

TEST(harness_mem_compare) {
    const unsigned char a[] = {1, 2, 3, 4};
    const unsigned char b[] = {1, 2, 3, 4};
    ASSERT_EQ_MEM(a, b, sizeof(a));
}

int main(void) {
    RUN(harness_basic_assertions);
    RUN(harness_mem_compare);
    return test_summary("test_harness");
}
