/*
 * kernel/fat32.h - minimal FAT32 read-only groundwork (Phase 6)
 *
 * Read-only FAT32 support intended for boot/runtime filesystem access.
 * Limitations: no long filename (LFN) support yet, no write support,
 * no FAT12/FAT16, no journaling.
 */

#ifndef MYOS_KERNEL_FAT32_H
#define MYOS_KERNEL_FAT32_H

#include <kernel/types.h>
#include <kernel/block.h>

#define FAT32_MAX_PATH 128
#define FAT32_NAME_MAX 13 /* 8.3 + dot + NUL */

struct fat32_fs {
    struct block_device *dev;
    uint32_t bytes_per_sector;
    uint32_t sectors_per_cluster;
    uint32_t reserved_sectors;
    uint32_t fat_count;
    uint32_t sectors_per_fat;
    uint32_t root_cluster;
    uint32_t total_sectors;
    uint32_t fat_begin_lba;
    uint32_t data_begin_lba;
    uint32_t cluster_count;
    uint32_t bytes_per_cluster;
    uint8_t  type; /* 32 only for now */
};

struct fat32_dirent {
    char name[FAT32_NAME_MAX];
    uint32_t size;
    uint32_t first_cluster;
    uint8_t attr;
    uint8_t is_dir;
};

int fat32_mount(struct fat32_fs *fs, struct block_device *dev);
int fat32_read_root(struct fat32_fs *fs, void (*cb)(const struct fat32_dirent *ent, void *ctx), void *ctx);
int fat32_find(struct fat32_fs *fs, const char *path, struct fat32_dirent *out);
int fat32_read_file(struct fat32_fs *fs, const struct fat32_dirent *ent,
                    uint32_t offset, void *buf, uint32_t len, uint32_t *out_read);

#endif /* MYOS_KERNEL_FAT32_H */
