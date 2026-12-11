/*
 * kernel/pic.h - 8259 PIC (legacy interrupt controller)
 */

#ifndef MYOS_KERNEL_PIC_H
#define MYOS_KERNEL_PIC_H

#include <kernel/types.h>

void pic_init(void);
void pic_send_eoi(uint8_t irq);
void pic_set_mask(uint8_t irq);
void pic_clear_mask(uint8_t irq);
void pic_disable(void);

#endif /* MYOS_KERNEL_PIC_H */
