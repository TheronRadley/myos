/*
 * kernel/core/device.c - minimal device/driver registry
 */

#include <kernel/device.h>
#include <kernel/printf.h>
#include <kernel/string.h>

static struct device g_devices[DEVICE_MAX];
static size_t g_device_count = 0;

static void copy_name(char *dst, size_t dst_size, const char *src) {
    if (!dst || dst_size == 0) return;
    if (!src) {
        dst[0] = '\0';
        return;
    }
    size_t i = 0;
    while (src[i] != '\0' && i + 1 < dst_size) {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

void device_registry_init(void) {
    k_memset(g_devices, 0, sizeof(g_devices));
    g_device_count = 0;
}

int device_register(const char *name, enum device_type type, const char *driver, uint16_t irq) {
    if (g_device_count >= DEVICE_MAX) {
        return -1;
    }
    struct device *d = &g_devices[g_device_count++];
    k_memset(d, 0, sizeof(*d));
    copy_name(d->name, sizeof(d->name), name);
    copy_name(d->driver, sizeof(d->driver), driver);
    d->type = type;
    d->irq = irq;
    d->present = 1;
    return 0;
}

size_t device_count(void) {
    return g_device_count;
}

const struct device *device_get(size_t index) {
    if (index >= g_device_count) return NULL;
    return &g_devices[index];
}

const char *device_type_name(enum device_type type) {
    switch (type) {
        case DEVICE_TYPE_SERIAL:    return "serial";
        case DEVICE_TYPE_CONSOLE:   return "console";
        case DEVICE_TYPE_TIMER:     return "timer";
        case DEVICE_TYPE_INTERRUPT: return "interrupt";
        case DEVICE_TYPE_KEYBOARD:  return "keyboard";
        case DEVICE_TYPE_RTC:       return "rtc";
        case DEVICE_TYPE_PCI:       return "pci";
        case DEVICE_TYPE_STORAGE:   return "storage";
        case DEVICE_TYPE_NETWORK:   return "network";
        case DEVICE_TYPE_ACPI:      return "acpi";
        case DEVICE_TYPE_OTHER:     return "other";
        default:                    return "unknown";
    }
}

void device_dump(void) {
    kprintf("[dev] registered devices: %lu\n", (unsigned long)g_device_count);
    for (size_t i = 0; i < g_device_count; i++) {
        const struct device *d = &g_devices[i];
        if (d->irq == 0xFFFF) {
            kprintf("[dev]  %s type=%s driver=%s irq=-\n",
                    d->name, device_type_name(d->type), d->driver);
        } else {
            kprintf("[dev]  %s type=%s driver=%s irq=%u\n",
                    d->name, device_type_name(d->type), d->driver, (unsigned)d->irq);
        }
    }
}
