/*
 * kernel/core/elf.c - minimal ELF64 parser/loader groundwork
 */

#include <kernel/elf.h>
#include <kernel/string.h>
#include <kernel/printf.h>

static int elf_check_header(const elf64_ehdr_t *eh, size_t len) {
    if (len < sizeof(elf64_ehdr_t)) return -1;
    if (eh->e_ident[0] != ELF_MAGIC0 || eh->e_ident[1] != ELF_MAGIC1 ||
        eh->e_ident[2] != ELF_MAGIC2 || eh->e_ident[3] != ELF_MAGIC3) return -2;
    if (eh->e_ident[4] != ELFCLASS64) return -3;
    if (eh->e_ident[5] != ELFDATA2LSB) return -4;
    if (eh->e_ident[6] != EV_CURRENT) return -5;
    if (eh->e_machine != EM_X86_64) return -6;
    if (eh->e_type != ET_EXEC && eh->e_type != ET_DYN) return -7;
    if (eh->e_ehsize < sizeof(elf64_ehdr_t)) return -8;
    if (eh->e_phentsize < sizeof(elf64_phdr_t)) return -9;
    if (eh->e_phnum == 0) return -10;
    uint64_t ph_end = eh->e_phoff + (uint64_t)eh->e_phnum * (uint64_t)eh->e_phentsize;
    if (ph_end > len) return -11;
    return 0;
}

int elf_validate(const void *buf, size_t len, elf_info_t *out) {
    if (!buf) return -1;
    const elf64_ehdr_t *eh = (const elf64_ehdr_t *)buf;
    int r = elf_check_header(eh, len);
    if (r != 0) return r;
    if (out) {
        out->entry = eh->e_entry;
        out->phnum = eh->e_phnum;
        out->type = eh->e_type;
    }
    return 0;
}

const elf64_phdr_t *elf_phdr(const void *buf, size_t len, uint16_t index) {
    const elf64_ehdr_t *eh = (const elf64_ehdr_t *)buf;
    if (elf_check_header(eh, len) != 0) return NULL;
    if (index >= eh->e_phnum) return NULL;
    const uint8_t *p = (const uint8_t *)buf + eh->e_phoff + (size_t)index * eh->e_phentsize;
    return (const elf64_phdr_t *)p;
}

int elf_load(const void *buf, size_t len, elf_map_cb map_cb, void *ctx, elf_info_t *out) {
    const elf64_ehdr_t *eh = (const elf64_ehdr_t *)buf;
    int r = elf_check_header(eh, len);
    if (r != 0) return r;

    for (uint16_t i = 0; i < eh->e_phnum; i++) {
        const elf64_phdr_t *ph = elf_phdr(buf, len, i);
        if (!ph) return -20;
        if (ph->p_type != PT_LOAD) continue;
        if (ph->p_memsz < ph->p_filesz) return -21;
        if (ph->p_offset + ph->p_filesz > len) return -22;
        if (ph->p_memsz == 0) continue;

        if (map_cb) {
            r = map_cb(ph->p_vaddr, ph->p_memsz, ph->p_flags, ctx);
            if (r != 0) return -23;
        }

        /* Copy segment bytes. For userland this will be into a mapped address space;
         * for now this assumes destination virtual addresses are directly accessible. */
        uint8_t *dst = (uint8_t *)(uintptr_t)ph->p_vaddr;
        const uint8_t *src = (const uint8_t *)buf + ph->p_offset;
        k_memcpy(dst, src, (size_t)ph->p_filesz);
        if (ph->p_memsz > ph->p_filesz) {
            k_memset(dst + ph->p_filesz, 0, (size_t)(ph->p_memsz - ph->p_filesz));
        }
    }

    if (out) {
        out->entry = eh->e_entry;
        out->phnum = eh->e_phnum;
        out->type = eh->e_type;
    }
    return 0;
}
