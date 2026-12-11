/*
 * kernel/core/fat32.c - minimal FAT32 read-only support
 *
 * Groundwork for Phase 6 (filesystem/storage). Read-only, 8.3 names only.
 */

#include <kernel/fat32.h>
#include <kernel/string.h>
#include <kernel/printf.h>

#define FAT_ATTR_READ_ONLY 0x01
#define FAT_ATTR_HIDDEN    0x02
#define FAT_ATTR_SYSTEM    0x04
#define FAT_ATTR_VOLUME_ID 0x08
#define FAT_ATTR_DIRECTORY 0x10
#define FAT_ATTR_ARCHIVE   0x20
#define FAT_ATTR_LFN       0x0F

#define FAT32_EOC 0x0FFFFFF8u

static uint16_t rd_le16(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}
static uint32_t rd_le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int dev_read_sector(struct fat32_fs *fs, uint32_t lba, void *buf) {
    return block_read(fs->dev, lba, 1, buf);
}

static uint32_t cluster_to_lba(struct fat32_fs *fs, uint32_t cluster) {
    return fs->data_begin_lba + (cluster - 2u) * fs->sectors_per_cluster;
}

static int fat32_read_fat_entry(struct fat32_fs *fs, uint32_t cluster, uint32_t *out) {
    uint32_t offset = cluster * 4u;
    uint32_t sector = fs->fat_begin_lba + (offset / fs->bytes_per_sector);
    uint32_t off_in_sec = offset % fs->bytes_per_sector;
    uint8_t sec[512];
    if (fs->bytes_per_sector != 512) return -1; /* minimal support */
    if (dev_read_sector(fs, sector, sec) != 0) return -2;
    *out = rd_le32(sec + off_in_sec) & 0x0FFFFFFFu;
    return 0;
}

static char to_upper(char c) {
    if (c >= 'a' && c <= 'z') return (char)(c - 'a' + 'A');
    return c;
}

static void make_short_name(const uint8_t *dirent, char out[13]) {
    int n = 0;
    /* name (8) */
    for (int i = 0; i < 8; i++) {
        char c = (char)dirent[i];
        if (c == ' ' || c == '\0') break;
        out[n++] = c;
    }
    /* ext (3) */
    int has_ext = 0;
    for (int i = 8; i < 11; i++) {
        if (dirent[i] != ' ' && dirent[i] != 0) { has_ext = 1; break; }
    }
    if (has_ext) {
        out[n++] = '.';
        for (int i = 8; i < 11; i++) {
            char c = (char)dirent[i];
            if (c == ' ' || c == '\0') break;
            out[n++] = c;
        }
    }
    out[n] = '\0';
}

static int name_eq_83(const char *path_part, size_t part_len, const char *short_name) {
    /* Case-insensitive compare against 8.3 name. */
    size_t i = 0;
    size_t j = 0;
    while (i < part_len && short_name[j]) {
        if (to_upper(path_part[i]) != to_upper(short_name[j])) return 0;
        i++; j++;
    }
    return (i == part_len && short_name[j] == '\0');
}

static int parse_dirent(const uint8_t *d, struct fat32_dirent *out) {
    if (d[0] == 0x00) return 1; /* end */
    if (d[0] == 0xE5) return 2; /* deleted */
    uint8_t attr = d[11];
    if (attr == FAT_ATTR_LFN) return 2; /* skip LFN */
    if (attr & FAT_ATTR_VOLUME_ID) return 2; /* skip volume label */

    k_memset(out, 0, sizeof(*out));
    make_short_name(d, out->name);
    out->attr = attr;
    out->is_dir = (attr & FAT_ATTR_DIRECTORY) ? 1 : 0;
    out->first_cluster = ((uint32_t)rd_le16(d + 20) << 16) | (uint32_t)rd_le16(d + 26);
    out->size = rd_le32(d + 28);
    if (out->name[0] == '\0') return 2;
    return 0;
}

static int dir_cluster_lookup(struct fat32_fs *fs, uint32_t cluster, const char *name, size_t name_len,
                              struct fat32_dirent *out) {
    uint8_t sec[512];
    uint32_t cur = cluster;
    while (cur >= 2 && cur < FAT32_EOC) {
        for (uint32_t s = 0; s < fs->sectors_per_cluster; s++) {
            uint32_t lba = cluster_to_lba(fs, cur) + s;
            if (dev_read_sector(fs, lba, sec) != 0) return -1;
            for (uint32_t off = 0; off < 512; off += 32) {
                struct fat32_dirent ent;
                int r = parse_dirent(sec + off, &ent);
                if (r == 1) return -2; /* end of dir */
                if (r != 0) continue;
                if (name_eq_83(name, name_len, ent.name)) {
                    *out = ent;
                    return 0;
                }
            }
        }
        uint32_t next = 0;
        if (fat32_read_fat_entry(fs, cur, &next) != 0) return -3;
        if (next == cur || next < 2) break;
        cur = next;
    }
    return -2;
}

static int dir_cluster_iterate(struct fat32_fs *fs, uint32_t cluster,
                               void (*cb)(const struct fat32_dirent *ent, void *ctx), void *ctx) {
    uint8_t sec[512];
    uint32_t cur = cluster;
    while (cur >= 2 && cur < FAT32_EOC) {
        for (uint32_t s = 0; s < fs->sectors_per_cluster; s++) {
            uint32_t lba = cluster_to_lba(fs, cur) + s;
            if (dev_read_sector(fs, lba, sec) != 0) return -1;
            for (uint32_t off = 0; off < 512; off += 32) {
                struct fat32_dirent ent;
                int r = parse_dirent(sec + off, &ent);
                if (r == 1) return 0;
                if (r != 0) continue;
                if (cb) cb(&ent, ctx);
            }
        }
        uint32_t next = 0;
        if (fat32_read_fat_entry(fs, cur, &next) != 0) return -2;
        if (next == cur || next < 2) break;
        cur = next;
    }
    return 0;
}

int fat32_mount(struct fat32_fs *fs, struct block_device *dev) {
    if (!fs || !dev) return -1;
    k_memset(fs, 0, sizeof(*fs));
    if (dev->sector_size != 512) {
        kprintf("[fat32] unsupported sector size %u\n", (unsigned)dev->sector_size);
        return -2;
    }
    uint8_t sec[512];
    if (block_read(dev, 0, 1, sec) != 0) return -3;

    uint16_t bps = rd_le16(sec + 11);
    uint8_t spc = sec[13];
    uint16_t reserved = rd_le16(sec + 14);
    uint8_t fat_count = sec[16];
    uint16_t sectors16 = rd_le16(sec + 19);
    uint32_t sectors32 = rd_le32(sec + 32);
    uint32_t spf16 = rd_le16(sec + 22);
    uint32_t spf32 = rd_le32(sec + 36);
    uint32_t root_cluster = rd_le32(sec + 44);

    if (bps != 512 || spc == 0 || fat_count == 0) return -4;
    uint32_t total_sectors = sectors16 ? (uint32_t)sectors16 : sectors32;
    uint32_t spf = spf16 ? spf16 : spf32;
    if (total_sectors == 0 || spf == 0) return -5;

    uint32_t fat_begin = (uint32_t)reserved;
    uint32_t data_begin = fat_begin + fat_count * spf;
    uint32_t data_sectors = total_sectors - data_begin;
    uint32_t clusters = data_sectors / spc;
    if (clusters < 65525) {
        /* Not FAT32 (likely FAT16/12) */
        kprintf("[fat32] volume is not FAT32 (clusters=%u)\n", (unsigned)clusters);
        return -6;
    }

    fs->dev = dev;
    fs->bytes_per_sector = bps;
    fs->sectors_per_cluster = spc;
    fs->reserved_sectors = reserved;
    fs->fat_count = fat_count;
    fs->sectors_per_fat = spf;
    fs->root_cluster = root_cluster;
    fs->total_sectors = total_sectors;
    fs->fat_begin_lba = fat_begin;
    fs->data_begin_lba = data_begin;
    fs->cluster_count = clusters;
    fs->bytes_per_cluster = bps * spc;
    fs->type = 32;

    kprintf("[fat32] mounted %s: bps=%u spc=%u fats=%u spf=%u root_cluster=%u data_lba=%u clusters=%u\n",
            dev->name, (unsigned)fs->bytes_per_sector, (unsigned)fs->sectors_per_cluster,
            (unsigned)fs->fat_count, (unsigned)fs->sectors_per_fat,
            (unsigned)fs->root_cluster, (unsigned)fs->data_begin_lba, (unsigned)fs->cluster_count);
    return 0;
}

int fat32_read_root(struct fat32_fs *fs, void (*cb)(const struct fat32_dirent *ent, void *ctx), void *ctx) {
    if (!fs || !fs->dev) return -1;
    return dir_cluster_iterate(fs, fs->root_cluster, cb, ctx);
}

static const char *skip_slashes(const char *p) {
    while (p && *p == '/') p++;
    return p;
}

static size_t comp_len(const char *p) {
    size_t n = 0;
    while (p[n] && p[n] != '/') n++;
    return n;
}

int fat32_find(struct fat32_fs *fs, const char *path, struct fat32_dirent *out) {
    if (!fs || !fs->dev || !path || !out) return -1;
    const char *p = skip_slashes(path);
    if (!p || *p == '\0') return -2; /* root has no single dirent */

    uint32_t dir_cluster = fs->root_cluster;
    struct fat32_dirent ent;
    while (*p) {
        size_t len = comp_len(p);
        if (len == 0) break;
        int r = dir_cluster_lookup(fs, dir_cluster, p, len, &ent);
        if (r != 0) return r;
        p = skip_slashes(p + len);
        if (*p == '\0') {
            *out = ent;
            return 0;
        }
        if (!ent.is_dir) return -3; /* intermediate not a dir */
        dir_cluster = ent.first_cluster;
        if (dir_cluster < 2) return -4;
    }
    return -2;
}

int fat32_read_file(struct fat32_fs *fs, const struct fat32_dirent *ent,
                    uint32_t offset, void *buf, uint32_t len, uint32_t *out_read) {
    if (out_read) *out_read = 0;
    if (!fs || !ent || !buf) return -1;
    if (ent->is_dir) return -2;
    if (offset >= ent->size) return 0;
    uint32_t remaining = ent->size - offset;
    if (len > remaining) len = remaining;

    uint32_t cluster = ent->first_cluster;
    uint32_t skip = offset;
    /* Skip clusters to reach offset */
    while (skip >= fs->bytes_per_cluster) {
        uint32_t next = 0;
        if (fat32_read_fat_entry(fs, cluster, &next) != 0) return -3;
        if (next >= FAT32_EOC || next < 2) return -4;
        cluster = next;
        skip -= fs->bytes_per_cluster;
    }

    uint8_t sec[512];
    uint32_t done = 0;
    while (done < len && cluster >= 2 && cluster < FAT32_EOC) {
        /* read within this cluster starting at skip */
        uint32_t cluster_off = skip;
        skip = 0;
        while (cluster_off < fs->bytes_per_cluster && done < len) {
            uint32_t sector_in_cluster = cluster_off / fs->bytes_per_sector;
            uint32_t off_in_sec = cluster_off % fs->bytes_per_sector;
            uint32_t lba = cluster_to_lba(fs, cluster) + sector_in_cluster;
            if (dev_read_sector(fs, lba, sec) != 0) return -5;
            uint32_t can = fs->bytes_per_sector - off_in_sec;
            uint32_t want = len - done;
            if (can > want) can = want;
            k_memcpy((uint8_t *)buf + done, sec + off_in_sec, can);
            done += can;
            cluster_off += can;
        }
        if (done >= len) break;
        uint32_t next = 0;
        if (fat32_read_fat_entry(fs, cluster, &next) != 0) return -6;
        if (next >= FAT32_EOC || next < 2) break;
        cluster = next;
    }

    if (out_read) *out_read = done;
    return 0;
}
