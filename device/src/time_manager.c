#include "time_manager.h"
#include "log.h"

#include <stdio.h>

static const char *MOD = "time_manager";

int time_manager_init(void) {
    char now_iso[32];
    int valid = 0;
    if (time_manager_utc_now_iso(now_iso, sizeof(now_iso), &valid) != 0) {
        LOG_ERROR(MOD, "failed to read system UTC time");
        return -1;
    }
    if (valid) {
        LOG_INFO(MOD, "initialized (utc=%s, clock_valid=true)", now_iso);
    } else {
        LOG_WARN(MOD, "initialized (utc=%s, clock_valid=false; RTC/NTP sync required)", now_iso);
    }
    return 0;
}

void time_manager_shutdown(void) {
    LOG_DEBUG(MOD, "shutdown");
}

int time_manager_is_epoch_valid(time_t epoch_sec) {
    return epoch_sec >= (time_t)SSA_MIN_VALID_EPOCH ? 1 : 0;
}

int time_manager_format_utc_iso(time_t epoch_sec, char *buf, size_t buf_size) {
    if (!buf || buf_size < 21) {
        return -1;
    }
    struct tm utc_tm;
    if (gmtime_r(&epoch_sec, &utc_tm) == NULL) {
        return -1;
    }
    if (strftime(buf, buf_size, "%Y-%m-%dT%H:%M:%SZ", &utc_tm) == 0) {
        return -1;
    }
    return 0;
}

int time_manager_utc_now_iso(char *buf, size_t buf_size, int *out_is_valid) {
    time_t now = time(NULL);
    if (now == (time_t)-1) {
        return -1;
    }
    if (out_is_valid) {
        *out_is_valid = time_manager_is_epoch_valid(now);
    }
    return time_manager_format_utc_iso(now, buf, buf_size);
}
