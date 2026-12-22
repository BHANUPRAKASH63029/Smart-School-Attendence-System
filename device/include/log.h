#ifndef SSA_LOG_H
#define SSA_LOG_H

#include <stdarg.h>

typedef enum {
    LOG_LEVEL_DEBUG = 0,
    LOG_LEVEL_INFO  = 1,
    LOG_LEVEL_WARN  = 2,
    LOG_LEVEL_ERROR = 3
} log_level_t;

void log_set_level(log_level_t level);
log_level_t log_get_level(void);
int log_parse_level(const char *text, log_level_t *out_level);
const char *log_level_name(log_level_t level);

void log_message(log_level_t level, const char *module, const char *fmt, ...);

#define LOG_DEBUG(mod, ...) log_message(LOG_LEVEL_DEBUG, (mod), __VA_ARGS__)
#define LOG_INFO(mod, ...)  log_message(LOG_LEVEL_INFO,  (mod), __VA_ARGS__)
#define LOG_WARN(mod, ...)  log_message(LOG_LEVEL_WARN,  (mod), __VA_ARGS__)
#define LOG_ERROR(mod, ...) log_message(LOG_LEVEL_ERROR, (mod), __VA_ARGS__)

#endif
