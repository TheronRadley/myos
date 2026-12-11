/*
 * kernel/arch/x86_64/pic.c - 8259 PIC driver
 *
 * Legacy PIC is used as the initial IRQ controller on single-core.
 * We remap IRQs to 32..47 to avoid conflicts with CPU exceptions.
 * APIC/IOAPIC can be used later; PIC can be masked/disabled then.
 */

#include <kernel/pic.h>
#include <kernel/io.h>

#define PIC1_CMD  0x20
#define PIC1_DATA 0x21
#define PIC2_CMD  0xA0
#define PIC2_DATA 0xA1
#define PIC_EOI   0x20

#define ICW1_INIT 0x10
#define ICW1_ICW4 0x01
#define ICW4_8086 0x01

void pic_send_eoi(uint8_t irq) {
    if (irq >= 8) {
        outb(PIC2_CMD, PIC_EOI);
    }
    outb(PIC1_CMD, PIC_EOI);
}

void pic_set_mask(uint8_t irq) {
    uint16_t port;
    uint8_t value;

    if (irq < 8) {
        port = PIC1_DATA;
    } else {
        port = PIC2_DATA;
        irq = (uint8_t)(irq - 8);
    }
    value = inb(port) | (uint8_t)(1u << irq);
    outb(port, value);
}

void pic_clear_mask(uint8_t irq) {
    uint16_t port;
    uint8_t value;

    if (irq < 8) {
        port = PIC1_DATA;
    } else {
        /* Unmask cascade (IRQ2) on master when enabling a slave IRQ. */
        value = inb(PIC1_DATA) & (uint8_t)~(1u << 2);
        outb(PIC1_DATA, value);

        port = PIC2_DATA;
        irq = (uint8_t)(irq - 8);
    }
    value = inb(port) & (uint8_t)~(1u << irq);
    outb(port, value);
}

void pic_disable(void) {
    /* Mask all IRQs on both PICs. */
    outb(PIC1_DATA, 0xFF);
    outb(PIC2_DATA, 0xFF);
}

void pic_init(void) {
    uint8_t mask1 = inb(PIC1_DATA);
    uint8_t mask2 = inb(PIC2_DATA);
    (void)mask1;
    (void)mask2;

    /* Start initialization sequence (ICW1). */
    outb(PIC1_CMD, ICW1_INIT | ICW1_ICW4);
    io_wait();
    outb(PIC2_CMD, ICW1_INIT | ICW1_ICW4);
    io_wait();

    /* ICW2: vector offsets */
    outb(PIC1_DATA, 0x20); /* master: 32-39 */
    io_wait();
    outb(PIC2_DATA, 0x28); /* slave:  40-47 */
    io_wait();

    /* ICW3: wiring */
    outb(PIC1_DATA, 0x04); /* slave on IRQ2 */
    io_wait();
    outb(PIC2_DATA, 0x02); /* cascade identity */
    io_wait();

    /* ICW4: 8086 mode */
    outb(PIC1_DATA, ICW4_8086);
    io_wait();
    outb(PIC2_DATA, ICW4_8086);
    io_wait();

    /* Mask all IRQs initially. Drivers/timer will unmask selectively. */
    outb(PIC1_DATA, 0xFF);
    outb(PIC2_DATA, 0xFF);
}
