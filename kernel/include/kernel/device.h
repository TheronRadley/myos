/*
 * kernel/device.h - minimal device/driver registry
 *
 * Small bookkeeping layer for discovered devices and bound drivers.
 * Not a full driver framework; just enough for Phase 4 diagnostics and
 * future driver registration.
 */
#ifndef MYOS_KERNEL_DEVICE_H
#define MYOS_KERNEL_DEVICE_H

#include <kernel/types.h>

#define DEVICE_NAME_MAX  32
#define DRIVER_NAME_MAX  32
#define DEVICE_MAX       64

enum device_type {
    DEVICE_TYPE_UNKNOWN = 0,
    DEVICE_TYPE_SERIAL,
    DEVICE_TYPE_CONSOLE,
    DEVICE_TYPE_TIMER,
    DEVICE_TYPE_INTERRUPT,
    DEVICE_TYPE_KEYBOARD,
    DEVICE_TYPE_RTC,
    DEVICE_TYPE_PCI,
    DEVICE_TYPE_STORAGE,
    DEVICE_TYPE_NETWORK,
    DEVICE_TYPE_ACPI,
    DEVICE_TYPE_OTHER
};

struct device {
    char name[DEVICE_NAME_MAX];
    char driver[DRIVER_NAME_MAX];
    enum device_type type;
    uint16_t irq;          /* 0xFFFF = none/unknown */
    uint8_t present;
    uint8_t reserved;
};

void device_registry_init(void);
int device_register(const char *name, enum device_type type, const char *driver, uint16_t irq);
size_t device_count(void);
const struct device *device_get(size_t index);
const char *device_type_name(enum device_type type);
void device_dump(void);

#endif /* MYOS_KERNEL_DEVICE_H */
