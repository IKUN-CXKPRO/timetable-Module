/* Test substitutes only clock/transport/VFS; sync.c policies are production. */
#include <stdint.h>
#define TIMETABLE_FIRMWARE_H
int tt_test_clock(int,void *);
#define FW_CLOCK_GETTIME ((uintptr_t)tt_test_clock)
