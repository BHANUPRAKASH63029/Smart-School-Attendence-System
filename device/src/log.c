#include "log.h"

#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <time.h>

static log_level_t g_log_level = LOG_LEVEL_INFO;

void log_set_level(log_level_t level) {
    g_log_level = level;
}

log_level_t log_get_level(void) {
    return g_log_level;
}

int log_parse_level(const char *text, log_level_t *out_level) {
    if (!text || !out_level) {
        return -1;
    }
    if (strcasecmp(text, "debug") == 0) {
        *out_level = LOG_LEVEL_DEBUG;
        return 0;
    }
    if (strcasecmp(text, "info") == 0) {
        *out_level = LOG_LEVEL_INFO;
        return 0;
    }
    if (strcasecmp(text, "warn") == 0 || strcasecmp(text, "warning") == 0) {
        *out_level = LOG_LEVEL_WARN;
        return 0;
    }
    if (strcasecmp(text, "error") == 0) {
        *out_level = LOG_LEVEL_ERROR;
        return 0;
    }
    return -1;
}

const char *log_level_name(log_level_t level) {
    switch (level) {
        case LOG_LEVEL_DEBUG: return "DEBUG";
        case LOG_LEVEL_INFO:  return "INFO";
        case LOG_LEVEL_WARN:  return "WARN";
        case LOG_LEVEL_ERROR: return "ERROR";
        default:              return "UNKNOWN";
    }
}

void log_message(log_level_t level, const char *module, const char *fmt, ...) {
    if (level < g_log_level) {
        return;
    }

    time_t now = time(NULL);
    struct tm utc_tm;
    char ts[32] = "1970-01-01T00:00:00Z";
    if (gmtime_r(&now, &utc_tm) != NULL) {
        strftime(ts, sizeof(ts), "%Y-%m-%dT%H:%M:%SZ", &utc_tm);
    }

    fprintf(stderr, "%s [%s] [%s] ", ts, log_level_name(level), module ? module : "app");

    va_list args;
    va_start(args, fmt);
    vfprintf(stderr, fmt, args);
    va_end(args);

    fputc('\n', stderr);
    fflush(stderr);
}
