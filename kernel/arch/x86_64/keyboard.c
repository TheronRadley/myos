/*
 * kernel/arch/x86_64/keyboard.c - PS/2 keyboard driver (IRQ1, set 1 scancodes)
 */

#include <kernel/keyboard.h>
#include <kernel/isr.h>
#include <kernel/pic.h>
#include <kernel/ioapic.h>
#include <kernel/io.h>
#include <kernel/printf.h>

#define KBD_DATA_PORT   0x60
#define KBD_STATUS_PORT 0x64
#define KBD_BUF_SIZE    256

static struct key_event g_buf[KBD_BUF_SIZE];
static volatile uint32_t g_head = 0;
static volatile uint32_t g_tail = 0;
static volatile uint64_t g_irq_count = 0;

static uint8_t g_shift = 0;
static uint8_t g_ctrl = 0;
static uint8_t g_alt = 0;
static uint8_t g_extended = 0;

static const char g_map_normal[128] = {
    [0x01] = 27,   /* ESC */
    [0x02] = '1', [0x03] = '2', [0x04] = '3', [0x05] = '4',
    [0x06] = '5', [0x07] = '6', [0x08] = '7', [0x09] = '8',
    [0x0A] = '9', [0x0B] = '0', [0x0C] = '-', [0x0D] = '=',
    [0x0E] = '\b',
    [0x0F] = '\t',
    [0x10] = 'q', [0x11] = 'w', [0x12] = 'e', [0x13] = 'r',
    [0x14] = 't', [0x15] = 'y', [0x16] = 'u', [0x17] = 'i',
    [0x18] = 'o', [0x19] = 'p', [0x1A] = '[', [0x1B] = ']',
    [0x1C] = '\n',
    [0x1E] = 'a', [0x1F] = 's', [0x20] = 'd', [0x21] = 'f',
    [0x22] = 'g', [0x23] = 'h', [0x24] = 'j', [0x25] = 'k',
    [0x26] = 'l', [0x27] = ';', [0x28] = '\'', [0x29] = '`',
    [0x2B] = '\\',
    [0x2C] = 'z', [0x2D] = 'x', [0x2E] = 'c', [0x2F] = 'v',
    [0x30] = 'b', [0x31] = 'n', [0x32] = 'm', [0x33] = ',',
    [0x34] = '.', [0x35] = '/', [0x39] = ' ',
};

static const char g_map_shift[128] = {
    [0x01] = 27,
    [0x02] = '!', [0x03] = '@', [0x04] = '#', [0x05] = '$',
    [0x06] = '%', [0x07] = '^', [0x08] = '&', [0x09] = '*',
    [0x0A] = '(', [0x0B] = ')', [0x0C] = '_', [0x0D] = '+',
    [0x0E] = '\b',
    [0x0F] = '\t',
    [0x10] = 'Q', [0x11] = 'W', [0x12] = 'E', [0x13] = 'R',
    [0x14] = 'T', [0x15] = 'Y', [0x16] = 'U', [0x17] = 'I',
    [0x18] = 'O', [0x19] = 'P', [0x1A] = '{', [0x1B] = '}',
    [0x1C] = '\n',
    [0x1E] = 'A', [0x1F] = 'S', [0x20] = 'D', [0x21] = 'F',
    [0x22] = 'G', [0x23] = 'H', [0x24] = 'J', [0x25] = 'K',
    [0x26] = 'L', [0x27] = ':', [0x28] = '"', [0x29] = '~',
    [0x2B] = '|',
    [0x2C] = 'Z', [0x2D] = 'X', [0x2E] = 'C', [0x2F] = 'V',
    [0x30] = 'B', [0x31] = 'N', [0x32] = 'M', [0x33] = '<',
    [0x34] = '>', [0x35] = '?', [0x39] = ' ',
};

static void buf_push(struct key_event ev) {
    uint32_t next = (g_head + 1) % KBD_BUF_SIZE;
    if (next == g_tail) {
        /* drop oldest */
        g_tail = (g_tail + 1) % KBD_BUF_SIZE;
    }
    g_buf[g_head] = ev;
    g_head = next;
}

uint64_t keyboard_irq_count(void) {
    return g_irq_count;
}

int keyboard_poll(struct key_event *out) {
    if (g_tail == g_head) {
        return 0;
    }
    if (out) {
        *out = g_buf[g_tail];
    }
    g_tail = (g_tail + 1) % KBD_BUF_SIZE;
    return 1;
}

int keyboard_getchar(void) {
    struct key_event ev;
    while (keyboard_poll(&ev)) {
        if (!ev.pressed) continue;
        if (ev.key >= 0x20 && ev.key <= 0x7E) return (int)ev.key;
        if (ev.key == KEY_ENTER || ev.key == KEY_BACKSPACE || ev.key == KEY_TAB || ev.key == KEY_ESCAPE) {
            return (int)ev.key;
        }
    }
    return -1;
}

static uint16_t translate_scancode(uint8_t sc) {
    if (g_extended) {
        switch (sc) {
            case 0x48: return KEY_UP;
            case 0x50: return KEY_DOWN;
            case 0x4B: return KEY_LEFT;
            case 0x4D: return KEY_RIGHT;
            case 0x47: return KEY_HOME;
            case 0x4F: return KEY_END;
            case 0x49: return KEY_PAGEUP;
            case 0x51: return KEY_PAGEDOWN;
            case 0x53: return KEY_DELETE;
            default: return KEY_NONE;
        }
    }

    if (sc >= 0x3B && sc <= 0x44) {
        return (uint16_t)(KEY_F1 + (sc - 0x3B));
    }
    if (sc == 0x57) return KEY_F11;
    if (sc == 0x58) return KEY_F12;

    char c = g_shift ? g_map_shift[sc] : g_map_normal[sc];
    if (c != 0) return (uint16_t)(unsigned char)c;
    return KEY_NONE;
}

static void keyboard_irq_handler(struct interrupt_frame *frame, void *ctx) {
    (void)frame;
    (void)ctx;

    uint8_t status = inb(KBD_STATUS_PORT);
    if ((status & 0x01) == 0) {
        return; /* no data */
    }

    uint8_t scancode = inb(KBD_DATA_PORT);
    g_irq_count++;

    if (scancode == 0xE0) {
        g_extended = 1;
        return;
    }

    uint8_t released = (scancode & 0x80) != 0;
    uint8_t code = (uint8_t)(scancode & 0x7F);

    /* Modifier keys */
    if (code == 0x2A || code == 0x36) { /* shift */
        g_shift = released ? 0 : 1;
        g_extended = 0;
        return;
    }
    if (code == 0x1D) { /* ctrl */
        g_ctrl = released ? 0 : 1;
        g_extended = 0;
        return;
    }
    if (code == 0x38) { /* alt */
        g_alt = released ? 0 : 1;
        g_extended = 0;
        return;
    }

    uint16_t key = translate_scancode(code);

    struct key_event ev;
    ev.key = key;
    ev.scancode = scancode;
    ev.pressed = released ? 0 : 1;
    ev.shift = g_shift;
    ev.ctrl = g_ctrl;
    ev.alt = g_alt;

    if (key != KEY_NONE) {
        buf_push(ev);
    }

    g_extended = 0;
}

void keyboard_init(void) {
    /* Drain any stale data. */
    for (int i = 0; i < 16; i++) {
        if ((inb(KBD_STATUS_PORT) & 0x01) == 0) break;
        (void)inb(KBD_DATA_PORT);
    }

    isr_register_irq_handler(1, keyboard_irq_handler, NULL, "keyboard");
    if (!ioapic_is_ready()) {
        pic_clear_mask(1);
    }
    /* When IOAPIC routing is active, phase4_init routes/unmasks IRQ1. */
    kprintf("[kbd] PS/2 keyboard initialized (IRQ1, %s)\n",
            ioapic_is_ready() ? "ioapic" : "pic");
}
