/*
 * kernel/serial.h - serial port (UART 16550) interface
 *
 * Serial is the primary early boot diagnostic channel because it works before
 * the framebuffer is fully initialized and can be captured by QEMU (-serial stdio).
 */
#ifndef MYOS_KERNEL_SERIAL_H
#define MYOS_KERNEL_SERIAL_H

#include <kernel/types.h>

#define COM1_PORT 0x3F8

/* Initialize a 16550-compatible UART on the given I/O port. */
void serial_init(uint16_t port);

/* Write one character to the serial port (translates '\n' to '\r\n'). */
void serial_putc(uint16_t port, char c);

/* Write a NUL-terminated string to the serial port. */
void serial_write(uint16_t port, const char *s);

/* Write raw bytes to the serial port. */
void serial_write_bytes(uint16_t port, const void *data, size_t len);

/* Convenience: write to COM1. */
void serial_log(const char *s);

#endif /* MYOS_KERNEL_SERIAL_H */
