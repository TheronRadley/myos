#include "harness.h"
#include <kernel/acpi.h>
#include <kernel/string.h>

/* Stubs for printf.c */
void serial_putc(uint16_t port, char c) { (void)port; (void)c; }
void console_putc(char c) { (void)c; }

static void write_u16(uint8_t *p, uint16_t v) { k_memcpy(p, &v, 2); }
static void write_u32(uint8_t *p, uint32_t v) { k_memcpy(p, &v, 4); }
static void write_u64(uint8_t *p, uint64_t v) { k_memcpy(p, &v, 8); }

static size_t build_fake_hpet(uint8_t *buf, size_t cap) {
    k_memset(buf, 0, cap);
    k_memcpy(buf + 0, "HPET", 4);
    /* length filled later */
    buf[8] = 1; /* revision */

    /* Event Timer Block ID at 36:
     * rev=0x01, comparators=3 (bits 8..12 => 3<<8), 64-bit (bit 13), legacy (bit 15), vendor 0x8086 */
    uint32_t etb_id = 0x01u | (3u << 8) | (1u << 13) | (1u << 15) | (0x8086u << 16);
    write_u32(buf + 36, etb_id);

    /* GAS at 40: system memory (0), bit_width 64, bit_offset 0, access_size 0 */
    buf[40] = 0;  /* address space: system memory */
    buf[41] = 64; /* bit width */
    buf[42] = 0;  /* bit offset */
    buf[43] = 0;  /* access size */
    write_u64(buf + 44, 0xFED00000ULL); /* base address */

    buf[52] = 0; /* hpet number */
    write_u16(buf + 53, 0x0080u); /* minimum tick */
    buf[55] = 1; /* page protection */

    size_t len = 56;
    write_u32(buf + 4, (uint32_t)len);
    return len;
}

static size_t build_fake_mcfg(uint8_t *buf, size_t cap, int entries) {
    k_memset(buf, 0, cap);
    k_memcpy(buf + 0, "MCFG", 4);
    buf[8] = 1;

    /* reserved at 36..43 (already zero) */
    size_t off = 44;
    for (int i = 0; i < entries; i++) {
        write_u64(buf + off + 0, (uint64_t)0xB0000000UL + (uint64_t)(unsigned)i * (uint64_t)0x10000000UL);
        write_u16(buf + off + 8, (uint16_t)i); /* segment */
        buf[off + 10] = 0;   /* start bus */
        buf[off + 11] = (uint8_t)(0xFF - i); /* end bus */
        write_u32(buf + off + 12, 0); /* reserved */
        off += 16;
    }
    write_u32(buf + 4, (uint32_t)off);
    return off;
}

TEST(test_hpet_parse_basic) {
    uint8_t buf[128];
    build_fake_hpet(buf, sizeof(buf));

    struct acpi_hpet_info info;
    int rc = acpi_parse_hpet((const struct acpi_sdt_header *)buf, &info);
    ASSERT_EQ_INT(rc, 0);
    ASSERT_TRUE(info.valid == 1);
    ASSERT_EQ_U64(info.hardware_rev_id, 0x01);
    ASSERT_EQ_U64(info.comparator_count, 3);
    ASSERT_EQ_U64(info.counter_size_64, 1);
    ASSERT_EQ_U64(info.legacy_replacement, 1);
    ASSERT_EQ_U64(info.pci_vendor_id, 0x8086);
    ASSERT_EQ_U64(info.base_address, 0xFED00000ULL);
    ASSERT_EQ_U64(info.hpet_number, 0);
    ASSERT_EQ_U64(info.minimum_tick, 0x0080);
    ASSERT_EQ_U64(info.page_protection, 1);
}

TEST(test_hpet_rejects_bad_sig) {
    uint8_t buf[128];
    build_fake_hpet(buf, sizeof(buf));
    buf[0] = 'X';
    struct acpi_hpet_info info;
    ASSERT_EQ_INT(acpi_parse_hpet((const struct acpi_sdt_header *)buf, &info), -1);
}

TEST(test_hpet_rejects_small) {
    uint8_t buf[128];
    build_fake_hpet(buf, sizeof(buf));
    write_u32(buf + 4, 40); /* too small */
    struct acpi_hpet_info info;
    ASSERT_EQ_INT(acpi_parse_hpet((const struct acpi_sdt_header *)buf, &info), -1);
}

TEST(test_hpet_rejects_non_memory_space) {
    uint8_t buf[128];
    build_fake_hpet(buf, sizeof(buf));
    buf[40] = 1; /* I/O space, not system memory */
    struct acpi_hpet_info info;
    ASSERT_EQ_INT(acpi_parse_hpet((const struct acpi_sdt_header *)buf, &info), -1);
}

TEST(test_mcfg_parse_basic) {
    uint8_t buf[256];
    build_fake_mcfg(buf, sizeof(buf), 2);

    struct acpi_mcfg_info info;
    int rc = acpi_parse_mcfg((const struct acpi_sdt_header *)buf, &info);
    ASSERT_EQ_INT(rc, 0);
    ASSERT_EQ_U64((uint64_t)info.entry_count, 2);
    ASSERT_TRUE(info.entries[0].valid == 1);
    ASSERT_EQ_U64(info.entries[0].base_address, 0xB0000000ULL);
    ASSERT_EQ_U64(info.entries[0].segment, 0);
    ASSERT_EQ_U64(info.entries[0].start_bus, 0);
    ASSERT_EQ_U64(info.entries[0].end_bus, 0xFF);

    ASSERT_TRUE(info.entries[1].valid == 1);
    ASSERT_EQ_U64(info.entries[1].base_address, 0xC0000000ULL);
    ASSERT_EQ_U64(info.entries[1].segment, 1);
    ASSERT_EQ_U64(info.entries[1].end_bus, 0xFE);
}

TEST(test_mcfg_rejects_bad_sig) {
    uint8_t buf[128];
    build_fake_mcfg(buf, sizeof(buf), 1);
    buf[0] = 'X';
    struct acpi_mcfg_info info;
    ASSERT_EQ_INT(acpi_parse_mcfg((const struct acpi_sdt_header *)buf, &info), -1);
}

TEST(test_mcfg_rejects_no_entries) {
    uint8_t buf[128];
    build_fake_mcfg(buf, sizeof(buf), 0);
    struct acpi_mcfg_info info;
    ASSERT_EQ_INT(acpi_parse_mcfg((const struct acpi_sdt_header *)buf, &info), -1);
}

static size_t build_fake_fadt(uint8_t *buf, size_t cap) {
    k_memset(buf, 0, cap);
    k_memcpy(buf + 0, "FACP", 4);
    buf[8] = 6; /* revision */

    write_u32(buf + 40, 0x12345000u); /* DSDT (32-bit) */
    write_u16(buf + 46, 9);           /* SCI_INT */
    write_u32(buf + 48, 0xB2u);       /* SMI_CMD */
    buf[52] = 0xA0; /* ACPI_ENABLE */
    buf[53] = 0xA1; /* ACPI_DISABLE */
    write_u32(buf + 64, 0x0604u);     /* PM1a_CNT_BLK */
    write_u32(buf + 68, 0x0000u);     /* PM1b_CNT_BLK */
    write_u32(buf + 76, 0x0608u);     /* PM_TMR_BLK */
    buf[91] = 4;                      /* PM_TMR_LEN */
    buf[108] = 50;                    /* CENTURY CMOS reg */
    write_u16(buf + 109, 0x0003u);    /* IAPC_BOOT_ARCH: legacy + 8042 */
    write_u32(buf + 112, (1u << 10) | (1u << 8)); /* Flags: RESET_REG_SUP | TMR_VAL_EXT */

    /* RESET_REG GAS at 116: system I/O space, addr 0xCF9 */
    buf[116] = 1;  /* address_space_id = system I/O */
    buf[117] = 8;  /* bit width */
    buf[118] = 0;  /* bit offset */
    buf[119] = 0;  /* access size */
    write_u64(buf + 120, 0xCF9u);
    buf[128] = 0x06; /* RESET_VALUE */

    /* X_DSDT at 140 */
    write_u64(buf + 140, 0x0000000087654000ULL);

    size_t len = 244; /* typical ACPI 2+ FADT size */
    write_u32(buf + 4, (uint32_t)len);
    return len;
}

TEST(test_fadt_parse_basic) {
    uint8_t buf[256];
    build_fake_fadt(buf, sizeof(buf));

    struct acpi_fadt_info info;
    int rc = acpi_parse_fadt((const struct acpi_sdt_header *)buf, &info);
    ASSERT_EQ_INT(rc, 0);
    ASSERT_TRUE(info.valid == 1);
    ASSERT_EQ_U64(info.sci_int, 9);
    ASSERT_EQ_U64(info.smi_cmd, 0xB2);
    ASSERT_EQ_U64(info.acpi_enable, 0xA0);
    ASSERT_EQ_U64(info.acpi_disable, 0xA1);
    ASSERT_EQ_U64(info.pm1a_cnt_blk, 0x0604);
    ASSERT_EQ_U64(info.pm1b_cnt_blk, 0x0000);
    ASSERT_EQ_U64(info.pm_tmr_blk, 0x0608);
    ASSERT_EQ_U64(info.pm_tmr_len, 4);
    ASSERT_EQ_U64(info.century, 50);
    ASSERT_EQ_U64(info.iapc_boot_arch, 0x0003);
    ASSERT_EQ_U64(info.flags & ACPI_FADT_RESET_REG_SUP, ACPI_FADT_RESET_REG_SUP);
    ASSERT_EQ_U64(info.flags & ACPI_FADT_TMR_VAL_EXT, ACPI_FADT_TMR_VAL_EXT);
    ASSERT_EQ_U64(info.reset_reg.address_space_id, 1);
    ASSERT_EQ_U64(info.reset_reg.address, 0xCF9);
    ASSERT_EQ_U64(info.reset_value, 0x06);
    ASSERT_EQ_U64(info.dsdt_address, 0x0000000087654000ULL);
}

TEST(test_fadt_parse_uses_dsdt32_when_no_x_dsdt) {
    uint8_t buf[256];
    build_fake_fadt(buf, sizeof(buf));
    /* zero X_DSDT */
    write_u64(buf + 140, 0);
    struct acpi_fadt_info info;
    ASSERT_EQ_INT(acpi_parse_fadt((const struct acpi_sdt_header *)buf, &info), 0);
    ASSERT_EQ_U64(info.dsdt_address, 0x12345000u);
}

TEST(test_fadt_rejects_bad_sig) {
    uint8_t buf[256];
    build_fake_fadt(buf, sizeof(buf));
    buf[0] = 'X';
    struct acpi_fadt_info info;
    ASSERT_EQ_INT(acpi_parse_fadt((const struct acpi_sdt_header *)buf, &info), -1);
}

TEST(test_fadt_rejects_small) {
    uint8_t buf[256];
    build_fake_fadt(buf, sizeof(buf));
    write_u32(buf + 4, 80); /* too small */
    struct acpi_fadt_info info;
    ASSERT_EQ_INT(acpi_parse_fadt((const struct acpi_sdt_header *)buf, &info), -1);
}

int main(void) {
    RUN(test_hpet_parse_basic);
    RUN(test_hpet_rejects_bad_sig);
    RUN(test_hpet_rejects_small);
    RUN(test_hpet_rejects_non_memory_space);
    RUN(test_mcfg_parse_basic);
    RUN(test_mcfg_rejects_bad_sig);
    RUN(test_mcfg_rejects_no_entries);
    RUN(test_fadt_parse_basic);
    RUN(test_fadt_parse_uses_dsdt32_when_no_x_dsdt);
    RUN(test_fadt_rejects_bad_sig);
    RUN(test_fadt_rejects_small);
    return test_summary("test_acpi_tables");
}
