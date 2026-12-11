/*
 * kernel/vfs.h - minimal VFS + ramfs groundwork (Phase 6)
 *
 * Small in-memory filesystem interface to support early kernel/userland
 * bring-up (initramfs-style root). Not a full POSIX VFS yet.
 */

#ifndef MYOS_KERNEL_VFS_H
#define MYOS_KERNEL_VFS_H

#include <kernel/types.h>

#define VFS_NAME_MAX 64
#define VFS_PATH_MAX 256
#define VFS_MAX_NODES 128
#define VFS_MAX_FDS   64

typedef enum {
    VFS_NODE_NONE = 0,
    VFS_NODE_FILE = 1,
    VFS_NODE_DIR  = 2,
} vfs_node_type_t;

struct vfs_node;

typedef struct vfs_dirent {
    char name[VFS_NAME_MAX];
    vfs_node_type_t type;
    struct vfs_node *node;
} vfs_dirent_t;

typedef struct vfs_node {
    char name[VFS_NAME_MAX];
    vfs_node_type_t type;
    size_t size;
    size_t capacity;
    uint8_t *data;              /* file content (ramfs) */
    struct vfs_node *parent;
    vfs_dirent_t *entries;      /* dir entries */
    size_t entry_count;
    size_t entry_cap;
    uint32_t refcount;
} vfs_node_t;

typedef struct vfs_file {
    vfs_node_t *node;
    size_t offset;
    int flags;
    int used;
} vfs_file_t;

#define VFS_O_READ  0x1
#define VFS_O_WRITE 0x2
#define VFS_O_CREATE 0x4
#define VFS_O_TRUNC  0x8

void vfs_init(void);
vfs_node_t *vfs_root(void);

/* Path-based operations (absolute or relative to root for now). */
vfs_node_t *vfs_lookup(const char *path);
vfs_node_t *vfs_mkdir(const char *path);
vfs_node_t *vfs_create(const char *path);
int vfs_unlink(const char *path);

int vfs_read(vfs_node_t *node, size_t offset, void *buf, size_t len, size_t *out_read);
int vfs_write(vfs_node_t *node, size_t offset, const void *buf, size_t len, size_t *out_written);
int vfs_readdir(vfs_node_t *dir, size_t index, vfs_dirent_t *out);
int vfs_stat(const char *path, vfs_node_type_t *type, size_t *size);

/* FD-style convenience layer (kernel-global for now). */
int vfs_open(const char *path, int flags);
int vfs_close(int fd);
int vfs_fd_read(int fd, void *buf, size_t len, size_t *out_read);
int vfs_fd_write(int fd, const void *buf, size_t len, size_t *out_written);
int vfs_fd_seek(int fd, size_t offset);
int vfs_fd_stat(int fd, vfs_node_type_t *type, size_t *size);

void vfs_dump(void);

#endif /* MYOS_KERNEL_VFS_H */
