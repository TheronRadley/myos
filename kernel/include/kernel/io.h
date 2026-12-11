/*
 * kernel/io.h - x86_64 port I/O helpers
 *
 * These wrap the x86 IN/OUT instructions. They are architecture-specific
 * (x86/x86_64 only) and will move under arch/ when the HAL is formalized.
 */
#ifndef MYOS_KERNEL_IO_H
#define MYOS_KERNEL_IO_H

#include <kernel/types.h>

static inline void outb(uint16_t port, uint8_t value) {
    __asm__ volatile ("outb %0, %1" : : "a"(value), "Nd"(port));
}

static inline uint8_t inb(uint16_t port) {
    uint8_t value;
    __asm__ volatile ("inb %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}

static inline void outw(uint16_t port, uint16_t value) {
    __asm__ volatile ("outw %0, %1" : : "a"(value), "Nd"(port));
}

static inline uint16_t inw(uint16_t port) {
    uint16_t value;
    __asm__ volatile ("inw %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}

static inline void outl(uint16_t port, uint32_t value) {
    __asm__ volatile ("outl %0, %1" : : "a"(value), "Nd"(port));
}

static inline uint32_t inl(uint16_t port) {
    uint32_t value;
    __asm__ volatile ("inl %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}

static inline void io_wait(void) {
    /* Port 0x80 is traditionally used for POST checkpoints; writing to it
     * is a safe way to create a small I/O delay. */
    outb(0x80, 0);
}

#endif /* MYOS_KERNEL_IO_H */
