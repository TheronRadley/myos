/*
 * kernel/core/vfs.c - minimal in-memory VFS (ramfs) groundwork
 *
 * Phase 6 groundwork: enough to mount a root ramfs, create/read/write files
 * and directories, and provide a small FD layer for later syscalls.
 * Not a full POSIX VFS (no permissions, no mount table, no symlinks).
 */

#include <kernel/vfs.h>
#include <kernel/heap.h>
#include <kernel/string.h>
#include <kernel/printf.h>

static vfs_node_t *g_root = NULL;
static vfs_file_t g_fds[VFS_MAX_FDS];

static vfs_node_t *node_alloc(const char *name, vfs_node_type_t type) {
    vfs_node_t *n = (vfs_node_t *)kzalloc(sizeof(vfs_node_t));
    if (!n) return NULL;
    n->type = type;
    n->refcount = 1; /* caller/owner ref; transferred to directory on dir_add */
    /* copy name */
    size_t i = 0;
    if (name) {
        while (name[i] && i + 1 < VFS_NAME_MAX) {
            n->name[i] = name[i];
            i++;
        }
    }
    n->name[i] = '\0';
    return n;
}

static void node_free(vfs_node_t *n) {
    if (!n) return;
    if (n->data) kfree(n->data);
    if (n->entries) kfree(n->entries);
    kfree(n);
}

static int dir_ensure_capacity(vfs_node_t *dir, size_t need) {
    if (dir->entry_cap >= need) return 0;
    size_t new_cap = dir->entry_cap ? dir->entry_cap * 2 : 8;
    while (new_cap < need) new_cap *= 2;
    vfs_dirent_t *ents = (vfs_dirent_t *)kmalloc(new_cap * sizeof(vfs_dirent_t));
    if (!ents) return -1;
    k_memset(ents, 0, new_cap * sizeof(vfs_dirent_t));
    if (dir->entries && dir->entry_count > 0) {
        k_memcpy(ents, dir->entries, dir->entry_count * sizeof(vfs_dirent_t));
    }
    if (dir->entries) kfree(dir->entries);
    dir->entries = ents;
    dir->entry_cap = new_cap;
    return 0;
}

static vfs_node_t *dir_find(vfs_node_t *dir, const char *name, size_t name_len) {
    if (!dir || dir->type != VFS_NODE_DIR) return NULL;
    for (size_t i = 0; i < dir->entry_count; i++) {
        const char *en = dir->entries[i].name;
        size_t el = k_strlen(en);
        if (el == name_len && k_strncmp(en, name, name_len) == 0) {
            return dir->entries[i].node;
        }
    }
    return NULL;
}

static int dir_add(vfs_node_t *dir, const char *name, vfs_node_t *child) {
    if (!dir || dir->type != VFS_NODE_DIR || !child) return -1;
    size_t nlen = k_strlen(name);
    if (nlen == 0 || nlen >= VFS_NAME_MAX) return -1;
    if (dir_find(dir, name, nlen)) return -2; /* exists */

    if (dir_ensure_capacity(dir, dir->entry_count + 1) != 0) return -3;
    vfs_dirent_t *e = &dir->entries[dir->entry_count++];
    k_memset(e, 0, sizeof(*e));
    for (size_t i = 0; i < nlen && i + 1 < VFS_NAME_MAX; i++) e->name[i] = name[i];
    e->name[nlen] = '\0';
    e->type = child->type;
    e->node = child;
    child->parent = dir;
    /* Directory takes ownership of the caller's reference (refcount stays as-is). */
    return 0;
}

static int is_sep(char c) { return c == '/'; }

static const char *skip_seps(const char *p) {
    while (p && *p && is_sep(*p)) p++;
    return p;
}

static size_t next_component(const char *p, const char **out_next) {
    size_t len = 0;
    while (p[len] && !is_sep(p[len])) len++;
    *out_next = skip_seps(p + len);
    return len;
}

vfs_node_t *vfs_root(void) { return g_root; }

void vfs_init(void) {
    for (int i = 0; i < VFS_MAX_FDS; i++) {
        g_fds[i].used = 0;
        g_fds[i].node = NULL;
        g_fds[i].offset = 0;
        g_fds[i].flags = 0;
    }
    g_root = node_alloc("/", VFS_NODE_DIR);
    if (!g_root) {
        kprintf("[vfs] ERROR: failed to allocate root\n");
        return;
    }
    g_root->name[0] = '/';
    g_root->name[1] = '\0';
    kprintf("[vfs] initialized ramfs root\n");
}

static vfs_node_t *lookup_parent(const char *path, const char **out_name, size_t *out_name_len) {
    if (!path || !g_root) return NULL;
    const char *p = skip_seps(path);
    if (!p || *p == '\0') return NULL;

    vfs_node_t *cur = g_root;
    for (;;) {
        const char *next = NULL;
        size_t len = next_component(p, &next);
        if (len == 0) return NULL;
        if (*next == '\0') {
            /* p[len] is the final component */
            *out_name = p;
            *out_name_len = len;
            return cur;
        }
        /* intermediate component */
        vfs_node_t *child = dir_find(cur, p, len);
        if (!child || child->type != VFS_NODE_DIR) return NULL;
        cur = child;
        p = next;
    }
}

vfs_node_t *vfs_lookup(const char *path) {
    if (!path || !g_root) return NULL;
    const char *p = skip_seps(path);
    if (!p || *p == '\0') return g_root;

    vfs_node_t *cur = g_root;
    while (*p) {
        const char *next = NULL;
        size_t len = next_component(p, &next);
        if (len == 0) break;
        if (len == 1 && p[0] == '.') {
            /* no-op */
        } else if (len == 2 && p[0] == '.' && p[1] == '.') {
            if (cur->parent) cur = cur->parent;
        } else {
            vfs_node_t *child = dir_find(cur, p, len);
            if (!child) return NULL;
            cur = child;
        }
        p = next;
    }
    return cur;
}

vfs_node_t *vfs_mkdir(const char *path) {
    if (!path || !g_root) return NULL;
    /* Create intermediate directories (mkdir -p behavior). */
    const char *p = skip_seps(path);
    if (!p || *p == '\0') return g_root;
    vfs_node_t *cur = g_root;
    while (*p) {
        const char *next = NULL;
        size_t len = next_component(p, &next);
        if (len == 0) break;
        if (len >= VFS_NAME_MAX) return NULL;

        char name[VFS_NAME_MAX];
        k_memset(name, 0, sizeof(name));
        for (size_t i = 0; i < len; i++) name[i] = p[i];
        name[len] = '\0';

        vfs_node_t *child = dir_find(cur, name, len);
        if (!child) {
            child = node_alloc(name, VFS_NODE_DIR);
            if (!child) return NULL;
            if (dir_add(cur, name, child) != 0) {
                node_free(child);
                return NULL;
            }
        } else if (child->type != VFS_NODE_DIR) {
            return NULL;
        }
        cur = child;
        p = next;
    }
    return cur;
}

vfs_node_t *vfs_create(const char *path) {
    if (!path || !g_root) return NULL;
    const char *name = NULL;
    size_t name_len = 0;
    vfs_node_t *parent = lookup_parent(path, &name, &name_len);
    if (!parent || parent->type != VFS_NODE_DIR) return NULL;
    if (name_len == 0 || name_len >= VFS_NAME_MAX) return NULL;

    vfs_node_t *existing = dir_find(parent, name, name_len);
    if (existing) {
        if (existing->type == VFS_NODE_FILE) return existing;
        return NULL;
    }

    char nbuf[VFS_NAME_MAX];
    k_memset(nbuf, 0, sizeof(nbuf));
    for (size_t i = 0; i < name_len; i++) nbuf[i] = name[i];
    nbuf[name_len] = '\0';

    vfs_node_t *node = node_alloc(nbuf, VFS_NODE_FILE);
    if (!node) return NULL;
    if (dir_add(parent, nbuf, node) != 0) {
        node_free(node);
        return NULL;
    }
    /* dir owns the node ref; return borrowed pointer */
    return node;
}

int vfs_read(vfs_node_t *node, size_t offset, void *buf, size_t len, size_t *out_read) {
    if (out_read) *out_read = 0;
    if (!node || node->type != VFS_NODE_FILE || !buf) return -1;
    if (offset >= node->size) return 0;
    size_t avail = node->size - offset;
    size_t n = (len < avail) ? len : avail;
    k_memcpy(buf, node->data + offset, n);
    if (out_read) *out_read = n;
    return 0;
}

int vfs_write(vfs_node_t *node, size_t offset, const void *buf, size_t len, size_t *out_written) {
    if (out_written) *out_written = 0;
    if (!node || node->type != VFS_NODE_FILE || (!buf && len > 0)) return -1;
    size_t end = offset + len;
    if (end < offset) return -1; /* overflow */

    if (end > node->capacity) {
        size_t new_cap = node->capacity ? node->capacity * 2 : 64;
        while (new_cap < end) new_cap *= 2;
        uint8_t *ndata = (uint8_t *)kmalloc(new_cap);
        if (!ndata) return -2;
        k_memset(ndata, 0, new_cap);
        if (node->data && node->size > 0) {
            k_memcpy(ndata, node->data, node->size);
        }
        if (node->data) kfree(node->data);
        node->data = ndata;
        node->capacity = new_cap;
    }

    if (len > 0) {
        k_memcpy(node->data + offset, buf, len);
    }
    if (end > node->size) node->size = end;
    if (out_written) *out_written = len;
    return 0;
}

int vfs_readdir(vfs_node_t *dir, size_t index, vfs_dirent_t *out) {
    if (!dir || dir->type != VFS_NODE_DIR || !out) return -1;
    if (index >= dir->entry_count) return -2;
    *out = dir->entries[index];
    return 0;
}

int vfs_stat(const char *path, vfs_node_type_t *type, size_t *size) {
    vfs_node_t *n = vfs_lookup(path);
    if (!n) return -1;
    if (type) *type = n->type;
    if (size) *size = n->size;
    return 0;
}

int vfs_unlink(const char *path) {
    const char *name = NULL;
    size_t name_len = 0;
    vfs_node_t *parent = lookup_parent(path, &name, &name_len);
    if (!parent || parent->type != VFS_NODE_DIR) return -1;

    for (size_t i = 0; i < parent->entry_count; i++) {
        const char *en = parent->entries[i].name;
        size_t el = k_strlen(en);
        if (el == name_len && k_strncmp(en, name, name_len) == 0) {
            vfs_node_t *n = parent->entries[i].node;
            /* Only support unlinking empty dirs / files for now. */
            if (n->type == VFS_NODE_DIR && n->entry_count > 0) return -2;
            /* remove entry by swap-with-last */
            parent->entries[i] = parent->entries[parent->entry_count - 1];
            parent->entry_count--;
            /* drop parent ref */
            if (n->refcount > 0) n->refcount--;
            if (n->refcount == 0) {
                node_free(n);
            }
            return 0;
        }
    }
    return -3;
}

/* FD layer */

static int fd_alloc(void) {
    for (int i = 0; i < VFS_MAX_FDS; i++) {
        if (!g_fds[i].used) return i;
    }
    return -1;
}

int vfs_open(const char *path, int flags) {
    vfs_node_t *n = vfs_lookup(path);
    if (!n) {
        if (flags & VFS_O_CREATE) {
            n = vfs_create(path);
        }
        if (!n) return -1;
    }
    if (n->type == VFS_NODE_DIR) return -2;

    if ((flags & VFS_O_TRUNC) && (flags & VFS_O_WRITE)) {
        if (n->data) {
            k_memset(n->data, 0, n->capacity);
        }
        n->size = 0;
    }

    int fd = fd_alloc();
    if (fd < 0) return -3;
    g_fds[fd].used = 1;
    g_fds[fd].node = n;
    g_fds[fd].offset = 0;
    g_fds[fd].flags = flags;
    n->refcount++;
    return fd;
}

int vfs_close(int fd) {
    if (fd < 0 || fd >= VFS_MAX_FDS || !g_fds[fd].used) return -1;
    vfs_node_t *n = g_fds[fd].node;
    g_fds[fd].used = 0;
    g_fds[fd].node = NULL;
    g_fds[fd].offset = 0;
    g_fds[fd].flags = 0;
    if (n && n->refcount > 0) {
        n->refcount--;
        /* Node may still be referenced by directory entry; only free if unlinked and refcount==0 */
        if (n->refcount == 0) node_free(n);
    }
    return 0;
}

int vfs_fd_read(int fd, void *buf, size_t len, size_t *out_read) {
    if (fd < 0 || fd >= VFS_MAX_FDS || !g_fds[fd].used) return -1;
    vfs_file_t *f = &g_fds[fd];
    if (!(f->flags & VFS_O_READ)) return -2;
    size_t nread = 0;
    int r = vfs_read(f->node, f->offset, buf, len, &nread);
    if (r == 0) f->offset += nread;
    if (out_read) *out_read = nread;
    return r;
}

int vfs_fd_write(int fd, const void *buf, size_t len, size_t *out_written) {
    if (fd < 0 || fd >= VFS_MAX_FDS || !g_fds[fd].used) return -1;
    vfs_file_t *f = &g_fds[fd];
    if (!(f->flags & VFS_O_WRITE)) return -2;
    size_t nw = 0;
    int r = vfs_write(f->node, f->offset, buf, len, &nw);
    if (r == 0) f->offset += nw;
    if (out_written) *out_written = nw;
    return r;
}

int vfs_fd_seek(int fd, size_t offset) {
    if (fd < 0 || fd >= VFS_MAX_FDS || !g_fds[fd].used) return -1;
    g_fds[fd].offset = offset;
    return 0;
}

int vfs_fd_stat(int fd, vfs_node_type_t *type, size_t *size) {
    if (fd < 0 || fd >= VFS_MAX_FDS || !g_fds[fd].used) return -1;
    if (type) *type = g_fds[fd].node->type;
    if (size) *size = g_fds[fd].node->size;
    return 0;
}

static void dump_node(vfs_node_t *node, int depth) {
    if (!node) return;
    for (int i = 0; i < depth; i++) kprintf("  ");
    if (node->type == VFS_NODE_DIR) {
        kprintf("%s/\n", node->name);
        for (size_t i = 0; i < node->entry_count; i++) {
            dump_node(node->entries[i].node, depth + 1);
        }
    } else {
        kprintf("%s (%lu bytes)\n", node->name, (unsigned long)node->size);
    }
}

void vfs_dump(void) {
    if (!g_root) {
        kprintf("[vfs] not initialized\n");
        return;
    }
    kprintf("[vfs] ramfs tree:\n");
    dump_node(g_root, 0);
}
