#include "attendance_manager.h"
#include "config.h"
#include "log.h"
#include "recognition_adapter.h"
#include "storage_sqlite.h"
#include "student_manager.h"
#include "sync_manager.h"
#include "time_manager.h"

#include <stdio.h>
#include <string.h>

static int g_failures = 0;

#define EXPECT(cond, msg)                                                 \
    do {                                                                  \
        if (!(cond)) {                                                    \
            fprintf(stderr, "FAIL: %s (line %d)\n", (msg), __LINE__);     \
            g_failures++;                                                 \
        }                                                                 \
    } while (0)

static void test_config_defaults_and_parse(void) {
    app_config_t cfg;
    char err[128] = {0};

    config_init_defaults(&cfg);
    EXPECT(strcmp(cfg.device_id, "terminal-dev-01") == 0, "default device_id");
    EXPECT(cfg.duplicate_window_sec == 300, "default dup window");
    EXPECT(cfg.log_level == LOG_LEVEL_INFO, "default log level");

    char *argv_ok[] = {
        "attendance-app",
        "--device-id", "gate-north-02",
        "--dup-window", "120",
        "--log-level", "debug",
        "--self-check"
    };
    EXPECT(config_parse_args(&cfg, 8, argv_ok, err, (int)sizeof(err)) == 0, "valid args parse");
    EXPECT(strcmp(cfg.device_id, "gate-north-02") == 0, "parsed device_id");
    EXPECT(cfg.duplicate_window_sec == 120, "parsed dup window");
    EXPECT(cfg.log_level == LOG_LEVEL_DEBUG, "parsed log level");
    EXPECT(cfg.self_check_only == 1, "parsed self-check");

    char *argv_bad[] = {"attendance-app", "--dup-window", "-5"};
    EXPECT(config_parse_args(&cfg, 3, argv_bad, err, (int)sizeof(err)) != 0, "negative dup window rejected");

    char *argv_unknown[] = {"attendance-app", "--bogus"};
    EXPECT(config_parse_args(&cfg, 2, argv_unknown, err, (int)sizeof(err)) != 0, "unknown flag rejected");
}

static void test_time_manager(void) {
    char buf[32] = {0};

    EXPECT(time_manager_is_epoch_valid(0) == 0, "epoch 0 invalid");
    EXPECT(time_manager_is_epoch_valid(SSA_MIN_VALID_EPOCH - 1) == 0, "pre-2024 invalid");
    EXPECT(time_manager_is_epoch_valid(SSA_MIN_VALID_EPOCH) == 1, "2024-01-01 valid");

    EXPECT(time_manager_format_utc_iso(1704067200, buf, sizeof(buf)) == 0, "format epoch 2024");
    EXPECT(strcmp(buf, "2024-01-01T00:00:00Z") == 0, "exact ISO UTC string");
    EXPECT(time_manager_format_utc_iso(0, buf, 10) != 0, "small buffer rejected");
}

static void test_log_levels(void) {
    log_level_t lvl = LOG_LEVEL_ERROR;
    EXPECT(log_parse_level("warn", &lvl) == 0 && lvl == LOG_LEVEL_WARN, "parse warn");
    EXPECT(log_parse_level("ERROR", &lvl) == 0 && lvl == LOG_LEVEL_ERROR, "parse ERROR");
    EXPECT(log_parse_level("invalid", &lvl) != 0, "reject invalid level");
    EXPECT(strcmp(log_level_name(LOG_LEVEL_INFO), "INFO") == 0, "level name INFO");
}

static void test_module_lifecycle(void) {
    app_config_t cfg;
    config_init_defaults(&cfg);
    log_set_level(LOG_LEVEL_ERROR);

    EXPECT(time_manager_init() == 0, "time_manager_init");
    EXPECT(storage_sqlite_init(&cfg) == 0, "storage_sqlite_init");
    EXPECT(student_manager_init() == 0, "student_manager_init");
    EXPECT(recognition_adapter_init() == 0, "recognition_adapter_init");
    EXPECT(attendance_manager_init(&cfg) == 0, "attendance_manager_init");
    EXPECT(sync_manager_init(&cfg) == 0, "sync_manager_init");

    recognition_result_t res;
    EXPECT(recognition_adapter_identify_stub(&res) == 0, "recognition stub call");
    EXPECT(res.matched == 0, "stub returns no match");
    EXPECT(strcmp(res.method, "mock") == 0, "stub labels method as mock");

    sync_manager_shutdown();
    attendance_manager_shutdown();
    recognition_adapter_shutdown();
    student_manager_shutdown();
    storage_sqlite_shutdown();
    time_manager_shutdown();
}

int main(void) {
    test_config_defaults_and_parse();
    test_time_manager();
    test_log_levels();
    test_module_lifecycle();

    if (g_failures > 0) {
        fprintf(stderr, "Tests FAILED: %d failure(s)\n", g_failures);
        return 1;
    }
    printf("All Phase 2 skeleton unit tests PASSED.\n");
    return 0;
}
