#ifndef SSA_TIME_MANAGER_H
#define SSA_TIME_MANAGER_H

#include <stddef.h>
#include <time.h>

/*
 * Minimum plausible Unix epoch timestamp (2024-01-01T00:00:00Z).
 * Embedded boards and QEMU guests without an RTC/NTP sync may boot at 1970-01-01.
 * Events created while time is untrustworthy must be flagged clearly in later phases.
 */
#define SSA_MIN_VALID_EPOCH 1704067200

int time_manager_init(void);
void time_manager_shutdown(void);

int time_manager_is_epoch_valid(time_t epoch_sec);
int time_manager_format_utc_iso(time_t epoch_sec, char *buf, size_t buf_size);
int time_manager_utc_now_iso(char *buf, size_t buf_size, int *out_is_valid);

#endif
