#include "attendance_manager.h"
#include "config.h"
#include "log.h"
#include "storage_sqlite.h"
#include "student_manager.h"
#include "sync_manager.h"
#include "time_manager.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int g_failures = 0;
#define EXPECT(cond, msg) do { if (!(cond)) { fprintf(stderr, "FAIL: %s (line %d)\n", (msg), __LINE__); g_failures++; } } while (0)

static void test_url_parsing(void) {
    char host[64];
    int port = 0;
    EXPECT(sync_parse_http_url("http://10.0.2.2:8000", host, sizeof(host), &port) == 0 && strcmp(host, "10.0.2.2") == 0 && port == 8000, "parse qemu host url");
    EXPECT(sync_parse_http_url("http://127.0.0.1:9001/", host, sizeof(host), &port) == 0 && strcmp(host, "127.0.0.1") == 0 && port == 9001, "parse trailing slash");
    EXPECT(sync_parse_http_url("http://example.local", host, sizeof(host), &port) == 0 && strcmp(host, "example.local") == 0 && port == 80, "default port 80");
    EXPECT(sync_parse_http_url("https://example.local", host, sizeof(host), &port) != 0, "reject https in basic socket client");
    EXPECT(sync_parse_http_url("http://127.0.0.1:99999", host, sizeof(host), &port) != 0, "reject invalid port");
}

static void test_backoff_and_ack_parser(void) {
    EXPECT(sync_compute_backoff_sec(0, 2, 10) == 0, "attempt 0 -> 0");
    EXPECT(sync_compute_backoff_sec(1, 2, 10) == 2, "attempt 1 -> 2");
    EXPECT(sync_compute_backoff_sec(2, 2, 10) == 4, "attempt 2 -> 4");
    EXPECT(sync_compute_backoff_sec(3, 2, 10) == 8, "attempt 3 -> 8");
    EXPECT(sync_compute_backoff_sec(4, 2, 10) == 10, "attempt 4 clamped to 10");
    EXPECT(sync_compute_backoff_sec(50, 2, 16) == 16, "overflow-safe clamp");

    const char *json = "{\"acknowledged_ids\":[\"aaa-111\",\"bbb-222\"],\"accepted_count\":2}";
    EXPECT(sync_json_contains_ack_id(json, "aaa-111") == 1, "finds first ack id");
    EXPECT(sync_json_contains_ack_id(json, "bbb-222") == 1, "finds second ack id");
    EXPECT(sync_json_contains_ack_id(json, "aaa-11") == 0, "rejects prefix collision");
    EXPECT(sync_json_contains_ack_id(json, "ccc-333") == 0, "rejects absent id");
}

static void test_json_escape(void) {
    attendance_event_t ev;
    memset(&ev, 0, sizeof(ev));
    snprintf(ev.event_id, sizeof(ev.event_id), "11111111-1111-4111-8111-111111111111");
    snprintf(ev.student_id, sizeof(ev.student_id), "STU\"\\1");
    snprintf(ev.event_timestamp_utc, sizeof(ev.event_timestamp_utc), "2026-12-22T03:30:00Z");
    snprintf(ev.event_type, sizeof(ev.event_type), "check_in");
    snprintf(ev.recognition_method, sizeof(ev.recognition_method), "manual_id");
    snprintf(ev.device_id, sizeof(ev.device_id), "term-01");
    char buf[1024];
    size_t len = 0;
    EXPECT(sync_build_batch_json(&ev, 1, buf, sizeof(buf), &len) == SSA_OK, "build escaped json");
    EXPECT(strstr(buf, "\"STU\\\"\\\\1\"") != NULL, "quotes and backslash escaped");
}

static void test_offline_sync_retains_event(void) {
    char tmpl[] = "/tmp/ssa_phase4_XXXXXX";
    int fd = mkstemp(tmpl);
    if (fd < 0) { g_failures++; return; }
    close(fd);

    app_config_t cfg;
    config_init_defaults(&cfg);
    snprintf(cfg.db_path, sizeof(cfg.db_path), "%s", tmpl);
    snprintf(cfg.server_url, sizeof(cfg.server_url), "http://127.0.0.1:1");
    log_set_level(LOG_LEVEL_ERROR);

    EXPECT(time_manager_init() == 0, "time init");
    EXPECT(storage_sqlite_init(&cfg) == 0, "db init");
    EXPECT(student_manager_init() == 0, "student init");
    EXPECT(attendance_manager_init(&cfg) == 0, "att init");
    EXPECT(sync_manager_init(&cfg) == 0, "sync init");

    EXPECT(student_manager_register("DEMO-01", "Offline Test", "5A", "A1") == SSA_OK, "reg student");
    attendance_event_t ev;
    EXPECT(attendance_manager_record_at("DEMO-01", "check_in", "mock", 1735689600, &ev) == SSA_OK, "mark offline");

    sync_options_t opts = { .api_key = "dev-test-key", .max_retries = 1, .backoff_base_sec = 1, .backoff_max_sec = 4, .batch_size = 10, .timeout_sec = 1, .sleep_enabled = 0 };
    sync_run_result_t res;
    EXPECT(sync_manager_run(&opts, &res) != SSA_OK, "offline sync returns error");
    EXPECT(res.attempted == 1 && res.synced == 0 && res.failed == 1, "event marked failed, not synced");

    /* Event MUST NOT be deleted after upload failure */
    sync_counts_t counts;
    EXPECT(attendance_manager_get_sync_counts(&counts) == SSA_OK, "sync counts ok");
    EXPECT(counts.total == 1 && counts.failed == 1 && counts.synced == 0, "failed event retained locally");

    attendance_event_t unsynced[4];
    size_t ucount = 0;
    EXPECT(storage_event_list_unsynced(10, unsynced, 4, &ucount) == SSA_OK && ucount == 1, "failed event remains retryable");
    EXPECT(unsynced[0].sync_attempts == 1, "sync_attempts incremented");

    sync_manager_shutdown(); attendance_manager_shutdown(); student_manager_shutdown();
    storage_sqlite_shutdown(); time_manager_shutdown();
    unlink(tmpl);
}

int main(void) {
    test_url_parsing();
    test_backoff_and_ack_parser();
    test_json_escape();
    test_offline_sync_retains_event();
    if (g_failures > 0) { fprintf(stderr, "Phase 4 tests FAILED: %d\n", g_failures); return 1; }
    printf("All Phase 4 sync manager unit tests PASSED.\n");
    return 0;
}
