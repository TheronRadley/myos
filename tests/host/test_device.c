#include "harness.h"
#include <kernel/device.h>
#include <kernel/string.h>

/* Stubs required by printf.c (linked via device_dump -> kprintf in kernel;
 * we don't call device_dump here, but printf.c is linked by the Makefile rule). */
void serial_putc(uint16_t port, char c) { (void)port; (void)c; }
void console_putc(char c) { (void)c; }

TEST(test_device_registry_init_empty) {
    device_registry_init();
    ASSERT_EQ_U64((uint64_t)device_count(), 0);
    ASSERT_TRUE(device_get(0) == NULL);
}

TEST(test_device_register_and_get) {
    device_registry_init();
    int r0 = device_register("com1", DEVICE_TYPE_SERIAL, "uart16550", 4);
    int r1 = device_register("keyboard", DEVICE_TYPE_KEYBOARD, "ps2kbd", 1);
    ASSERT_EQ_INT(r0, 0);
    ASSERT_EQ_INT(r1, 0);
    ASSERT_EQ_U64((uint64_t)device_count(), 2);

    const struct device *d0 = device_get(0);
    const struct device *d1 = device_get(1);
    ASSERT_TRUE(d0 != NULL);
    ASSERT_TRUE(d1 != NULL);
    ASSERT_EQ_STR(d0->name, "com1");
    ASSERT_EQ_STR(d0->driver, "uart16550");
    ASSERT_TRUE(d0->type == DEVICE_TYPE_SERIAL);
    ASSERT_EQ_U64(d0->irq, 4);
    ASSERT_TRUE(d0->present == 1);

    ASSERT_EQ_STR(d1->name, "keyboard");
    ASSERT_TRUE(d1->type == DEVICE_TYPE_KEYBOARD);
    ASSERT_EQ_U64(d1->irq, 1);
}

TEST(test_device_type_name) {
    ASSERT_EQ_STR(device_type_name(DEVICE_TYPE_SERIAL), "serial");
    ASSERT_EQ_STR(device_type_name(DEVICE_TYPE_KEYBOARD), "keyboard");
    ASSERT_EQ_STR(device_type_name(DEVICE_TYPE_ACPI), "acpi");
    ASSERT_EQ_STR(device_type_name(DEVICE_TYPE_UNKNOWN), "unknown");
}

TEST(test_device_register_limit) {
    device_registry_init();
    for (int i = 0; i < 64; i++) {
        char name[16];
        /* simple unique names */
        name[0] = 'd';
        name[1] = (char)('0' + (i / 10));
        name[2] = (char)('0' + (i % 10));
        name[3] = '\0';
        ASSERT_EQ_INT(device_register(name, DEVICE_TYPE_OTHER, "drv", 0xFFFF), 0);
    }
    ASSERT_EQ_U64((uint64_t)device_count(), 64);
    ASSERT_EQ_INT(device_register("overflow", DEVICE_TYPE_OTHER, "drv", 0xFFFF), -1);
    ASSERT_EQ_U64((uint64_t)device_count(), 64);
}

int main(void) {
    RUN(test_device_registry_init_empty);
    RUN(test_device_register_and_get);
    RUN(test_device_type_name);
    RUN(test_device_register_limit);
    return test_summary("test_device");
}
