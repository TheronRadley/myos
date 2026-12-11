/*
 * kernel/arch/x86_64/rtc.c - CMOS RTC driver
 */

#include <kernel/rtc.h>
#include <kernel/io.h>
#include <kernel/printf.h>

#define CMOS_ADDR 0x70
#define CMOS_DATA 0x71

static inline uint8_t cmos_read(uint8_t reg) {
    outb(CMOS_ADDR, reg);
    return inb(CMOS_DATA);
}

static inline int rtc_updating(void) {
    outb(CMOS_ADDR, 0x0A);
    return (inb(CMOS_DATA) & 0x80) != 0;
}

static inline uint8_t bcd_to_bin(uint8_t val) {
    return (uint8_t)((val & 0x0F) + ((val / 16) * 10));
}

int rtc_read(struct rtc_time *out) {
    if (!out) return -1;

    /* Wait until update is not in progress. */
    for (int i = 0; i < 100000; i++) {
        if (!rtc_updating()) break;
    }

    uint8_t sec = cmos_read(0x00);
    uint8_t min = cmos_read(0x02);
    uint8_t hour = cmos_read(0x04);
    uint8_t day = cmos_read(0x07);
    uint8_t month = cmos_read(0x08);
    uint8_t year = cmos_read(0x09);
    uint8_t reg_b = cmos_read(0x0B);

    /* Read twice and compare to avoid reading during update. */
    uint8_t sec2, min2, hour2, day2, month2, year2;
    for (int tries = 0; tries < 10; tries++) {
        while (rtc_updating()) { /* spin */ }
        sec2 = cmos_read(0x00);
        min2 = cmos_read(0x02);
        hour2 = cmos_read(0x04);
        day2 = cmos_read(0x07);
        month2 = cmos_read(0x08);
        year2 = cmos_read(0x09);
        if (sec == sec2 && min == min2 && hour == hour2 && day == day2 &&
            month == month2 && year == year2) {
            break;
        }
        sec = sec2; min = min2; hour = hour2; day = day2; month = month2; year = year2;
    }

    int bcd = (reg_b & 0x04) == 0;
    int hour_12 = (reg_b & 0x02) == 0;

    if (bcd) {
        sec = bcd_to_bin(sec);
        min = bcd_to_bin(min);
        hour = (uint8_t)((hour & 0x80) | bcd_to_bin((uint8_t)(hour & 0x7F)));
        day = bcd_to_bin(day);
        month = bcd_to_bin(month);
        year = bcd_to_bin(year);
    }

    if (hour_12) {
        int pm = (hour & 0x80) != 0;
        hour = (uint8_t)(hour & 0x7F);
        if (pm && hour != 12) hour = (uint8_t)(hour + 12);
        if (!pm && hour == 12) hour = 0;
    }

    out->second = sec;
    out->minute = min;
    out->hour = hour;
    out->day = day;
    out->month = month;
    out->year = (uint16_t)(2000 + year); /* simple assumption; century reg not read */
    if (out->year < 2020) {
        /* likely 1900s or rollover assumption; keep simple */
        out->year = (uint16_t)(1900 + year);
        if (out->year < 2000) out->year = (uint16_t)(2000 + year);
    }
    (void)hour_12;
    return 0;
}

void rtc_print_time(void) {
    struct rtc_time t;
    if (rtc_read(&t) != 0) {
        kprintf("[rtc] read failed\n");
        return;
    }
    kprintf("[rtc] %04u-%02u-%02u %02u:%02u:%02u UTC-ish (CMOS local)\n",
            (unsigned)t.year, (unsigned)t.month, (unsigned)t.day,
            (unsigned)t.hour, (unsigned)t.minute, (unsigned)t.second);
}

void rtc_init(void) {
    struct rtc_time t;
    if (rtc_read(&t) == 0) {
        kprintf("[rtc] CMOS RTC initialized (%04u-%02u-%02u %02u:%02u:%02u)\n",
                (unsigned)t.year, (unsigned)t.month, (unsigned)t.day,
                (unsigned)t.hour, (unsigned)t.minute, (unsigned)t.second);
    } else {
        kprintf("[rtc] CMOS RTC init failed\n");
    }
}
