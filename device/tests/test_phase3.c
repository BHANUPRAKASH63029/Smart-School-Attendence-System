#include "attendance_manager.h"
#include "config.h"
#include "log.h"
#include "storage_sqlite.h"
#include "student_manager.h"
#include "time_manager.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int g_failures = 0;
#define EXPECT(cond, msg) do { if (!(cond)) { fprintf(stderr, "FAIL: %s (line %d)\n", (msg), __LINE__); g_failures++; } } while (0)

static int is_valid_uuid_v4(const char *s) {
    if (!s || strlen(s) != 36) return 0;
    for (int i = 0; i < 36; i++) {
        if (i == 8 || i == 13 || i == 18 || i == 23) { if (s[i] != '-') return 0; }
        else if (!isxdigit((unsigned char)s[i])) return 0;
    }
    return s[14] == '4' && (s[19] == '8' || s[19] == '9' || s[19] == 'a' || s[19] == 'b');
}

static void init_stack(const char *db_path, int dup_window_sec) {
    app_config_t cfg;
    config_init_defaults(&cfg);
    snprintf(cfg.device_id, sizeof(cfg.device_id), "test-term-01");
    snprintf(cfg.db_path, sizeof(cfg.db_path), "%s", db_path);
    cfg.duplicate_window_sec = dup_window_sec;
    log_set_level(LOG_LEVEL_ERROR);
    EXPECT(time_manager_init() == 0, "time_manager_init");
    EXPECT(storage_sqlite_init(&cfg) == 0, "storage_sqlite_init");
    EXPECT(student_manager_init() == 0, "student_manager_init");
    EXPECT(attendance_manager_init(&cfg) == 0, "attendance_manager_init");
}

static void shutdown_stack(void) {
    attendance_manager_shutdown(); student_manager_shutdown();
    storage_sqlite_shutdown(); time_manager_shutdown();
}

static void test_crud_and_rules(const char *db_path) {
    init_stack(db_path, 300);
    EXPECT(student_manager_register("STU-001", "Demo Student A", "Class 5A", "ADM-101") == SSA_OK, "register STU-001");
    EXPECT(student_manager_register("STU-001", "Dup", "Class 5A", "") == SSA_ERR_CONFLICT, "reject duplicate student_id");
    EXPECT(student_manager_register("", "Bad", "Class 5A", "") == SSA_ERR_INVALID, "reject empty student_id");
    EXPECT(student_manager_register("STU-002", "Demo Student B", "Class 5B", "ADM-102") == SSA_OK, "register STU-002");

    EXPECT(student_manager_update("STU-001", "Demo Student Alpha", "Class 6A", NULL) == SSA_OK, "update STU-001");
    student_record_t rec;
    EXPECT(student_manager_get("STU-001", &rec) == SSA_OK, "get STU-001");
    EXPECT(strcmp(rec.display_name, "Demo Student Alpha") == 0 && strcmp(rec.class_name, "Class 6A") == 0 && strcmp(rec.admission_number, "ADM-101") == 0, "update fields verified");

    EXPECT(student_manager_set_active("STU-002", 0) == SSA_OK, "deactivate STU-002");
    student_record_t list[16]; size_t count = 0;
    EXPECT(student_manager_list(0, list, 16, &count) == SSA_OK && count == 1, "active list = 1");
    EXPECT(student_manager_list(1, list, 16, &count) == SSA_OK && count == 2, "all list = 2");

    attendance_event_t ev1, ev2, ev3;
    const int64_t t0 = 1735689600;
    EXPECT(attendance_manager_record_at("STU-999", "check_in", "manual_id", t0, &ev1) == SSA_ERR_NOT_FOUND, "reject unknown");
    EXPECT(attendance_manager_record_at("STU-002", "check_in", "manual_id", t0, &ev1) == SSA_ERR_INACTIVE, "reject inactive");
    EXPECT(attendance_manager_record_at("STU-001", "lunch", "manual_id", t0, &ev1) == SSA_ERR_INVALID, "reject bad type");
    EXPECT(attendance_manager_record_at("STU-001", "check_in", "magic", t0, &ev1) == SSA_ERR_INVALID, "reject bad method");

    EXPECT(attendance_manager_record_at("STU-001", "check_in", "manual_id", t0, &ev1) == SSA_OK, "record check_in");
    EXPECT(is_valid_uuid_v4(ev1.event_id), "UUID v4 valid");
    EXPECT(strcmp(ev1.event_timestamp_utc, "2025-01-01T00:00:00Z") == 0, "UTC exact");
    EXPECT(strcmp(ev1.sync_status, "pending") == 0 && strcmp(ev1.device_id, "test-term-01") == 0, "pending & device_id");

    EXPECT(attendance_manager_record_at("STU-001", "check_in", "manual_id", t0 + 60, &ev2) == SSA_ERR_DUPLICATE, "dup suppressed");
    EXPECT(attendance_manager_record_at("STU-001", "check_out", "teacher_confirm", t0 + 60, &ev2) == SSA_OK, "check_out allowed");
    EXPECT(attendance_manager_record_at("STU-001", "check_in", "mock", t0 + 300, &ev3) == SSA_OK, "check_in after 300s allowed");
    EXPECT(strcmp(ev1.event_id, ev3.event_id) != 0, "unique event_ids");

    EXPECT(storage_event_set_sync_status(ev2.event_id, "synced", "", 1) == SSA_OK, "mark synced");
    EXPECT(storage_event_set_sync_status(ev3.event_id, "failed", "timeout", 1) == SSA_OK, "mark failed");
    sync_counts_t c;
    EXPECT(attendance_manager_get_sync_counts(&c) == SSA_OK && c.pending == 1 && c.synced == 1 && c.failed == 1 && c.total == 3, "counts 1/1/1/3");
    shutdown_stack();
}

static void test_reopen_persistence(const char *db_path) {
    init_stack(db_path, 300);
    student_record_t rec;
    EXPECT(student_manager_get("STU-001", &rec) == SSA_OK && strcmp(rec.display_name, "Demo Student Alpha") == 0, "student survived reopen");
    attendance_event_t history[16]; size_t count = 0;
    EXPECT(attendance_manager_list("STU-001", 10, history, 16, &count) == SSA_OK && count == 3, "3 events survived reopen");
    sync_counts_t c;
    EXPECT(attendance_manager_get_sync_counts(&c) == SSA_OK && c.pending == 1 && c.synced == 1 && c.failed == 1 && c.total == 3, "counts survived reopen");
    shutdown_stack();
}

int main(void) {
    char tmpl[] = "/tmp/ssa_phase3_XXXXXX";
    int fd = mkstemp(tmpl);
    if (fd < 0) return 1;
    close(fd);
    test_crud_and_rules(tmpl);
    test_reopen_persistence(tmpl);
    unlink(tmpl);
    if (g_failures > 0) { fprintf(stderr, "Phase 3 tests FAILED: %d\n", g_failures); return 1; }
    printf("All Phase 3 student/attendance/SQLite tests PASSED.\n");
    return 0;
}
