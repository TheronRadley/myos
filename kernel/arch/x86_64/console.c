/*
 * kernel/arch/x86_64/console.c - early framebuffer text console
 *
 * Renders 8x8 bitmap glyphs into a linear framebuffer provided by Limine.
 * This is an early boot console: simple, synchronous, no allocation.
 *
 * Limitations (intentional for this stage):
 * - ASCII only (bytes 0..127), using font8x8_basic.
 * - No Unicode decoding.
 * - No ANSI escape sequence parsing.
 * - No double buffering.
 * - Scrolling is a full framebuffer memmove (fine for boot diagnostics).
 */

#include <kernel/console.h>
#include <kernel/string.h>
#include <kernel/font8x8_basic.h>
#include <kernel/vga_text.h>

#define FONT_W 8
#define FONT_H 8

static struct console_fb g_fb;
static int g_fb_ready = 0;

static uint32_t g_fg = 0xE6E6E6; /* light gray */
static uint32_t g_bg = 0x111111; /* near black */

static uint32_t g_cols = 0;
static uint32_t g_rows = 0;
static uint32_t g_cur_col = 0;
static uint32_t g_cur_row = 0;

static inline uint32_t scale_channel(uint32_t value, uint8_t mask_size, uint8_t shift) {
    /* Scale an 8-bit channel to the framebuffer mask size and position it.
     * Use 64-bit intermediate to avoid overflow (value*max can exceed 32-bit). */
    if (mask_size == 0 || mask_size >= 32) {
        /* mask_size >= 32 is unusual; treat as 8-bit identity placement. */
        return (value & 0xFFu) << shift;
    }
    uint32_t max = (1u << mask_size) - 1u;
    uint32_t scaled = (uint32_t)(((uint64_t)value * (uint64_t)max) / 255u);
    return (scaled & max) << shift;
}

static inline uint32_t rgb_to_pixel(uint32_t rgb) {
    /* Convert 0xRRGGBB to framebuffer pixel value using the masks/shifts
     * reported by Limine. */
    uint32_t r = (rgb >> 16) & 0xFFu;
    uint32_t g = (rgb >> 8) & 0xFFu;
    uint32_t b = rgb & 0xFFu;

    return scale_channel(r, g_fb.red_mask_size, g_fb.red_mask_shift) |
           scale_channel(g, g_fb.green_mask_size, g_fb.green_mask_shift) |
           scale_channel(b, g_fb.blue_mask_size, g_fb.blue_mask_shift);
}

static inline void put_pixel(uint32_t x, uint32_t y, uint32_t rgb) {
    if (!g_fb_ready || x >= g_fb.width || y >= g_fb.height) {
        return;
    }
    uint8_t *row = (uint8_t *)g_fb.addr + (uint64_t)y * g_fb.pitch;
    uint32_t pixel = rgb_to_pixel(rgb);

    if (g_fb.bpp == 32) {
        ((volatile uint32_t *)row)[x] = pixel;
    } else if (g_fb.bpp == 24) {
        size_t off = (size_t)x * 3u;
        row[off + 0] = (uint8_t)(pixel & 0xFF);
        row[off + 1] = (uint8_t)((pixel >> 8) & 0xFF);
        row[off + 2] = (uint8_t)((pixel >> 16) & 0xFF);
    } else {
        /* Unsupported bpp: do nothing rather than corrupt memory. */
    }
}

static void fill_rect(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t rgb) {
    if (!g_fb_ready) {
        return;
    }
    for (uint32_t yy = 0; yy < h; yy++) {
        uint32_t py = y + yy;
        if (py >= g_fb.height) break;
        for (uint32_t xx = 0; xx < w; xx++) {
            uint32_t px = x + xx;
            if (px >= g_fb.width) break;
            put_pixel(px, py, rgb);
        }
    }
}

static void scroll_one_line(void) {
    if (!g_fb_ready || g_rows == 0) {
        return;
    }
    size_t line_bytes = (size_t)FONT_H * (size_t)g_fb.pitch;
    size_t total_bytes = (size_t)g_fb.height * (size_t)g_fb.pitch;
    if (line_bytes >= total_bytes) {
        console_clear();
        return;
    }
    /* Move framebuffer up by one text row. */
    uint8_t *base = (uint8_t *)g_fb.addr;
    k_memmove(base, base + line_bytes, total_bytes - line_bytes);
    /* Clear the last text row. */
    uint32_t clear_y = (g_rows - 1) * FONT_H;
    fill_rect(0, clear_y, (uint32_t)g_fb.width, FONT_H, g_bg);
}

static void draw_glyph(char c, uint32_t col, uint32_t row) {
    if (!g_fb_ready) {
        return;
    }
    unsigned char uc = (unsigned char)c;
    if (uc > 127) {
        uc = '?';
    }
    /* font8x8_basic is indexed by character code; each row is a byte with
     * bits representing pixels. */
    const uint8_t *glyph = (const uint8_t *)font8x8_basic[uc];

    uint32_t px0 = col * FONT_W;
    uint32_t py0 = row * FONT_H;

    for (uint32_t y = 0; y < FONT_H; y++) {
        uint8_t bits = glyph[y];
        for (uint32_t x = 0; x < FONT_W; x++) {
            /* font8x8_basic uses bit (1 << x) for column x in the common
             * rendering convention; test empirically-safe layout. */
            int on = (bits & (uint8_t)(1u << x)) != 0;
            put_pixel(px0 + x, py0 + y, on ? g_fg : g_bg);
        }
    }
}

void console_init(const struct console_fb *fb) {
    g_fb_ready = 0;
    g_cols = 0;
    g_rows = 0;
    g_cur_col = 0;
    g_cur_row = 0;

    if (fb == NULL || fb->addr == NULL || fb->width == 0 || fb->height == 0 ||
        fb->pitch == 0 || (fb->bpp != 32 && fb->bpp != 24)) {
        return;
    }

    g_fb = *fb;
    g_cols = (uint32_t)(g_fb.width / FONT_W);
    g_rows = (uint32_t)(g_fb.height / FONT_H);
    g_fb_ready = (g_cols > 0 && g_rows > 0);
}

void console_clear(void) {
    if (!g_fb_ready) {
        return;
    }
    /* Clear by rows for simplicity and to respect pitch. */
    for (uint32_t y = 0; y < g_fb.height; y++) {
        for (uint32_t x = 0; x < g_fb.width; x++) {
            put_pixel(x, y, g_bg);
        }
    }
    g_cur_col = 0;
    g_cur_row = 0;
}

void console_set_color(uint32_t fg, uint32_t bg) {
    g_fg = fg;
    g_bg = bg;
}

static void newline(void) {
    g_cur_col = 0;
    g_cur_row++;
    if (g_cur_row >= g_rows) {
        scroll_one_line();
        g_cur_row = g_rows - 1;
    }
}

void console_putc(char c) {
    /* Mirror to VGA text backend when available (even if framebuffer is not). */
    vga_text_putc(c);

    if (!g_fb_ready) {
        return;
    }

    if (c == '\n') {
        newline();
        return;
    }
    if (c == '\r') {
        g_cur_col = 0;
        return;
    }
    if (c == '\t') {
        uint32_t next = (g_cur_col + 4u) & ~3u;
        while (g_cur_col < next) {
            /* space will also mirror to VGA again via recursion; avoid double-mirror by
             * calling framebuffer draw directly */
            draw_glyph(' ', g_cur_col, g_cur_row);
            g_cur_col++;
            if (g_cur_col >= g_cols) {
                newline();
            }
        }
        return;
    }
    if (c == '\b') {
        if (g_cur_col > 0) {
            g_cur_col--;
            draw_glyph(' ', g_cur_col, g_cur_row);
        }
        return;
    }

    if ((unsigned char)c < 32 || (unsigned char)c > 126) {
        c = '?';
    }

    draw_glyph(c, g_cur_col, g_cur_row);
    g_cur_col++;
    if (g_cur_col >= g_cols) {
        newline();
    }
}

void console_write(const char *s) {
    if (s == NULL) {
        return;
    }
    for (size_t i = 0; s[i] != '\0'; i++) {
        console_putc(s[i]);
    }
}
