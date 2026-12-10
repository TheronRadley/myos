/*
 * kernel/arch/x86_64/serial.c - 16550 UART serial driver (COM1)
 *
 * This is the earliest debug output channel. QEMU can capture it with
 * `-serial stdio`, which makes boot diagnostics verifiable in automation.
 *
 * The implementation is intentionally minimal: polled TX, no interrupts,
 * no RX buffering, no locking. Those come later with the full driver model.
 */

#include <kernel/serial.h>
#include <kernel/io.h>

#define REG_DATA    0 /* R/W: data register (DLAB=0) / divisor low (DLAB=1) */
#define REG_IER     1 /* R/W: interrupt enable / divisor high (DLAB=1) */
#define REG_FCR     2 /* W: FIFO control */
#define REG_LCR     3 /* R/W: line control */
#define REG_MCR     4 /* R/W: modem control */
#define REG_LSR     5 /* R: line status */

#define LCR_DLAB    0x80
#define LCR_8N1     0x03

#define FCR_ENABLE_FIFO 0x01
#define FCR_CLEAR_RX    0x02
#define FCR_CLEAR_TX    0x04
#define FCR_14_BYTE     0xC0

#define MCR_DTR_RTS_OUT2 0x0B

#define LSR_TX_EMPTY 0x20

static int g_serial_initialized = 0;

void serial_init(uint16_t port) {
    outb((uint16_t)(port + REG_IER), 0x00);    /* Disable interrupts */
    outb((uint16_t)(port + REG_LCR), LCR_DLAB);/* Enable DLAB */
    outb((uint16_t)(port + REG_DATA), 0x01);   /* Divisor low = 1 (115200 baud) */
    outb((uint16_t)(port + REG_IER), 0x00);    /* Divisor high = 0 */
    outb((uint16_t)(port + REG_LCR), LCR_8N1); /* 8 bits, no parity, 1 stop */
    outb((uint16_t)(port + REG_FCR), (uint8_t)(FCR_ENABLE_FIFO | FCR_CLEAR_RX |
                                               FCR_CLEAR_TX | FCR_14_BYTE));
    outb((uint16_t)(port + REG_MCR), MCR_DTR_RTS_OUT2); /* RTS/DTR/OUT2 */

    /* Basic loopback test: set loopback, send byte, check it comes back. */
    outb((uint16_t)(port + REG_MCR), 0x1E); /* Loopback + RTS/DTR/OUT1/OUT2 */
    outb((uint16_t)(port + REG_DATA), 0xAE);
    if (inb((uint16_t)(port + REG_DATA)) != 0xAE) {
        /* Serial chip not present / not responding; leave uninitialized.
         * Callers can still call serial_write() safely (it becomes a no-op). */
        g_serial_initialized = 0;
        /* Restore normal mode anyway. */
        outb((uint16_t)(port + REG_MCR), MCR_DTR_RTS_OUT2);
        return;
    }

    /* Disable loopback, enable normal operation. */
    outb((uint16_t)(port + REG_MCR), MCR_DTR_RTS_OUT2);
    g_serial_initialized = 1;
}

static int serial_tx_ready(uint16_t port) {
    return (inb((uint16_t)(port + REG_LSR)) & LSR_TX_EMPTY) != 0;
}

static int serial_tx_wait(uint16_t port) {
    /* Bounded spin to avoid hanging forever on missing/broken UART hardware.
     * The limit is arbitrary but large enough for a real 16550 at 115200 baud. */
    for (uint32_t i = 0; i < 100000u; i++) {
        if (serial_tx_ready(port)) {
            return 1;
        }
        __asm__ volatile ("pause");
    }
    return 0;
}

static void serial_put_raw(uint16_t port, uint8_t value) {
    if (!serial_tx_wait(port)) {
        /* UART appears stuck; disable further serial output to avoid hanging. */
        g_serial_initialized = 0;
        return;
    }
    outb((uint16_t)(port + REG_DATA), value);
}

void serial_putc(uint16_t port, char c) {
    if (!g_serial_initialized) {
        return;
    }
    if (c == '\n') {
        serial_put_raw(port, '\r');
        if (!g_serial_initialized) {
            return;
        }
    }
    serial_put_raw(port, (uint8_t)c);
}

void serial_write(uint16_t port, const char *s) {
    if (s == NULL) {
        return;
    }
    for (size_t i = 0; s[i] != '\0'; i++) {
        serial_putc(port, s[i]);
        if (!g_serial_initialized) {
            return;
        }
    }
}

void serial_write_bytes(uint16_t port, const void *data, size_t len) {
    const uint8_t *p = (const uint8_t *)data;
    for (size_t i = 0; i < len; i++) {
        if (!g_serial_initialized) {
            return;
        }
        serial_put_raw(port, p[i]);
    }
}

void serial_log(const char *s) {
    serial_write(COM1_PORT, s);
}
