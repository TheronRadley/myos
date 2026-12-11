/*
 * kernel/vga_text.h - VGA text mode console (80x25, 0xB8000)
 */

#ifndef MYOS_KERNEL_VGA_TEXT_H
#define MYOS_KERNEL_VGA_TEXT_H

#include <kernel/types.h>

#define VGA_TEXT_COLS 80
#define VGA_TEXT_ROWS 25

void vga_text_init(uint64_t hhdm_offset);
int  vga_text_is_ready(void);
void vga_text_clear(void);
void vga_text_set_color(uint8_t fg, uint8_t bg);
void vga_text_putc(char c);
void vga_text_write(const char *s);

#endif /* MYOS_KERNEL_VGA_TEXT_H */
