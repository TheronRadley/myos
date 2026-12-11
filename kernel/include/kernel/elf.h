/*
 * kernel/elf.h - minimal ELF64 loader groundwork (Phase 7)
 *
 * Read/validate ELF64 executables and load PT_LOAD segments.
 * This is groundwork for userland loading; no user-mode execution yet.
 */

#ifndef MYOS_KERNEL_ELF_H
#define MYOS_KERNEL_ELF_H

#include <kernel/types.h>

#define ELF_MAGIC0 0x7F
#define ELF_MAGIC1 'E'
#define ELF_MAGIC2 'L'
#define ELF_MAGIC3 'F'

#define ELFCLASS64 2
#define ELFDATA2LSB 1
#define EV_CURRENT 1

#define ET_EXEC 2
#define ET_DYN  3
#define EM_X86_64 62

#define PT_NULL 0
#define PT_LOAD 1

#define PF_X 1
#define PF_W 2
#define PF_R 4

typedef struct {
    uint8_t  e_ident[16];
    uint16_t e_type;
    uint16_t e_machine;
    uint32_t e_version;
    uint64_t e_entry;
    uint64_t e_phoff;
    uint64_t e_shoff;
    uint32_t e_flags;
    uint16_t e_ehsize;
    uint16_t e_phentsize;
    uint16_t e_phnum;
    uint16_t e_shentsize;
    uint16_t e_shnum;
    uint16_t e_shstrndx;
} __attribute__((packed)) elf64_ehdr_t;

typedef struct {
    uint32_t p_type;
    uint32_t p_flags;
    uint64_t p_offset;
    uint64_t p_vaddr;
    uint64_t p_paddr;
    uint64_t p_filesz;
    uint64_t p_memsz;
    uint64_t p_align;
} __attribute__((packed)) elf64_phdr_t;

typedef struct {
    uint64_t entry;
    uint16_t phnum;
    uint16_t type;
} elf_info_t;

int elf_validate(const void *buf, size_t len, elf_info_t *out);
const elf64_phdr_t *elf_phdr(const void *buf, size_t len, uint16_t index);

/* Load PT_LOAD segments into memory using a caller-provided map callback.
 * map_cb(virt, memsz, flags, ctx) must ensure [virt, virt+memsz) is writable.
 * Returns 0 on success. */
typedef int (*elf_map_cb)(uint64_t virt, uint64_t memsz, uint32_t flags, void *ctx);
int elf_load(const void *buf, size_t len, elf_map_cb map_cb, void *ctx, elf_info_t *out);

#endif /* MYOS_KERNEL_ELF_H */
