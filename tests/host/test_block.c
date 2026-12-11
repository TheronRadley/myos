#include "harness.h"
#include <kernel/block.h>
#include <kernel/string.h>

/* Stubs required by printf.c */
void serial_putc(uint16_t port, char c) { (void)port; (void)c; }
void console_putc(char c) { (void)c; }

static uint8_t g_fake_disk[512 * 4];
static int g_read_calls = 0;

static int fake_read(struct block_device *dev, uint64_t lba, uint32_t count, void *buf) {
    (void)dev;
    g_read_calls++;
    if (lba + count > 4) return -1;
    k_memcpy(buf, g_fake_disk + lba * 512, count * 512);
    return 0;
}

TEST(test_block_register_and_read) {
    block_init();
    g_read_calls = 0;
    k_memset(g_fake_disk, 0, sizeof(g_fake_disk));
    g_fake_disk[0] = 0xAA;
    g_fake_disk[511] = 0x55;
    g_fake_disk[512] = 0x99;

    struct block_device dev;
    k_memset(&dev, 0, sizeof(dev));
    k_memcpy(dev.name, "test0", 6);
    dev.sector_size = 512;
    dev.sector_count = 4;
    dev.read = fake_read;

    ASSERT_EQ_INT(block_register(&dev), 0);
    ASSERT_EQ_U64((uint64_t)block_device_count(), 1);

    struct block_device *b = block_find("test0");
    ASSERT_TRUE(b != NULL);

    uint8_t buf[512];
    k_memset(buf, 0, sizeof(buf));
    ASSERT_EQ_INT(block_read(b, 0, 1, buf), 0);
    ASSERT_EQ_U64(buf[0], 0xAA);
    ASSERT_EQ_U64(buf[511], 0x55);
    ASSERT_TRUE(g_read_calls == 1);

    ASSERT_EQ_INT(block_read(b, 1, 1, buf), 0);
    ASSERT_EQ_U64(buf[0], 0x99);
}

TEST(test_block_bounds_check) {
    block_init();
    struct block_device dev;
    k_memset(&dev, 0, sizeof(dev));
    k_memcpy(dev.name, "t", 2);
    dev.sector_size = 512;
    dev.sector_count = 2;
    dev.read = fake_read;

    ASSERT_EQ_INT(block_register(&dev), 0);
    struct block_device *b = block_get(0);
    uint8_t buf[1024];
    ASSERT_EQ_INT(block_read(b, 2, 1, buf), -1); /* out of range */
    ASSERT_EQ_INT(block_read(b, 1, 2, buf), -1); /* overflow */
}

TEST(test_block_register_rejects_bad) {
    block_init();
    struct block_device dev;
    k_memset(&dev, 0, sizeof(dev));
    ASSERT_EQ_INT(block_register(&dev), -1); /* no read */
    dev.read = fake_read;
    ASSERT_EQ_INT(block_register(&dev), -1); /* no sector size */
    dev.sector_size = 512;
    ASSERT_EQ_INT(block_register(&dev), 0);
}

int main(void) {
    RUN(test_block_register_and_read);
    RUN(test_block_bounds_check);
    RUN(test_block_register_rejects_bad);
    return test_summary("test_block");
}
