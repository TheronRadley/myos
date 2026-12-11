/*
 * kernel/arch/x86_64/pit.c - PIT timer driver
 *
 * Uses channel 0 in mode 3 (square wave generator) to generate periodic IRQ0.
 * This is the baseline timer for single-core scheduling/tick counting.
 */

#include <kernel/pit.h>
#include <kernel/pic.h>
#include <kernel/isr.h>
#include <kernel/io.h>
#include <kernel/printf.h>

#define PIT_CHANNEL0 0x40
#define PIT_COMMAND  0x43
#define PIT_INPUT_HZ 1193182u

static volatile uint64_t g_ticks = 0;
static uint32_t g_hz = 0;

static void pit_irq_handler(struct interrupt_frame *frame, void *ctx) {
    (void)frame;
    (void)ctx;
    g_ticks++;
}

uint64_t pit_ticks(void) {
    return g_ticks;
}

uint32_t pit_hz(void) {
    return g_hz;
}

void pit_init(uint32_t hz) {
    if (hz == 0) {
        hz = 100;
    }
    g_hz = hz;
    g_ticks = 0;

    uint32_t divisor = PIT_INPUT_HZ / hz;
    if (divisor == 0) divisor = 1;
    if (divisor > 0xFFFF) divisor = 0xFFFF;

    /* Channel 0, lobyte/hibyte, mode 3, binary */
    outb(PIT_COMMAND, 0x36);
    outb(PIT_CHANNEL0, (uint8_t)(divisor & 0xFF));
    outb(PIT_CHANNEL0, (uint8_t)((divisor >> 8) & 0xFF));

    isr_register_irq_handler(0, pit_irq_handler, NULL, "pit");
    pic_clear_mask(0);
}
