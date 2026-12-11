/*
 * kernel/arch/x86_64/vga_text.c - VGA text mode console (80x25)
 *
 * Writes to the VGA text buffer at physical 0xB8000 (accessed via HHDM).
 * This is the classic PC text mode (mode 3). It is only visible when the
 * machine is actually in a VGA text mode (e.g. BIOS/SeaBIOS boot). Under
 * UEFI GOP framebuffer boot the buffer may still be written but not displayed.
 */

#include <kernel/vga_text.h>
#include <kernel/io.h>
#include <kernel/string.h>

#define VGA_PHYS_ADDR 0xB8000ULL
#define VGA_CRTC_INDEX 0x3D4
#define VGA_CRTC_DATA  0x3D5

static volatile uint16_t *g_vga = NULL;
static uint8_t g_color = 0x07; /* light grey on black */
static uint32_t g_row = 0;
static uint32_t g_col = 0;
static int g_ready = 0;

static inline uint16_t vga_entry(char c, uint8_t color) {
    return (uint16_t)((uint16_t)color << 8) | (uint16_t)(unsigned char)c;
}

static void update_cursor(void) {
    if (!g_ready) return;
#ifndef HOST_TEST
    uint16_t pos = (uint16_t)(g_row * VGA_TEXT_COLS + g_col);
    outb(VGA_CRTC_INDEX, 0x0F);
    outb(VGA_CRTC_DATA, (uint8_t)(pos & 0xFF));
    outb(VGA_CRTC_INDEX, 0x0E);
    outb(VGA_CRTC_DATA, (uint8_t)((pos >> 8) & 0xFF));
#else
    (void)g_row;
    (void)g_col;
#endif
}

static void clear_row(uint32_t row) {
    for (uint32_t c = 0; c < VGA_TEXT_COLS; c++) {
        g_vga[row * VGA_TEXT_COLS + c] = vga_entry(' ', g_color);
    }
}

static void scroll_if_needed(void) {
    if (g_row < VGA_TEXT_ROWS) return;

    /* Scroll up by one line. */
    for (uint32_t r = 1; r < VGA_TEXT_ROWS; r++) {
        for (uint32_t c = 0; c < VGA_TEXT_COLS; c++) {
            g_vga[(r - 1) * VGA_TEXT_COLS + c] = g_vga[r * VGA_TEXT_COLS + c];
        }
    }
    clear_row(VGA_TEXT_ROWS - 1);
    g_row = VGA_TEXT_ROWS - 1;
}

void vga_text_init(uint64_t hhdm_offset) {
    g_vga = (volatile uint16_t *)(uintptr_t)(hhdm_offset + VGA_PHYS_ADDR);
    g_color = 0x0B; /* light cyan on black - a bit more visible */
    g_row = 0;
    g_col = 0;
    g_ready = 1;
    vga_text_clear();
}

int vga_text_is_ready(void) {
    return g_ready;
}

void vga_text_clear(void) {
    if (!g_ready) return;
    for (uint32_t r = 0; r < VGA_TEXT_ROWS; r++) {
        clear_row(r);
    }
    g_row = 0;
    g_col = 0;
    update_cursor();
}

void vga_text_set_color(uint8_t fg, uint8_t bg) {
    g_color = (uint8_t)((bg << 4) | (fg & 0x0F));
}

void vga_text_putc(char c) {
    if (!g_ready) return;

    if (c == '\n') {
        g_col = 0;
        g_row++;
        scroll_if_needed();
        update_cursor();
        return;
    }
    if (c == '\r') {
        g_col = 0;
        update_cursor();
        return;
    }
    if (c == '\t') {
        uint32_t next = (g_col + 4) & ~3U;
        while (g_col < next && g_col < VGA_TEXT_COLS) {
            g_vga[g_row * VGA_TEXT_COLS + g_col] = vga_entry(' ', g_color);
            g_col++;
        }
        if (g_col >= VGA_TEXT_COLS) {
            g_col = 0;
            g_row++;
            scroll_if_needed();
        }
        update_cursor();
        return;
    }
    if (c == '\b') {
        if (g_col > 0) {
            g_col--;
            g_vga[g_row * VGA_TEXT_COLS + g_col] = vga_entry(' ', g_color);
            update_cursor();
        }
        return;
    }

    g_vga[g_row * VGA_TEXT_COLS + g_col] = vga_entry(c, g_color);
    g_col++;
    if (g_col >= VGA_TEXT_COLS) {
        g_col = 0;
        g_row++;
        scroll_if_needed();
    }
    update_cursor();
}

void vga_text_write(const char *s) {
    if (!s) return;
    while (*s) {
        vga_text_putc(*s++);
    }
}
