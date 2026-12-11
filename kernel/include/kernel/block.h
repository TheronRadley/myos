/*
 * kernel/block.h - minimal block device interface
 */
#ifndef MYOS_KERNEL_BLOCK_H
#define MYOS_KERNEL_BLOCK_H

#include <kernel/types.h>

#define BLOCK_NAME_MAX 32
#define BLOCK_MAX_DEVICES 8

struct block_device;

typedef int (*block_read_fn)(struct block_device *dev, uint64_t lba, uint32_t count, void *buf);
typedef int (*block_write_fn)(struct block_device *dev, uint64_t lba, uint32_t count, const void *buf);

struct block_device {
    char name[BLOCK_NAME_MAX];
    uint32_t sector_size;
    uint64_t sector_count;
    block_read_fn read;
    block_write_fn write;
    void *driver_data;
    uint8_t present;
};

void block_init(void);
int block_register(struct block_device *dev);
size_t block_device_count(void);
struct block_device *block_get(size_t index);
struct block_device *block_find(const char *name);
int block_read(struct block_device *dev, uint64_t lba, uint32_t count, void *buf);
int block_write(struct block_device *dev, uint64_t lba, uint32_t count, const void *buf);

#endif /* MYOS_KERNEL_BLOCK_H */
