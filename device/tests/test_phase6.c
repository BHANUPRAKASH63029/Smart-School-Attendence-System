#include "attendance_manager.h"
#include "config.h"
#include "log.h"
#include "recognition_adapter.h"
#include "storage_sqlite.h"
#include "student_manager.h"
#include "time_manager.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int g_failures = 0;
static int g_custom_calls = 0;
#define EXPECT(cond, msg) do { if (!(cond)) { fprintf(stderr, "FAIL: %s (line %d)\n", (msg), __LINE__); g_failures++; } } while (0)

static int custom_identify(const recognition_input_t *input, recognition_result_t *out) {
    (void)input;
    g_custom_calls++;
    memset(out, 0, sizeof(*out));
    out->matched = 1;
    snprintf(out->student_id, sizeof(out->student_id), "SYNTH-001");
    out->confidence = 0.99;
    out->quality_score = 0.97;
    out->liveness_checked = 0;
    snprintf(out->method, sizeof(out->method), "mock");
    snprintf(out->adapter_name, sizeof(out->adapter_name), "custom-test-engine");
    snprintf(out->reason, sizeof(out->reason), "custom_backend_ok");
    return 0;
}

static const recognition_backend_t g_custom_backend = {
    .name = "custom-test-engine",
    .init = NULL,
    .shutdown = NULL,
    .identify = custom_identify
};

int main(void) {
    char tmpl[] = "/tmp/ssa_phase6_XXXXXX";
    int fd = mkstemp(tmpl);
    if (fd < 0) return 1;
    close(fd);

    app_config_t cfg;
    config_init_defaults(&cfg);
    snprintf(cfg.db_path, sizeof(cfg.db_path), "%s", tmpl);
    log_set_level(LOG_LEVEL_ERROR);

    EXPECT(time_manager_init() == 0, "time init");
    EXPECT(storage_sqlite_init(&cfg) == 0, "db init");
    EXPECT(student_manager_init() == 0, "student init");
    EXPECT(attendance_manager_init(&cfg) == 0, "attendance init");
    EXPECT(recognition_adapter_register_backend(recognition_mock_backend()) == 0, "register mock");
    EXPECT(recognition_adapter_init() == 0, "recognition init");
    EXPECT(student_manager_register("SYNTH-001", "Synthetic Student", "5A", "S1") == SSA_OK, "register SYNTH-001");

    /* 1. Threshold gates */
    recognition_input_t in;
    recognition_result_t res;
    recognition_input_init_defaults(&in);
    in.hint_student_id = "SYNTH-001";
    in.mock_confidence = 0.40;
    in.mock_quality = 0.95;
    EXPECT(recognition_adapter_identify(&in, &res) == 0 && res.matched == 0 && strcmp(res.reason, "below_confidence_threshold") == 0, "low confidence rejected");

    in.mock_confidence = 0.95;
    in.mock_quality = 0.30;
    EXPECT(recognition_adapter_identify(&in, &res) == 0 && res.matched == 0 && strcmp(res.reason, "below_quality_threshold") == 0, "low quality rejected");

    /* 2. Manifest fixture */
    recognition_input_init_defaults(&in);
    in.input_path = "tests/fixtures/synthetic_sample.meta";
    EXPECT(recognition_adapter_identify(&in, &res) == 0 && res.matched == 1, "manifest match ok");
    EXPECT(strcmp(res.student_id, "SYNTH-001") == 0 && strcmp(res.method, "mock") == 0 && res.liveness_checked == 0, "honest mock metadata");

    /* 3. Record attendance from matched candidate */
    attendance_event_t ev;
    EXPECT(attendance_manager_record_at(res.student_id, "check_in", res.method, 1735689600, &ev) == SSA_OK, "record from recognized candidate");
    EXPECT(strcmp(ev.recognition_method, "mock") == 0, "stored method is mock");

    /* 4. Unknown student from recognition is still rejected by business rules */
    recognition_input_init_defaults(&in);
    in.hint_student_id = "UNKNOWN-999";
    EXPECT(recognition_adapter_identify(&in, &res) == 0 && res.matched == 1, "adapter returns candidate");
    EXPECT(attendance_manager_record_at(res.student_id, "check_in", res.method, 1735689600, &ev) == SSA_ERR_NOT_FOUND, "attendance rejects unknown student");

    /* 5. Swappable backend vtable proof */
    EXPECT(recognition_adapter_register_backend(&g_custom_backend) == 0, "swap backend");
    EXPECT(strcmp(recognition_adapter_name(), "custom-test-engine") == 0, "active backend swapped");
    recognition_input_init_defaults(&in);
    EXPECT(recognition_adapter_identify(&in, &res) == 0 && res.matched == 1 && g_custom_calls == 1, "custom backend invoked");
    EXPECT(strcmp(res.adapter_name, "custom-test-engine") == 0, "custom adapter name preserved");

    recognition_adapter_shutdown();
    attendance_manager_shutdown();
    student_manager_shutdown();
    storage_sqlite_shutdown();
    time_manager_shutdown();
    unlink(tmpl);

    if (g_failures > 0) { fprintf(stderr, "Phase 6 tests FAILED: %d\n", g_failures); return 1; }
    printf("All Phase 6 recognition adapter tests PASSED.\n");
    return 0;
}
