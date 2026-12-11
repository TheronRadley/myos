/*
 * kernel/rtc.h - CMOS RTC driver
 */

#ifndef MYOS_KERNEL_RTC_H
#define MYOS_KERNEL_RTC_H

#include <kernel/types.h>

struct rtc_time {
    uint8_t second;
    uint8_t minute;
    uint8_t hour;
    uint8_t day;
    uint8_t month;
    uint16_t year;
};

void rtc_init(void);
int  rtc_read(struct rtc_time *out);
void rtc_print_time(void);

#endif /* MYOS_KERNEL_RTC_H */
