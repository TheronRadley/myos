#include "harness.h"
#include <kernel/vfs.h>
#include <kernel/heap.h>
#include <kernel/printf.h>
#include <stdlib.h>
#include <string.h>

/* Stubs for kernel allocator/printf used by vfs.c */
void kprintf(const char *fmt, ...) { (void)fmt; }
void *kmalloc(size_t size) { return malloc(size); }
void kfree(void *ptr) { free(ptr); }
void *kzalloc(size_t size) { return calloc(1, size); }

/* string.c is linked, but we also need to make sure k_* symbols resolve. */

TEST(test_vfs_init_root) {
    vfs_init();
    vfs_node_t *r = vfs_root();
    ASSERT_TRUE(r != NULL);
    ASSERT_TRUE(r->type == VFS_NODE_DIR);
    ASSERT_EQ_STR(r->name, "/");
}

TEST(test_vfs_mkdir_and_lookup) {
    vfs_init();
    vfs_node_t *d = vfs_mkdir("/bin");
    ASSERT_TRUE(d != NULL);
    ASSERT_TRUE(d->type == VFS_NODE_DIR);
    vfs_node_t *l = vfs_lookup("/bin");
    ASSERT_TRUE(l == d);
    ASSERT_TRUE(vfs_lookup("/nope") == NULL);
}

TEST(test_vfs_mkdir_nested) {
    vfs_init();
    ASSERT_TRUE(vfs_mkdir("/etc/myos/conf") != NULL);
    ASSERT_TRUE(vfs_lookup("/etc") != NULL);
    ASSERT_TRUE(vfs_lookup("/etc/myos") != NULL);
    ASSERT_TRUE(vfs_lookup("/etc/myos/conf") != NULL);
}

TEST(test_vfs_create_write_read) {
    vfs_init();
    vfs_mkdir("/tmp");
    vfs_node_t *f = vfs_create("/tmp/hello.txt");
    ASSERT_TRUE(f != NULL);
    ASSERT_TRUE(f->type == VFS_NODE_FILE);

    const char *msg = "hello myos";
    size_t nw = 0;
    ASSERT_EQ_INT(vfs_write(f, 0, msg, 10, &nw), 0);
    ASSERT_EQ_U64(nw, 10);

    char buf[32];
    memset(buf, 0, sizeof(buf));
    size_t nr = 0;
    ASSERT_EQ_INT(vfs_read(f, 0, buf, sizeof(buf), &nr), 0);
    ASSERT_EQ_U64(nr, 10);
    ASSERT_EQ_STR(buf, "hello myos");
}

TEST(test_vfs_fd_api) {
    vfs_init();
    int fd = vfs_open("/greet.txt", VFS_O_CREATE | VFS_O_READ | VFS_O_WRITE);
    ASSERT_TRUE(fd >= 0);
    const char *msg = "abc";
    size_t nw = 0;
    ASSERT_EQ_INT(vfs_fd_write(fd, msg, 3, &nw), 0);
    ASSERT_EQ_U64(nw, 3);
    ASSERT_EQ_INT(vfs_fd_seek(fd, 0), 0);
    char buf[8];
    memset(buf, 0, sizeof(buf));
    size_t nr = 0;
    ASSERT_EQ_INT(vfs_fd_read(fd, buf, 8, &nr), 0);
    ASSERT_EQ_U64(nr, 3);
    ASSERT_EQ_STR(buf, "abc");
    ASSERT_EQ_INT(vfs_close(fd), 0);
}

TEST(test_vfs_readdir) {
    vfs_init();
    vfs_mkdir("/dir");
    vfs_create("/dir/a");
    vfs_create("/dir/b");
    vfs_node_t *d = vfs_lookup("/dir");
    ASSERT_TRUE(d != NULL);
    vfs_dirent_t e;
    int found_a = 0, found_b = 0;
    for (size_t i = 0; ; i++) {
        int r = vfs_readdir(d, i, &e);
        if (r != 0) break;
        if (strcmp(e.name, "a") == 0) found_a = 1;
        if (strcmp(e.name, "b") == 0) found_b = 1;
    }
    ASSERT_TRUE(found_a);
    ASSERT_TRUE(found_b);
}

TEST(test_vfs_stat) {
    vfs_init();
    vfs_mkdir("/s");
    vfs_node_t *f = vfs_create("/s/f");
    ASSERT_TRUE(f != NULL);
    const char *msg = "12345";
    size_t nw = 0;
    vfs_write(f, 0, msg, 5, &nw);
    vfs_node_type_t t = VFS_NODE_NONE;
    size_t sz = 0;
    ASSERT_EQ_INT(vfs_stat("/s/f", &t, &sz), 0);
    ASSERT_TRUE(t == VFS_NODE_FILE);
    ASSERT_EQ_U64(sz, 5);
}

TEST(test_vfs_unlink) {
    vfs_init();
    vfs_create("/x");
    ASSERT_TRUE(vfs_lookup("/x") != NULL);
    ASSERT_EQ_INT(vfs_unlink("/x"), 0);
    ASSERT_TRUE(vfs_lookup("/x") == NULL);
}

int main(void) {
    RUN(test_vfs_init_root);
    RUN(test_vfs_mkdir_and_lookup);
    RUN(test_vfs_mkdir_nested);
    RUN(test_vfs_create_write_read);
    RUN(test_vfs_fd_api);
    RUN(test_vfs_readdir);
    RUN(test_vfs_stat);
    RUN(test_vfs_unlink);
    return test_summary("test_vfs");
}
