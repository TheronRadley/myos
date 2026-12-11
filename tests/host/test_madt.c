#include "harness.h"
#include <kernel/acpi.h>
#include <kernel/string.h>

/* Stubs for printf.c */
void serial_putc(uint16_t port, char c) { (void)port; (void)c; }
void console_putc(char c) { (void)c; }

static void write_u16(uint8_t *p, uint16_t v) { k_memcpy(p, &v, 2); }
static void write_u32(uint8_t *p, uint32_t v) { k_memcpy(p, &v, 4); }

static size_t build_fake_madt(uint8_t *buf, size_t cap) {
    k_memset(buf, 0, cap);
    /* SDT header (36 bytes) */
    k_memcpy(buf + 0, "APIC", 4);
    /* length filled later */
    buf[8] = 1; /* revision */
    k_memcpy(buf + 10, "TEST  ", 6); /* OEMID */

    /* MADT body */
    write_u32(buf + 36, 0xFEE00000u); /* local APIC addr */
    write_u32(buf + 40, 1u);          /* flags: PCAT compat dual PIC */

    size_t off = 44;

    /* Type 0: Processor Local APIC, length 8 */
    buf[off + 0] = 0; buf[off + 1] = 8;
    buf[off + 2] = 0; /* processor id */
    buf[off + 3] = 0; /* apic id */
    write_u32(buf + off + 4, 1u); /* enabled */
    off += 8;

    /* Type 1: I/O APIC, length 12 */
    buf[off + 0] = 1; buf[off + 1] = 12;
    buf[off + 2] = 2; /* ioapic id */
    buf[off + 3] = 0;
    write_u32(buf + off + 4, 0xFEC00000u); /* address */
    write_u32(buf + off + 8, 0u);          /* gsi base */
    off += 12;

    /* Type 2: Interrupt Source Override, length 10 (IRQ0 -> GSI2, flags 0) */
    buf[off + 0] = 2; buf[off + 1] = 10;
    buf[off + 2] = 0; /* bus = ISA */
    buf[off + 3] = 0; /* source IRQ0 */
    write_u32(buf + off + 4, 2u); /* GSI 2 */
    write_u16(buf + off + 8, 0u); /* flags: conforming */
    off += 10;

    /* Type 2: ISO IRQ9 -> GSI9 active low level (flags 0x000F) */
    buf[off + 0] = 2; buf[off + 1] = 10;
    buf[off + 2] = 0; /* bus */
    buf[off + 3] = 9; /* source IRQ9 */
    write_u32(buf + off + 4, 9u); /* GSI 9 */
    write_u16(buf + off + 8, 0x000Fu); /* active low, level */
    off += 10;

    write_u32(buf + 4, (uint32_t)off); /* total length */
    return off;
}

TEST(test_madt_parse_basic) {
    uint8_t buf[256];
    build_fake_madt(buf, sizeof(buf));

    struct madt_info info;
    int rc = madt_parse((const struct acpi_sdt_header *)buf, &info);
    ASSERT_EQ_INT(rc, 0);
    ASSERT_EQ_U64((uint64_t)info.lapic_address, 0xFEE00000u);
    ASSERT_EQ_U64((uint64_t)info.flags, 1u);
    ASSERT_EQ_U64((uint64_t)info.lapic_count, 1);
    ASSERT_EQ_U64((uint64_t)info.ioapic_count, 1);
    ASSERT_EQ_U64((uint64_t)info.iso_count, 2);

    ASSERT_EQ_U64(info.lapics[0].apic_id, 0);
    ASSERT_TRUE(info.lapics[0].valid == 1);

    ASSERT_EQ_U64(info.ioapics[0].id, 2);
    ASSERT_EQ_U64((uint64_t)info.ioapics[0].address, 0xFEC00000u);
    ASSERT_EQ_U64((uint64_t)info.ioapics[0].gsi_base, 0);

    ASSERT_EQ_U64(info.isos[0].irq_source, 0);
    ASSERT_EQ_U64((uint64_t)info.isos[0].gsi, 2);
}

TEST(test_madt_irq_to_gsi) {
    uint8_t buf[256];
    build_fake_madt(buf, sizeof(buf));
    struct madt_info info;
    ASSERT_EQ_INT(madt_parse((const struct acpi_sdt_header *)buf, &info), 0);

    uint16_t flags = 0xFFFF;
    uint32_t gsi = madt_irq_to_gsi(&info, 0, &flags);
    ASSERT_EQ_U64((uint64_t)gsi, 2); /* overridden */
    ASSERT_EQ_U64((uint64_t)flags, 0);

    flags = 0xFFFF;
    gsi = madt_irq_to_gsi(&info, 1, &flags);
    ASSERT_EQ_U64((uint64_t)gsi, 1); /* identity */
    ASSERT_EQ_U64((uint64_t)flags, 0);

    flags = 0;
    gsi = madt_irq_to_gsi(&info, 9, &flags);
    ASSERT_EQ_U64((uint64_t)gsi, 9);
    ASSERT_EQ_U64((uint64_t)flags, 0x000Fu);
}

TEST(test_madt_parse_rejects_bad_sig) {
    uint8_t buf[64];
    k_memset(buf, 0, sizeof(buf));
    k_memcpy(buf, "XXXX", 4);
    write_u32(buf + 4, 44);
    struct madt_info info;
    ASSERT_EQ_INT(madt_parse((const struct acpi_sdt_header *)buf, &info), -1);
}

int main(void) {
    RUN(test_madt_parse_basic);
    RUN(test_madt_irq_to_gsi);
    RUN(test_madt_parse_rejects_bad_sig);
    return test_summary("test_madt");
}
