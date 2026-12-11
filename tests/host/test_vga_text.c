#include "harness.h"
#include <kernel/vga_text.h>

static uint16_t buf[VGA_TEXT_COLS * VGA_TEXT_ROWS];

static void reset_vga(void) {
    memset(buf, 0, sizeof(buf));
    uint64_t hhdm = (uint64_t)(uintptr_t)buf - 0xB8000ULL;
    vga_text_init(hhdm);
}

static char cell_char(uint32_t row, uint32_t col) {
    return (char)(buf[row * VGA_TEXT_COLS + col] & 0xFF);
}

TEST(test_vga_clear) {
    reset_vga();
    ASSERT_EQ_INT(cell_char(0, 0), ' ');
    ASSERT_EQ_INT(cell_char(VGA_TEXT_ROWS - 1, VGA_TEXT_COLS - 1), ' ');
}

TEST(test_vga_write) {
    reset_vga();
    vga_text_write("Hello");
    ASSERT_EQ_INT(cell_char(0, 0), 'H');
    ASSERT_EQ_INT(cell_char(0, 1), 'e');
    ASSERT_EQ_INT(cell_char(0, 2), 'l');
    ASSERT_EQ_INT(cell_char(0, 3), 'l');
    ASSERT_EQ_INT(cell_char(0, 4), 'o');
}

TEST(test_vga_newline) {
    reset_vga();
    vga_text_write("A\nB");
    ASSERT_EQ_INT(cell_char(0, 0), 'A');
    ASSERT_EQ_INT(cell_char(1, 0), 'B');
}

TEST(test_vga_tab) {
    reset_vga();
    vga_text_putc('\t');
    /* tab to col 4 */
    vga_text_putc('X');
    ASSERT_EQ_INT(cell_char(0, 0), ' ');
    ASSERT_EQ_INT(cell_char(0, 4), 'X');
}

int main(void) {
    RUN(test_vga_clear);
    RUN(test_vga_write);
    RUN(test_vga_newline);
    RUN(test_vga_tab);
    return test_summary("test_vga_text");
}
