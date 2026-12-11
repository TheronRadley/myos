/*
 * kernel/lib/printf.c - minimal kernel printf
 *
 * Intentionally small: supports the specifiers needed for boot diagnostics
 * and panic messages. No heap usage.
 */

#include <kernel/printf.h>
#include <kernel/serial.h>
#include <kernel/console.h>
#include <kernel/string.h>
#include <kernel/spinlock.h>

static spinlock_t g_kprintf_lock = SPINLOCK_INIT;

static void out_char(kputc_fn putc, void *ctx, char c) {
    putc(c, ctx);
}

static void out_str(kputc_fn putc, void *ctx, const char *s) {
    if (s == NULL) {
        s = "(null)";
    }
    while (*s != '\0') {
        putc(*s++, ctx);
    }
}


static void out_uint_padded(kputc_fn putc, void *ctx, uint64_t val, unsigned base, int upper, int width, int zero_pad) {
    char buf[65];
    k_utoa(val, buf, sizeof(buf), base);
    if (upper) {
        for (char *p = buf; *p; p++) {
            if (*p >= 'a' && *p <= 'f') {
                *p = (char)(*p - 'a' + 'A');
            }
        }
    }
    size_t len = k_strlen(buf);
    char padch = zero_pad ? '0' : ' ';
    for (size_t n = len; (int)n < width; n++) {
        out_char(putc, ctx, padch);
    }
    out_str(putc, ctx, buf);
}

static void out_int_padded(kputc_fn putc, void *ctx, int64_t val, int width, int zero_pad) {
    char buf[32];
    k_itoa(val, buf, sizeof(buf));
    size_t len = k_strlen(buf);
    /* handle sign with zero padding */
    if (zero_pad && buf[0] == '-') {
        out_char(putc, ctx, '-');
        for (size_t n = len - 1; (int)n < width - 1; n++) {
            out_char(putc, ctx, '0');
        }
        out_str(putc, ctx, buf + 1);
        return;
    }
    char padch = zero_pad ? '0' : ' ';
    for (size_t n = len; (int)n < width; n++) {
        out_char(putc, ctx, padch);
    }
    out_str(putc, ctx, buf);
}

void kvprintf(kputc_fn putc, void *ctx, const char *fmt, va_list ap) {
    if (fmt == NULL) {
        out_str(putc, ctx, "(null fmt)");
        return;
    }

    for (size_t i = 0; fmt[i] != '\0'; i++) {
        if (fmt[i] != '%') {
            out_char(putc, ctx, fmt[i]);
            continue;
        }

        i++;
        if (fmt[i] == '\0') {
            out_char(putc, ctx, '%');
            break;
        }

        /* Flags */
        int zero_pad = 0;
        while (fmt[i] == '0') {
            zero_pad = 1;
            i++;
        }

        /* Width */
        int width = 0;
        while (fmt[i] >= '0' && fmt[i] <= '9') {
            width = width * 10 + (fmt[i] - '0');
            i++;
        }

        /* Length modifier */
        int is_long = 0;
        int is_long_long = 0;
        if (fmt[i] == 'l') {
            is_long = 1;
            i++;
            if (fmt[i] == 'l') {
                is_long_long = 1;
                i++;
            }
        }
        if (fmt[i] == '\0') {
            out_char(putc, ctx, '%');
            if (is_long) out_char(putc, ctx, 'l');
            if (is_long_long) out_char(putc, ctx, 'l');
            break;
        }

        char spec = fmt[i];
        switch (spec) {
            case '%':
                out_char(putc, ctx, '%');
                break;
            case 'c': {
                char c = (char)va_arg(ap, int);
                out_char(putc, ctx, c);
                break;
            }
            case 's': {
                const char *s = va_arg(ap, const char *);
                if (s == NULL) s = "(null)";
                size_t len = k_strlen(s);
                for (size_t n = len; (int)n < width; n++) out_char(putc, ctx, ' ');
                out_str(putc, ctx, s);
                break;
            }
            case 'd':
            case 'i': {
                int64_t v;
                if (is_long_long) v = va_arg(ap, long long);
                else if (is_long) v = va_arg(ap, long);
                else v = va_arg(ap, int);
                out_int_padded(putc, ctx, v, width, zero_pad);
                break;
            }
            case 'u': {
                uint64_t v;
                if (is_long_long) v = va_arg(ap, unsigned long long);
                else if (is_long) v = va_arg(ap, unsigned long);
                else v = va_arg(ap, unsigned int);
                out_uint_padded(putc, ctx, v, 10, 0, width, zero_pad);
                break;
            }
            case 'x': {
                uint64_t v;
                if (is_long_long) v = va_arg(ap, unsigned long long);
                else if (is_long) v = va_arg(ap, unsigned long);
                else v = va_arg(ap, unsigned int);
                out_uint_padded(putc, ctx, v, 16, 0, width, zero_pad);
                break;
            }
            case 'X': {
                uint64_t v;
                if (is_long_long) v = va_arg(ap, unsigned long long);
                else if (is_long) v = va_arg(ap, unsigned long);
                else v = va_arg(ap, unsigned int);
                out_uint_padded(putc, ctx, v, 16, 1, width, zero_pad);
                break;
            }
            case 'p': {
                uint64_t v = (uint64_t)(uintptr_t)va_arg(ap, void *);
                out_str(putc, ctx, "0x");
                /* pad to 16 hex digits for consistent pointer formatting */
                char buf[17];
                k_utoa(v, buf, sizeof(buf), 16);
                size_t len = k_strlen(buf);
                for (size_t pad = len; pad < 16; pad++) {
                    out_char(putc, ctx, '0');
                }
                out_str(putc, ctx, buf);
                break;
            }
            default:
                /* Unknown specifier: print literally to aid debugging. */
                out_char(putc, ctx, '%');
                if (zero_pad) out_char(putc, ctx, '0');
                /* width not printed back perfectly, but aids debugging */
                if (is_long) out_char(putc, ctx, 'l');
                if (is_long_long) out_char(putc, ctx, 'l');
                out_char(putc, ctx, spec);
                break;
        }
    }
}

struct buf_ctx {
    char *buf;
    size_t size;
    size_t pos;
};

static void buf_putc(char c, void *ctx) {
    struct buf_ctx *bc = (struct buf_ctx *)ctx;
    if (bc->pos + 1 < bc->size) {
        bc->buf[bc->pos++] = c;
        bc->buf[bc->pos] = '\0';
    } else if (bc->size > 0) {
        /* always keep NUL termination */
        bc->buf[bc->size - 1] = '\0';
        bc->pos++;
    }
}

void ksnprintf(char *buf, size_t buf_size, const char *fmt, ...) {
    if (buf == NULL || buf_size == 0) {
        return;
    }
    struct buf_ctx bc = { buf, buf_size, 0 };
    buf[0] = '\0';
    va_list ap;
    va_start(ap, fmt);
    kvprintf(buf_putc, &bc, fmt, ap);
    va_end(ap);
}

static void kernel_putc(char c, void *ctx) {
    (void)ctx;
    serial_putc(COM1_PORT, c);
    console_putc(c);
}

void kprintf(const char *fmt, ...) {
    uint64_t flags;
    int got = spin_lock_irqsave(&g_kprintf_lock, &flags);
    va_list ap;
    va_start(ap, fmt);
    kvprintf(kernel_putc, NULL, fmt, ap);
    va_end(ap);
    spin_unlock_irqrestore(&g_kprintf_lock, got, flags);
}
