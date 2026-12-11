#include "harness.h"
#include <kernel/fat32.h>
#include <kernel/block.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

/* Stubs */
void kprintf(const char *fmt, ...);
void kprintf(const char *fmt, ...) { (void)fmt; }

static uint8_t *g_img = NULL;
static uint32_t g_img_sectors = 0;

static int memblk_read(struct block_device *dev, uint64_t lba, uint32_t count, void *buf) {
    (void)dev;
    if (lba + count > g_img_sectors) return -1;
    memcpy(buf, g_img + lba * 512u, (size_t)count * 512u);
    return 0;
}

static void wr16(uint8_t *p, uint16_t v) { p[0]=(uint8_t)v; p[1]=(uint8_t)(v>>8); }
static void wr32(uint8_t *p, uint32_t v) { p[0]=(uint8_t)v; p[1]=(uint8_t)(v>>8); p[2]=(uint8_t)(v>>16); p[3]=(uint8_t)(v>>24); }

static void make_test_image(void) {
    /* Layout: 66592 sectors total (enough for FAT32 cluster count). */
    uint32_t total = 66592;
    uint32_t reserved = 32;
    uint32_t spf = 512;
    uint32_t fat_count = 2;
    uint32_t spc = 1;
    uint32_t root_cluster = 2;
    uint32_t data_begin = reserved + fat_count * spf; /* 1056 */

    g_img_sectors = total;
    g_img = (uint8_t *)calloc((size_t)total, 512);
    ASSERT_TRUE(g_img != NULL);

    /* BPB */
    uint8_t *b = g_img;
    b[0] = 0xEB; b[1] = 0x3C; b[2] = 0x90;
    memcpy(b+3, "MYOSFAT ", 8);
    wr16(b+11, 512);     /* bytes per sector */
    b[13] = (uint8_t)spc;
    wr16(b+14, (uint16_t)reserved);
    b[16] = (uint8_t)fat_count;
    wr16(b+17, 0);       /* root entry count (FAT32=0) */
    wr16(b+19, 0);       /* total16 */
    b[21] = 0xF8;        /* media */
    wr16(b+22, 0);       /* spf16 */
    wr16(b+24, 63);
    wr16(b+26, 255);
    wr32(b+28, 0);       /* hidden */
    wr32(b+32, total);   /* total32 */
    wr32(b+36, spf);     /* spf32 */
    wr16(b+40, 0);       /* ext flags */
    wr16(b+42, 0);       /* fsver */
    wr32(b+44, root_cluster);
    wr16(b+48, 1);       /* fsinfo */
    wr16(b+50, 6);       /* backup boot */
    memcpy(b+82, "FAT32   ", 8);
    b[510] = 0x55; b[511] = 0xAA;

    /* FAT1 */
    uint8_t *fat = g_img + (size_t)reserved * 512;
    wr32(fat + 0*4, 0x0FFFFFF8u);
    wr32(fat + 1*4, 0x0FFFFFFFu);
    wr32(fat + 2*4, 0x0FFFFFF8u); /* root cluster EOC */
    wr32(fat + 3*4, 0x0FFFFFF8u); /* file cluster EOC */

    /* Mirror FAT2 */
    memcpy(g_img + (size_t)(reserved + spf) * 512, fat, (size_t)spf * 512);

    /* Root directory (cluster 2) */
    uint8_t *root = g_img + (size_t)(data_begin + (root_cluster - 2) * spc) * 512;
    /* Entry: HELLO.TXT */
    memset(root, ' ', 11);
    memcpy(root, "HELLO   TXT", 11);
    root[11] = 0x20; /* archive */
    wr16(root+20, 0);       /* first cluster high */
    wr16(root+26, 3);       /* first cluster low */
    wr32(root+28, 12);      /* size */

    /* Entry: SUBDIR */
    uint8_t *e2 = root + 32;
    memset(e2, ' ', 11);
    memcpy(e2, "SUBDIR     ", 11);
    e2[11] = 0x10; /* directory */
    wr16(e2+20, 0);
    wr16(e2+26, 4);
    wr32(e2+28, 0);

    /* File data cluster 3 */
    uint8_t *data3 = g_img + (size_t)(data_begin + (3 - 2) * spc) * 512;
    memcpy(data3, "Hello FAT32!", 12);

    /* Subdir cluster 4 */
    uint8_t *dir4 = g_img + (size_t)(data_begin + (4 - 2) * spc) * 512;
    /* "." entry */
    memset(dir4, ' ', 11);
    memcpy(dir4, ".          ", 11);
    dir4[11] = 0x10;
    wr16(dir4+26, 4);
    /* ".." entry */
    uint8_t *dotdot = dir4 + 32;
    memset(dotdot, ' ', 11);
    memcpy(dotdot, "..         ", 11);
    dotdot[11] = 0x10;
    wr16(dotdot+26, 2); /* parent is root */
    /* INNER.TXT */
    uint8_t *e3 = dir4 + 64;
    memset(e3, ' ', 11);
    memcpy(e3, "INNER   TXT", 11);
    e3[11] = 0x20;
    wr16(e3+26, 5);
    wr32(e3+28, 5);

    /* cluster 5 data */
    wr32(fat + 4*4, 0x0FFFFFF8u); /* subdir EOC */
    wr32(fat + 5*4, 0x0FFFFFF8u); /* inner file EOC */
    memcpy(g_img + (size_t)(reserved + spf) * 512, fat, (size_t)spf * 512); /* remirror */
    uint8_t *data5 = g_img + (size_t)(data_begin + (5 - 2) * spc) * 512;
    memcpy(data5, "Inner", 5);
}

static struct block_device g_dev;

static void setup_dev(void) {
    memset(&g_dev, 0, sizeof(g_dev));
    strcpy(g_dev.name, "memblk");
    g_dev.sector_size = 512;
    g_dev.sector_count = g_img_sectors;
    g_dev.read = memblk_read;
    g_dev.write = NULL;
    g_dev.present = 1;
}

TEST(test_fat32_mount) {
    make_test_image();
    setup_dev();
    struct fat32_fs fs;
    ASSERT_EQ_INT(fat32_mount(&fs, &g_dev), 0);
    ASSERT_EQ_U64(fs.bytes_per_sector, 512);
    ASSERT_EQ_U64(fs.sectors_per_cluster, 1);
    ASSERT_EQ_U64(fs.root_cluster, 2);
    ASSERT_EQ_U64(fs.type, 32);
    free(g_img); g_img = NULL;
}

static int g_found_hello = 0;
static int g_found_subdir = 0;
static void root_cb(const struct fat32_dirent *ent, void *ctx) {
    (void)ctx;
    if (strcmp(ent->name, "HELLO.TXT") == 0) g_found_hello = 1;
    if (strcmp(ent->name, "SUBDIR") == 0 && ent->is_dir) g_found_subdir = 1;
}

TEST(test_fat32_read_root) {
    make_test_image();
    setup_dev();
    struct fat32_fs fs;
    ASSERT_EQ_INT(fat32_mount(&fs, &g_dev), 0);
    g_found_hello = 0; g_found_subdir = 0;
    ASSERT_EQ_INT(fat32_read_root(&fs, root_cb, NULL), 0);
    ASSERT_TRUE(g_found_hello);
    ASSERT_TRUE(g_found_subdir);
    free(g_img); g_img = NULL;
}

TEST(test_fat32_find_and_read) {
    make_test_image();
    setup_dev();
    struct fat32_fs fs;
    ASSERT_EQ_INT(fat32_mount(&fs, &g_dev), 0);
    struct fat32_dirent ent;
    ASSERT_EQ_INT(fat32_find(&fs, "/HELLO.TXT", &ent), 0);
    ASSERT_TRUE(!ent.is_dir);
    ASSERT_EQ_U64(ent.size, 12);
    char buf[32];
    memset(buf, 0, sizeof(buf));
    uint32_t nr = 0;
    ASSERT_EQ_INT(fat32_read_file(&fs, &ent, 0, buf, sizeof(buf), &nr), 0);
    ASSERT_EQ_U64(nr, 12);
    ASSERT_TRUE(memcmp(buf, "Hello FAT32!", 12) == 0);
    free(g_img); g_img = NULL;
}

TEST(test_fat32_find_nested) {
    make_test_image();
    setup_dev();
    struct fat32_fs fs;
    ASSERT_EQ_INT(fat32_mount(&fs, &g_dev), 0);
    struct fat32_dirent ent;
    ASSERT_EQ_INT(fat32_find(&fs, "/SUBDIR/INNER.TXT", &ent), 0);
    ASSERT_EQ_U64(ent.size, 5);
    char buf[16];
    memset(buf, 0, sizeof(buf));
    uint32_t nr = 0;
    ASSERT_EQ_INT(fat32_read_file(&fs, &ent, 0, buf, sizeof(buf), &nr), 0);
    ASSERT_EQ_U64(nr, 5);
    ASSERT_TRUE(memcmp(buf, "Inner", 5) == 0);
    free(g_img); g_img = NULL;
}

int main(void) {
    RUN(test_fat32_mount);
    RUN(test_fat32_read_root);
    RUN(test_fat32_find_and_read);
    RUN(test_fat32_find_nested);
    return test_summary("test_fat32");
}
