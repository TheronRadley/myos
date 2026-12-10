#include "harness.h"
#include <kernel/console.h>
#include <kernel/font8x8_basic.h>

/*
 * Host-side tests for the framebuffer console.
 *
 * We create a small in-memory 32bpp framebuffer and verify that the console
 * draws the expected pixels. This tests real console logic (cursor movement,
 * glyph rendering, scrolling, bounds handling) without needing QEMU.
 */

#define TEST_FB_WIDTH  80
#define TEST_FB_HEIGHT 48
#define TEST_FB_BPP    32
#define TEST_FB_PITCH  (TEST_FB_WIDTH * 4)

static uint32_t g_fb_pixels[TEST_FB_HEIGHT][TEST_FB_WIDTH];

static struct console_fb make_test_fb(void) {
    struct console_fb fb;
    memset(&fb, 0, sizeof(fb));
    fb.addr = g_fb_pixels;
    fb.width = TEST_FB_WIDTH;
    fb.height = TEST_FB_HEIGHT;
    fb.pitch = TEST_FB_PITCH;
    fb.bpp = TEST_FB_BPP;
    fb.red_mask_size = 8;
    fb.red_mask_shift = 16;
    fb.green_mask_size = 8;
    fb.green_mask_shift = 8;
    fb.blue_mask_size = 8;
    fb.blue_mask_shift = 0;
    return fb;
}

static uint32_t pack_rgb(uint32_t rgb) {
    /* Same layout as our test framebuffer: 0x00RRGGBB */
    return rgb & 0x00FFFFFFu;
}

static void reset_fb(void) {
    memset(g_fb_pixels, 0xAA, sizeof(g_fb_pixels));
}

static uint32_t pixel_at(uint32_t x, uint32_t y) {
    return g_fb_pixels[y][x] & 0x00FFFFFFu;
}

TEST(test_console_init_null_is_safe) {
    /* Should not crash. */
    console_init(NULL);
    console_clear();
    console_putc('A');
    console_write("hello");
    ASSERT_TRUE(1);
}

TEST(test_console_clear_fills_background) {
    reset_fb();
    struct console_fb fb = make_test_fb();
    console_init(&fb);
    console_set_color(0x112233, 0x445566);
    console_clear();

    for (uint32_t y = 0; y < TEST_FB_HEIGHT; y++) {
        for (uint32_t x = 0; x < TEST_FB_WIDTH; x++) {
            ASSERT_EQ_U64(pixel_at(x, y), pack_rgb(0x445566));
        }
    }
}

TEST(test_console_draws_glyph) {
    reset_fb();
    struct console_fb fb = make_test_fb();
    console_init(&fb);
    console_set_color(0xFFFFFF, 0x000000);
    console_clear();
    console_putc('A');

    /* Verify the top-left 8x8 cell matches the font bitmap for 'A'. */
    const unsigned char *glyph = (const unsigned char *)font8x8_basic[(unsigned char)'A'];
    int fg_count = 0;
    int bg_count = 0;
    for (uint32_t y = 0; y < 8; y++) {
        uint8_t bits = glyph[y];
        for (uint32_t x = 0; x < 8; x++) {
            int on = (bits & (uint8_t)(1u << x)) != 0;
            uint32_t expected = on ? pack_rgb(0xFFFFFF) : pack_rgb(0x000000);
            ASSERT_EQ_U64(pixel_at(x, y), expected);
            if (on) fg_count++; else bg_count++;
        }
    }
    /* 'A' should have some foreground and some background pixels. */
    ASSERT_TRUE(fg_count > 0);
    ASSERT_TRUE(bg_count > 0);
}

TEST(test_console_newline_moves_cursor) {
    reset_fb();
    struct console_fb fb = make_test_fb();
    console_init(&fb);
    console_set_color(0xFFFFFF, 0x000000);
    console_clear();
    console_write("A\nB");

    /* 'A' should be in row 0, col 0. */
    const unsigned char *glyph_a = (const unsigned char *)font8x8_basic[(unsigned char)'A'];
    ASSERT_EQ_U64(pixel_at(0, 0), (glyph_a[0] & 1u) ? pack_rgb(0xFFFFFF) : pack_rgb(0x000000));

    /* 'B' should be in row 1, col 0 (y offset = 8 pixels). */
    const unsigned char *glyph_b = (const unsigned char *)font8x8_basic[(unsigned char)'B'];
    for (uint32_t y = 0; y < 8; y++) {
        uint8_t bits = glyph_b[y];
        for (uint32_t x = 0; x < 8; x++) {
            int on = (bits & (uint8_t)(1u << x)) != 0;
            uint32_t expected = on ? pack_rgb(0xFFFFFF) : pack_rgb(0x000000);
            ASSERT_EQ_U64(pixel_at(x, 8 + y), expected);
        }
    }
}

TEST(test_console_backspace_erases) {
    reset_fb();
    struct console_fb fb = make_test_fb();
    console_init(&fb);
    console_set_color(0xFFFFFF, 0x000000);
    console_clear();
    console_putc('X');
    console_putc('\b'); /* move back and erase */

    /* The first cell should now be background. */
    for (uint32_t y = 0; y < 8; y++) {
        for (uint32_t x = 0; x < 8; x++) {
            ASSERT_EQ_U64(pixel_at(x, y), pack_rgb(0x000000));
        }
    }
}

TEST(test_console_scroll) {
    reset_fb();
    struct console_fb fb = make_test_fb();
    console_init(&fb);
    console_set_color(0xFFFFFF, 0x000000);
    console_clear();

    /* Console is 10 cols x 6 rows (80/8 x 48/8). Fill 6 rows then one more to force scroll. */
    for (int row = 0; row < 6; row++) {
        console_putc('A' + (char)row); /* one char per row */
        console_putc('\n');
    }
    /* After 6 newlines, cursor is at row 5 (0-based) and we've scrolled once.
     * Row 0 on screen should now contain what was row 1 ('B'). */
    console_putc('G'); /* write on current row (row 5 after scroll) */

    const unsigned char *glyph_b = (const unsigned char *)font8x8_basic[(unsigned char)'B'];
    /* Check top-left cell (screen row 0) matches 'B' */
    int matches = 0;
    for (uint32_t y = 0; y < 8; y++) {
        uint8_t bits = glyph_b[y];
        for (uint32_t x = 0; x < 8; x++) {
            int on = (bits & (uint8_t)(1u << x)) != 0;
            uint32_t expected = on ? pack_rgb(0xFFFFFF) : pack_rgb(0x000000);
            if (pixel_at(x, y) == expected) matches++;
        }
    }
    /* All 64 pixels should match. */
    ASSERT_EQ_INT(matches, 64);
}

TEST(test_console_ignores_unsupported_bpp) {
    struct console_fb fb = make_test_fb();
    fb.bpp = 16; /* unsupported by our minimal console */
    console_init(&fb);
    /* Should be a no-op (not crash). */
    console_clear();
    console_putc('X');
    ASSERT_TRUE(1);
}

int main(void) {
    RUN(test_console_init_null_is_safe);
    RUN(test_console_clear_fills_background);
    RUN(test_console_draws_glyph);
    RUN(test_console_newline_moves_cursor);
    RUN(test_console_backspace_erases);
    RUN(test_console_scroll);
    RUN(test_console_ignores_unsupported_bpp);
    return test_summary("test_console");
}
