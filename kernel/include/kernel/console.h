/*
 * kernel/console.h - early framebuffer console
 *
 * Provides a minimal text console rendered into a linear framebuffer supplied
 * by the bootloader (Limine). This is intentionally simple: no scrolling
 * history, no Unicode shaping, no terminal emulation beyond basic newlines and
 * backspace. It exists so boot diagnostics are visible on screen.
 */
#ifndef MYOS_KERNEL_CONSOLE_H
#define MYOS_KERNEL_CONSOLE_H

#include <kernel/types.h>

/* Framebuffer description (matches what we need from Limine). */
struct console_fb {
    void    *addr;      /* Linear framebuffer address (virtual/HHDM-mapped) */
    uint64_t width;     /* Width in pixels */
    uint64_t height;    /* Height in pixels */
    uint64_t pitch;     /* Bytes per scanline */
    uint16_t bpp;       /* Bits per pixel */
    uint8_t  red_mask_size;
    uint8_t  red_mask_shift;
    uint8_t  green_mask_size;
    uint8_t  green_mask_shift;
    uint8_t  blue_mask_size;
    uint8_t  blue_mask_shift;
};

/* Initialize the console with a framebuffer. Safe to call with addr == NULL
 * (console becomes a no-op sink, which is useful when no framebuffer exists). */
void console_init(const struct console_fb *fb);

/* Clear the screen to the current background color. */
void console_clear(void);

/* Set foreground/background colors as 0xRRGGBB. */
void console_set_color(uint32_t fg, uint32_t bg);

/* Write one character at the current cursor position. */
void console_putc(char c);

/* Write a NUL-terminated string. */
void console_write(const char *s);

#endif /* MYOS_KERNEL_CONSOLE_H */
