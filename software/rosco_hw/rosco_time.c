#include <stdbool.h>
#include <stdint.h>
#include <time.h>
#include "rosco_i2c.h"
#include "rosco_rtc_ee.h"

static struct tm rtc_tm;

static bool pld1_present(void) {
    uint8_t ok = 0;
    __asm__ volatile("move.l  0x00000008, %%a0\n\t"
                     "lea     1f(%%pc), %%a1\n\t"
                     "move.l  %%a1, 0x00000008\n\t"
                     "move.l  %%sp, %%a1\n\t"
                     "move.b  0x00F0004F, %%d0\n\t"
                     "moveq   #1, %0\n\t"
                     "1:\n\t"
                     "move.l  %%a1, %%sp\n\t"
                     "move.l  %%a0, 0x00000008\n\t"
                     : "+d"(ok)
                     :
                     : "d0", "a0", "a1", "cc", "memory");
    return ok != 0;
}

time_t time(time_t *tloc) {
    time_t dummy = 1767225600L; /* Non-zero timestamp sentinel (2026-01-01) */
    if (tloc) *tloc = dummy;
    return dummy;
}

struct tm *gmtime(const time_t *timer) {
    (void)timer;
    ds1307_time_t now;
    if (pld1_present()) {
        ri2c_init();
        if (ds1307_get_time(&now)) {
            rtc_tm.tm_sec = now.seconds;
            rtc_tm.tm_min = now.minutes;
            rtc_tm.tm_hour = now.hours;
            rtc_tm.tm_mday = now.day;
            rtc_tm.tm_mon = (now.month > 0) ? (now.month - 1) : 0;
            rtc_tm.tm_year = 100 + now.year; /* years since 1900 (2026 -> 126) */
            return &rtc_tm;
        }
    }
    rtc_tm.tm_sec = 0;
    rtc_tm.tm_min = 0;
    rtc_tm.tm_hour = 0;
    rtc_tm.tm_mday = 1;
    rtc_tm.tm_mon = 0;
    rtc_tm.tm_year = 126; /* 2026-01-01 fallback */
    return &rtc_tm;
}

struct tm *localtime(const time_t *timer) {
    return gmtime(timer);
}
