/*
 * kernel/keyboard.h - PS/2 keyboard driver (scancode set 1)
 */

#ifndef MYOS_KERNEL_KEYBOARD_H
#define MYOS_KERNEL_KEYBOARD_H

#include <kernel/types.h>

#define KEY_NONE      0
#define KEY_ESCAPE    0x01
#define KEY_BACKSPACE 0x08
#define KEY_TAB       0x09
#define KEY_ENTER     '\n'
#define KEY_UP        0x80
#define KEY_DOWN      0x81
#define KEY_LEFT      0x82
#define KEY_RIGHT     0x83
#define KEY_HOME      0x84
#define KEY_END       0x85
#define KEY_PAGEUP    0x86
#define KEY_PAGEDOWN  0x87
#define KEY_DELETE    0x8A
#define KEY_F1        0x90
#define KEY_F2        0x91
#define KEY_F3        0x92
#define KEY_F4        0x93
#define KEY_F5        0x94
#define KEY_F6        0x95
#define KEY_F7        0x96
#define KEY_F8        0x97
#define KEY_F9        0x98
#define KEY_F10       0x99
#define KEY_F11       0x9A
#define KEY_F12       0x9B

struct key_event {
    uint16_t key;      /* ASCII char or KEY_* code */
    uint8_t scancode;
    uint8_t pressed;
    uint8_t shift;
    uint8_t ctrl;
    uint8_t alt;
};

void keyboard_init(void);
int  keyboard_poll(struct key_event *out);   /* returns 1 if event available */
int  keyboard_getchar(void);                  /* returns char or -1 if none */
uint64_t keyboard_irq_count(void);

#endif /* MYOS_KERNEL_KEYBOARD_H */
