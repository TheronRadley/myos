/*
 * kernel/core/block.c - minimal block device interface
 */

#include <kernel/block.h>
#include <kernel/printf.h>
#include <kernel/string.h>

static struct block_device g_block_devices[BLOCK_MAX_DEVICES];
static size_t g_block_count = 0;

static void copy_name(char *dst, size_t dst_size, const char *src) {
    if (!dst || dst_size == 0) return;
    if (!src) { dst[0] = '\0'; return; }
    size_t i = 0;
    while (src[i] != '\0' && i + 1 < dst_size) {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

void block_init(void) {
    k_memset(g_block_devices, 0, sizeof(g_block_devices));
    g_block_count = 0;
}

int block_register(struct block_device *dev) {
    if (!dev || !dev->read) return -1;
    if (dev->sector_size == 0) return -1;
    if (g_block_count >= BLOCK_MAX_DEVICES) return -1;

    struct block_device *dst = &g_block_devices[g_block_count++];
    k_memset(dst, 0, sizeof(*dst));
    copy_name(dst->name, sizeof(dst->name), dev->name);
    dst->sector_size = dev->sector_size;
    dst->sector_count = dev->sector_count;
    dst->read = dev->read;
    dst->write = dev->write;
    dst->driver_data = dev->driver_data;
    dst->present = 1;

    kprintf("[block] registered '%s' sector_size=%u sectors=%lu\n",
            dst->name, (unsigned)dst->sector_size, (unsigned long)dst->sector_count);
    return 0;
}

size_t block_device_count(void) {
    return g_block_count;
}

struct block_device *block_get(size_t index) {
    if (index >= g_block_count) return NULL;
    return &g_block_devices[index];
}

struct block_device *block_find(const char *name) {
    if (!name) return NULL;
    for (size_t i = 0; i < g_block_count; i++) {
        /* simple string compare */
        const char *a = g_block_devices[i].name;
        const char *b = name;
        size_t j = 0;
        while (a[j] != '\0' && b[j] != '\0' && a[j] == b[j]) j++;
        if (a[j] == '\0' && b[j] == '\0') return &g_block_devices[i];
    }
    return NULL;
}

int block_read(struct block_device *dev, uint64_t lba, uint32_t count, void *buf) {
    if (!dev || !dev->present || !dev->read || !buf) return -1;
    if (count == 0) return 0;
    if (dev->sector_count != 0 && lba + count > dev->sector_count) return -1;
    return dev->read(dev, lba, count, buf);
}

int block_write(struct block_device *dev, uint64_t lba, uint32_t count, const void *buf) {
    if (!dev || !dev->present || !dev->write || !buf) return -1;
    if (count == 0) return 0;
    if (dev->sector_count != 0 && lba + count > dev->sector_count) return -1;
    return dev->write(dev, lba, count, buf);
}
