#include "attendance_manager.h"
#include "config.h"
#include "log.h"
#include "recognition_adapter.h"
#include "storage_sqlite.h"
#include "student_manager.h"
#include "sync_manager.h"
#include "time_manager.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/utsname.h>

#define MAX_LIST_ROWS 256
static const char *MOD = "main";

static int parse_limit(const char *text, size_t *out_limit) {
    if (!text || text[0] == '\0' || !out_limit) return -1;
    char *end = NULL;
    errno = 0;
    long val = strtol(text, &end, 10);
    if (errno != 0 || end == text || *end != '\0' || val <= 0 || val > MAX_LIST_ROWS) return -1;
    *out_limit = (size_t)val;
    return 0;
}

static int cmd_student(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "Missing student subcommand (add|list|update|deactivate|activate)\n"); return 1; }
    const char *sub = argv[1];

    if (strcmp(sub, "add") == 0) {
        const char *id = NULL, *name = NULL, *cls = NULL, *adm = "";
        for (int i = 2; i < argc; i++) {
            if (strcmp(argv[i], "--id") == 0 && i + 1 < argc) id = argv[++i];
            else if (strcmp(argv[i], "--name") == 0 && i + 1 < argc) name = argv[++i];
            else if (strcmp(argv[i], "--class") == 0 && i + 1 < argc) cls = argv[++i];
            else if (strcmp(argv[i], "--admission") == 0 && i + 1 < argc) adm = argv[++i];
            else { fprintf(stderr, "Unknown or incomplete option: %s\n", argv[i]); return 1; }
        }
        ssa_status_t st = student_manager_register(id, name, cls, adm);
        if (st != SSA_OK) { fprintf(stderr, "ERROR: student add failed (%s)\n", ssa_status_str(st)); return 1; }
        printf("OK student registered: id=%s name=%s class=%s\n", id, name, cls);
        return 0;
    }
    if (strcmp(sub, "list") == 0) {
        int include_inactive = 0;
        for (int i = 2; i < argc; i++) {
            if (strcmp(argv[i], "--all") == 0) include_inactive = 1;
            else { fprintf(stderr, "Unknown option: %s\n", argv[i]); return 1; }
        }
        student_record_t rows[MAX_LIST_ROWS];
        size_t count = 0;
        ssa_status_t st = student_manager_list(include_inactive, rows, MAX_LIST_ROWS, &count);
        if (st != SSA_OK) { fprintf(stderr, "ERROR: student list failed (%s)\n", ssa_status_str(st)); return 1; }
        printf("STUDENT_ID\tCLASS\tACTIVE\tADMISSION\tNAME\n");
        for (size_t i = 0; i < count; i++) {
            printf("%s\t%s\t%d\t%s\t%s\n", rows[i].student_id, rows[i].class_name, rows[i].active_status,
                   rows[i].admission_number[0] ? rows[i].admission_number : "-", rows[i].display_name);
        }
        printf("Total: %zu\n", count);
        return 0;
    }
    if (strcmp(sub, "update") == 0) {
        const char *id = NULL, *name = NULL, *cls = NULL, *adm = NULL;
        for (int i = 2; i < argc; i++) {
            if (strcmp(argv[i], "--id") == 0 && i + 1 < argc) id = argv[++i];
            else if (strcmp(argv[i], "--name") == 0 && i + 1 < argc) name = argv[++i];
            else if (strcmp(argv[i], "--class") == 0 && i + 1 < argc) cls = argv[++i];
            else if (strcmp(argv[i], "--admission") == 0 && i + 1 < argc) adm = argv[++i];
            else { fprintf(stderr, "Unknown or incomplete option: %s\n", argv[i]); return 1; }
        }
        ssa_status_t st = student_manager_update(id, name, cls, adm);
        if (st != SSA_OK) { fprintf(stderr, "ERROR: student update failed (%s)\n", ssa_status_str(st)); return 1; }
        printf("OK student updated: id=%s\n", id);
        return 0;
    }
    if (strcmp(sub, "deactivate") == 0 || strcmp(sub, "activate") == 0) {
        const char *id = NULL;
        int active = strcmp(sub, "activate") == 0 ? 1 : 0;
        for (int i = 2; i < argc; i++) {
            if (strcmp(argv[i], "--id") == 0 && i + 1 < argc) id = argv[++i];
            else { fprintf(stderr, "Unknown or incomplete option: %s\n", argv[i]); return 1; }
        }
        ssa_status_t st = student_manager_set_active(id, active);
        if (st != SSA_OK) { fprintf(stderr, "ERROR: student %s failed (%s)\n", sub, ssa_status_str(st)); return 1; }
        printf("OK student %sd: id=%s\n", sub, id);
        return 0;
    }
    fprintf(stderr, "Unknown student subcommand: %s\n", sub);
    return 1;
}

static int parse_unit_double_cli(const char *text, double *out_val) {
    if (!text || text[0] == '\0' || !out_val) return -1;
    char *end = NULL;
    errno = 0;
    double v = strtod(text, &end);
    if (errno != 0 || end == text || *end != '\0' || v < 0.0 || v > 1.0) return -1;
    *out_val = v;
    return 0;
}

static int cmd_attendance(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "Missing attendance subcommand (mark|list|history|recognize)\n"); return 1; }
    const char *sub = argv[1];

    if (strcmp(sub, "mark") == 0) {
        const char *student_id = NULL, *event_type = "check_in", *method = "manual_id";
        for (int i = 2; i < argc; i++) {
            if (strcmp(argv[i], "--student-id") == 0 && i + 1 < argc) student_id = argv[++i];
            else if (strcmp(argv[i], "--type") == 0 && i + 1 < argc) event_type = argv[++i];
            else if (strcmp(argv[i], "--method") == 0 && i + 1 < argc) method = argv[++i];
            else { fprintf(stderr, "Unknown or incomplete option: %s\n", argv[i]); return 1; }
        }
        attendance_event_t ev;
        ssa_status_t st = attendance_manager_record(student_id, event_type, method, &ev);
        if (st != SSA_OK) { fprintf(stderr, "ERROR: attendance mark failed (%s)\n", ssa_status_str(st)); return 1; }
        printf("OK event_id=%s student_id=%s utc=%s type=%s method=%s sync_status=%s\n",
               ev.event_id, ev.student_id, ev.event_timestamp_utc, ev.event_type, ev.recognition_method, ev.sync_status);
        return 0;
    }
    if (strcmp(sub, "list") == 0 || strcmp(sub, "history") == 0) {
        const char *student_id = NULL;
        size_t limit = 50;
        for (int i = 2; i < argc; i++) {
            if (strcmp(argv[i], "--student-id") == 0 && i + 1 < argc) student_id = argv[++i];
            else if (strcmp(argv[i], "--limit") == 0 && i + 1 < argc) {
                if (parse_limit(argv[++i], &limit) != 0) { fprintf(stderr, "Invalid --limit (1..%d)\n", MAX_LIST_ROWS); return 1; }
            } else { fprintf(stderr, "Unknown or incomplete option: %s\n", argv[i]); return 1; }
        }
        if (strcmp(sub, "history") == 0 && (!student_id || student_id[0] == '\0')) {
            fprintf(stderr, "attendance history requires --student-id <id>\n");
            return 1;
        }
        attendance_event_t rows[MAX_LIST_ROWS];
        size_t count = 0;
        ssa_status_t st = attendance_manager_list(student_id, limit, rows, MAX_LIST_ROWS, &count);
        if (st != SSA_OK) { fprintf(stderr, "ERROR: attendance %s failed (%s)\n", sub, ssa_status_str(st)); return 1; }
        printf("EVENT_ID\tSTUDENT_ID\tTIMESTAMP_UTC\tTYPE\tMETHOD\tSYNC\tDEVICE\n");
        for (size_t i = 0; i < count; i++) {
            printf("%s\t%s\t%s\t%s\t%s\t%s\t%s\n", rows[i].event_id, rows[i].student_id,
                   rows[i].event_timestamp_utc, rows[i].event_type, rows[i].recognition_method,
                   rows[i].sync_status, rows[i].device_id);
        }
        printf("Total: %zu\n", count);
        return 0;
    }
    if (strcmp(sub, "recognize") == 0) {
        recognition_input_t input;
        recognition_input_init_defaults(&input);
        const char *event_type = "check_in";
        int dry_run = 0;
        for (int i = 2; i < argc; i++) {
            if (strcmp(argv[i], "--input") == 0 && i + 1 < argc) input.input_path = argv[++i];
            else if (strcmp(argv[i], "--student-id") == 0 && i + 1 < argc) input.hint_student_id = argv[++i];
            else if (strcmp(argv[i], "--confidence") == 0 && i + 1 < argc) {
                if (parse_unit_double_cli(argv[++i], &input.mock_confidence) != 0) { fprintf(stderr, "Invalid --confidence (0..1)\n"); return 1; }
            } else if (strcmp(argv[i], "--quality") == 0 && i + 1 < argc) {
                if (parse_unit_double_cli(argv[++i], &input.mock_quality) != 0) { fprintf(stderr, "Invalid --quality (0..1)\n"); return 1; }
            } else if (strcmp(argv[i], "--min-confidence") == 0 && i + 1 < argc) {
                if (parse_unit_double_cli(argv[++i], &input.min_confidence) != 0) { fprintf(stderr, "Invalid --min-confidence (0..1)\n"); return 1; }
            } else if (strcmp(argv[i], "--min-quality") == 0 && i + 1 < argc) {
                if (parse_unit_double_cli(argv[++i], &input.min_quality) != 0) { fprintf(stderr, "Invalid --min-quality (0..1)\n"); return 1; }
            } else if (strcmp(argv[i], "--type") == 0 && i + 1 < argc) event_type = argv[++i];
            else if (strcmp(argv[i], "--dry-run") == 0) dry_run = 1;
            else { fprintf(stderr, "Unknown or incomplete option: %s\n", argv[i]); return 1; }
        }
        recognition_result_t res;
        if (recognition_adapter_identify(&input, &res) != 0) {
            fprintf(stderr, "ERROR: recognition failed (%s)\n", res.reason[0] ? res.reason : "adapter_error");
            return 1;
        }
        if (!res.matched) {
            printf("NO_MATCH adapter=%s method=%s conf=%.2f qual=%.2f liveness=%d reason=%s\n",
                   res.adapter_name, res.method, res.confidence, res.quality_score, res.liveness_checked, res.reason);
            return 2;
        }
        if (!res.liveness_checked) {
            LOG_WARN(MOD, "liveness not verified (adapter=%s); do not treat mock output as biometric proof", res.adapter_name);
        }
        if (dry_run) {
            printf("MATCH_DRY_RUN student_id=%s adapter=%s method=%s conf=%.2f qual=%.2f liveness=%d\n",
                   res.student_id, res.adapter_name, res.method, res.confidence, res.quality_score, res.liveness_checked);
            return 0;
        }
        attendance_event_t ev;
        ssa_status_t st = attendance_manager_record(res.student_id, event_type, res.method, &ev);
        if (st != SSA_OK) { fprintf(stderr, "ERROR: attendance mark failed (%s)\n", ssa_status_str(st)); return 1; }
        printf("OK event_id=%s student_id=%s utc=%s type=%s method=%s liveness=%d sync_status=%s\n",
               ev.event_id, ev.student_id, ev.event_timestamp_utc, ev.event_type, ev.recognition_method,
               res.liveness_checked, ev.sync_status);
        return 0;
    }
    fprintf(stderr, "Unknown attendance subcommand: %s\n", sub);
    return 1;
}

static int parse_nonneg_int(const char *text, int max_val, int *out_val) {
    if (!text || text[0] == '\0' || !out_val) return -1;
    char *end = NULL;
    errno = 0;
    long val = strtol(text, &end, 10);
    if (errno != 0 || end == text || *end != '\0' || val < 0 || val > max_val) return -1;
    *out_val = (int)val;
    return 0;
}

static int cmd_sync(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "Usage: sync status | sync run [options]\n"); return 1; }
    if (strcmp(argv[1], "status") == 0) {
        sync_counts_t counts;
        ssa_status_t st = attendance_manager_get_sync_counts(&counts);
        if (st != SSA_OK) { fprintf(stderr, "ERROR: sync status failed (%s)\n", ssa_status_str(st)); return 1; }
        printf("pending=%d synced=%d failed=%d total=%d\n", counts.pending, counts.synced, counts.failed, counts.total);
        return 0;
    }
    if (strcmp(argv[1], "run") == 0) {
        sync_options_t opts;
        memset(&opts, 0, sizeof(opts));
        opts.api_key = getenv("SSA_API_KEY");
        opts.max_retries = 2;
        opts.backoff_base_sec = 1;
        opts.backoff_max_sec = 16;
        opts.batch_size = 25;
        opts.timeout_sec = 5;
        opts.sleep_enabled = 1;
        for (int i = 2; i < argc; i++) {
            if (strcmp(argv[i], "--max-retries") == 0 && i + 1 < argc) {
                if (parse_nonneg_int(argv[++i], 10, &opts.max_retries) != 0) { fprintf(stderr, "Invalid --max-retries\n"); return 1; }
            } else if (strcmp(argv[i], "--backoff-base") == 0 && i + 1 < argc) {
                if (parse_nonneg_int(argv[++i], 60, &opts.backoff_base_sec) != 0) { fprintf(stderr, "Invalid --backoff-base\n"); return 1; }
            } else if (strcmp(argv[i], "--backoff-max") == 0 && i + 1 < argc) {
                if (parse_nonneg_int(argv[++i], 300, &opts.backoff_max_sec) != 0) { fprintf(stderr, "Invalid --backoff-max\n"); return 1; }
            } else if (strcmp(argv[i], "--batch-size") == 0 && i + 1 < argc) {
                if (parse_nonneg_int(argv[++i], 100, &opts.batch_size) != 0 || opts.batch_size == 0) { fprintf(stderr, "Invalid --batch-size\n"); return 1; }
            } else if (strcmp(argv[i], "--timeout-sec") == 0 && i + 1 < argc) {
                if (parse_nonneg_int(argv[++i], 60, &opts.timeout_sec) != 0 || opts.timeout_sec == 0) { fprintf(stderr, "Invalid --timeout-sec\n"); return 1; }
            } else {
                fprintf(stderr, "Unknown or incomplete option: %s\n", argv[i]);
                return 1;
            }
        }
        sync_run_result_t res;
        ssa_status_t st = sync_manager_run(&opts, &res);
        printf("attempted=%d synced=%d failed=%d http=%d error=%s\n",
               res.attempted, res.synced, res.failed, res.last_http_status,
               res.last_error[0] ? res.last_error : "none");
        return st == SSA_OK ? 0 : 1;
    }
    fprintf(stderr, "Usage: sync status | sync run [options]\n");
    return 1;
}

int main(int argc, char **argv) {
    app_config_t cfg;
    char err[128] = {0};
    config_init_defaults(&cfg);
    if (config_parse_args(&cfg, argc, argv, err, (int)sizeof(err)) != 0) {
        fprintf(stderr, "config error: %s\n", err);
        config_print_usage(argv[0]);
        return 1;
    }
    if (cfg.show_help) { config_print_usage(argv[0]); return 0; }
    if (cfg.show_version) { printf("smart-school-attendance %s\n", SSA_VERSION); return 0; }

    log_set_level(cfg.log_level);
    struct utsname uts;
    const char *machine = uname(&uts) == 0 ? uts.machine : "unknown";
    LOG_INFO(MOD, "starting smart-school-attendance %s (device_id=%s, arch=%s, db=%s)",
             SSA_VERSION, cfg.device_id, machine, cfg.db_path);

    if (time_manager_init() != 0 || storage_sqlite_init(&cfg) != 0 || student_manager_init() != 0 ||
        recognition_adapter_init() != 0 || attendance_manager_init(&cfg) != 0 || sync_manager_init(&cfg) != 0) {
        LOG_ERROR(MOD, "initialization failed");
        sync_manager_shutdown(); attendance_manager_shutdown(); recognition_adapter_shutdown();
        student_manager_shutdown(); storage_sqlite_shutdown(); time_manager_shutdown();
        return 1;
    }

    int rc = 0;
    if (cfg.cmd_argc > 0) {
        const char *cmd = cfg.cmd_argv[0];
        if (strcmp(cmd, "student") == 0) rc = cmd_student(cfg.cmd_argc, cfg.cmd_argv);
        else if (strcmp(cmd, "attendance") == 0) rc = cmd_attendance(cfg.cmd_argc, cfg.cmd_argv);
        else if (strcmp(cmd, "sync") == 0) rc = cmd_sync(cfg.cmd_argc, cfg.cmd_argv);
        else { fprintf(stderr, "Unknown command: %s\n", cmd); config_print_usage(argv[0]); rc = 1; }
    } else {
        printf("SSA OK | version=%s | device_id=%s | arch=%s | storage=%s | recognition=%s\n",
               SSA_VERSION, cfg.device_id, machine, storage_sqlite_status(), recognition_adapter_name());
        if (cfg.self_check_only) LOG_INFO(MOD, "self-check completed");
    }

    sync_manager_shutdown(); attendance_manager_shutdown(); recognition_adapter_shutdown();
    student_manager_shutdown(); storage_sqlite_shutdown(); time_manager_shutdown();
    LOG_INFO(MOD, "clean shutdown complete");
    return rc;
}
