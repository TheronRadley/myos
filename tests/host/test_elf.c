#include "harness.h"
#include <kernel/printf.h>
#include <kernel/elf.h>
#include <stdlib.h>
#include <string.h>

void kprintf(const char *fmt, ...) { (void)fmt; }

static void wr16(uint8_t *p, uint16_t v){ p[0]=(uint8_t)v; p[1]=(uint8_t)(v>>8); }
static void wr32(uint8_t *p, uint32_t v){ p[0]=(uint8_t)v; p[1]=(uint8_t)(v>>8); p[2]=(uint8_t)(v>>16); p[3]=(uint8_t)(v>>24); }
static void wr64(uint8_t *p, uint64_t v){ wr32(p,(uint32_t)v); wr32(p+4,(uint32_t)(v>>32)); }

static size_t make_min_elf(uint8_t *buf, size_t buf_sz, uint64_t vaddr, uint64_t entry, const uint8_t *payload, size_t payload_sz) {
    memset(buf, 0, buf_sz);
    size_t eh_sz = sizeof(elf64_ehdr_t);
    size_t ph_sz = sizeof(elf64_phdr_t);
    size_t phoff = eh_sz;
    size_t data_off = eh_sz + ph_sz;
    if (data_off + payload_sz > buf_sz) return 0;

    uint8_t *eh = buf;
    eh[0]=0x7F; eh[1]='E'; eh[2]='L'; eh[3]='F';
    eh[4]=2; /* 64-bit */
    eh[5]=1; /* little endian */
    eh[6]=1; /* version */
    wr16(eh+16, ET_EXEC);
    wr16(eh+18, EM_X86_64);
    wr32(eh+20, 1);
    wr64(eh+24, entry);
    wr64(eh+32, phoff);
    wr64(eh+40, 0);
    wr32(eh+48, 0);
    wr16(eh+52, (uint16_t)eh_sz);
    wr16(eh+54, (uint16_t)ph_sz);
    wr16(eh+56, 1); /* phnum */
    wr16(eh+58, 0);
    wr16(eh+60, 0);
    wr16(eh+62, 0);

    uint8_t *ph = buf + phoff;
    wr32(ph+0, PT_LOAD);
    wr32(ph+4, PF_R | PF_W | PF_X);
    wr64(ph+8, data_off);
    wr64(ph+16, vaddr);
    wr64(ph+24, vaddr);
    wr64(ph+32, payload_sz);
    wr64(ph+40, payload_sz);
    wr64(ph+48, 0x1000);

    memcpy(buf + data_off, payload, payload_sz);
    return data_off + payload_sz;
}

TEST(test_elf_validate_ok) {
    uint8_t img[256];
    uint8_t payload[] = { 0xC3, 0x90, 0x90, 0x90 }; /* ret; nop; nop; nop */
    size_t sz = make_min_elf(img, sizeof(img), 0x400000, 0x400000, payload, sizeof(payload));
    ASSERT_TRUE(sz > 0);
    elf_info_t info;
    memset(&info, 0, sizeof(info));
    ASSERT_EQ_INT(elf_validate(img, sz, &info), 0);
    ASSERT_EQ_U64(info.entry, 0x400000);
    ASSERT_EQ_U64(info.phnum, 1);
    ASSERT_EQ_U64(info.type, ET_EXEC);
}

TEST(test_elf_validate_bad_magic) {
    uint8_t img[256];
    uint8_t payload[] = { 0xC3 };
    size_t sz = make_min_elf(img, sizeof(img), 0x400000, 0x400000, payload, sizeof(payload));
    img[0] = 0x00;
    elf_info_t info;
    ASSERT_TRUE(elf_validate(img, sz, &info) != 0);
}

TEST(test_elf_load_copies_payload) {
    uint8_t img[256];
    uint8_t payload[] = { 0x48, 0xC7, 0xC0, 0x2A, 0x00, 0x00, 0x00 }; /* mov rax, 42 */
    uint8_t dest[64];
    memset(dest, 0xCC, sizeof(dest));

    /* Set vaddr to the actual destination address so elf_load copies there. */
    uint64_t vaddr = (uint64_t)(uintptr_t)dest;
    size_t sz = make_min_elf(img, sizeof(img), vaddr, vaddr, payload, sizeof(payload));
    ASSERT_TRUE(sz > 0);

    int map_called = 0;
    /* map_cb just records that it was called; memory is already "mapped" (dest buffer). */
    /* We use a simple cb via global - but easier to pass a NULL cb and rely on direct copy. */
    (void)map_called;

    elf_info_t info;
    memset(&info, 0, sizeof(info));
    int r = elf_load(img, sz, NULL, NULL, &info);
    ASSERT_EQ_INT(r, 0);
    ASSERT_EQ_U64(info.entry, vaddr);
    ASSERT_TRUE(memcmp(dest, payload, sizeof(payload)) == 0);
    /* remaining bytes should be zeroed (memsz == filesz in this test) */
}

TEST(test_elf_load_bss_zero_fill) {
    /* Build an ELF where memsz > filesz. */
    uint8_t img[256];
    uint8_t payload[] = { 0xAA, 0xBB };
    uint8_t dest[64];
    memset(dest, 0xCC, sizeof(dest));
    uint64_t vaddr = (uint64_t)(uintptr_t)dest;
    size_t sz = make_min_elf(img, sizeof(img), vaddr, vaddr, payload, sizeof(payload));
    ASSERT_TRUE(sz > 0);

    /* Patch phdr memsz to be larger than filesz */
    uint8_t *ph = img + sizeof(elf64_ehdr_t);
    wr64(ph+40, 8); /* memsz = 8 */

    elf_info_t info;
    int r = elf_load(img, sz, NULL, NULL, &info);
    ASSERT_EQ_INT(r, 0);
    ASSERT_TRUE(dest[0] == 0xAA);
    ASSERT_TRUE(dest[1] == 0xBB);
    ASSERT_TRUE(dest[2] == 0x00);
    ASSERT_TRUE(dest[7] == 0x00);
    /* dest[8] should remain untouched (0xCC) */
    ASSERT_TRUE(dest[8] == 0xCC);
}

int main(void) {
    RUN(test_elf_validate_ok);
    RUN(test_elf_validate_bad_magic);
    RUN(test_elf_load_copies_payload);
    RUN(test_elf_load_bss_zero_fill);
    return test_summary("test_elf");
}
