#include "config.h"

#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int copy_str(char *dst, size_t dst_size, const char *src) {
    if (!dst || !src || dst_size == 0) return -1;
    size_t len = strlen(src);
    if (len >= dst_size) return -1;
    memcpy(dst, src, len + 1);
    return 0;
}

static int parse_positive_int(const char *text, int *out_val) {
    if (!text || text[0] == '\0' || !out_val) return -1;
    char *end = NULL;
    errno = 0;
    long val = strtol(text, &end, 10);
    if (errno != 0 || end == text || *end != '\0' || val < 0 || val > INT_MAX) return -1;
    *out_val = (int)val;
    return 0;
}

void config_init_defaults(app_config_t *cfg) {
    if (!cfg) return;
    memset(cfg, 0, sizeof(*cfg));
    copy_str(cfg->device_id, sizeof(cfg->device_id), "terminal-dev-01");
    copy_str(cfg->db_path, sizeof(cfg->db_path), "data/db/attendance.db");
    copy_str(cfg->server_url, sizeof(cfg->server_url), "http://10.0.2.2:8000");
    cfg->duplicate_window_sec = 300;
    cfg->log_level = LOG_LEVEL_INFO;
}

int config_parse_args(app_config_t *cfg, int argc, char **argv, char *err_buf, int err_buf_size) {
    if (!cfg || !argv) return -1;
    for (int i = 1; i < argc; i++) {
        const char *arg = argv[i];
        if (strcmp(arg, "--help") == 0 || strcmp(arg, "-h") == 0) {
            cfg->show_help = 1;
        } else if (strcmp(arg, "--version") == 0) {
            cfg->show_version = 1;
        } else if (strcmp(arg, "--self-check") == 0) {
            cfg->self_check_only = 1;
        } else if (strcmp(arg, "--device-id") == 0) {
            if (i + 1 >= argc || copy_str(cfg->device_id, sizeof(cfg->device_id), argv[++i]) != 0) {
                snprintf(err_buf, (size_t)err_buf_size, "Invalid or missing value for --device-id");
                return -1;
            }
        } else if (strcmp(arg, "--db-path") == 0) {
            if (i + 1 >= argc || copy_str(cfg->db_path, sizeof(cfg->db_path), argv[++i]) != 0) {
                snprintf(err_buf, (size_t)err_buf_size, "Invalid or missing value for --db-path");
                return -1;
            }
        } else if (strcmp(arg, "--server-url") == 0) {
            if (i + 1 >= argc || copy_str(cfg->server_url, sizeof(cfg->server_url), argv[++i]) != 0) {
                snprintf(err_buf, (size_t)err_buf_size, "Invalid or missing value for --server-url");
                return -1;
            }
        } else if (strcmp(arg, "--dup-window") == 0) {
            if (i + 1 >= argc || parse_positive_int(argv[++i], &cfg->duplicate_window_sec) != 0) {
                snprintf(err_buf, (size_t)err_buf_size, "Invalid value for --dup-window (expected integer >= 0)");
                return -1;
            }
        } else if (strcmp(arg, "--log-level") == 0) {
            if (i + 1 >= argc || log_parse_level(argv[++i], &cfg->log_level) != 0) {
                snprintf(err_buf, (size_t)err_buf_size, "Invalid value for --log-level (debug|info|warn|error)");
                return -1;
            }
        } else if (arg[0] != '-') {
            cfg->cmd_argc = argc - i;
            cfg->cmd_argv = &argv[i];
            return 0;
        } else {
            snprintf(err_buf, (size_t)err_buf_size, "Unknown option: %s", arg);
            return -1;
        }
    }
    return 0;
}

void config_print_usage(const char *prog_name) {
    printf(
        "Usage: %s [global options] [command]\n"
        "\n"
        "Global options:\n"
        "  --device-id <id>       Stable device identifier (default: terminal-dev-01)\n"
        "  --db-path <path>       SQLite database path (default: data/db/attendance.db)\n"
        "  --server-url <url>     Backend API base URL (default: http://10.0.2.2:8000)\n"
        "  --dup-window <sec>     Duplicate suppression window in seconds (default: 300)\n"
        "  --log-level <level>    debug | info | warn | error (default: info)\n"
        "  --self-check           Initialize modules, print status, and exit 0\n"
        "  --version              Print application version and exit\n"
        "  -h, --help             Show this help text\n"
        "\n"
        "Commands:\n"
        "  student add --id <id> --name <name> --class <class> [--admission <num>]\n"
        "  student list [--all]\n"
        "  student update --id <id> [--name <name>] [--class <class>] [--admission <num>]\n"
        "  student deactivate --id <id>\n"
        "  student activate --id <id>\n"
        "  attendance mark --student-id <id> [--type check_in|check_out] [--method manual_id|teacher_confirm|rfid|mock]\n"
        "  attendance list [--limit <n>]\n"
        "  attendance history --student-id <id> [--limit <n>]\n"
        "  attendance recognize [--input <file>] [--student-id <id>] [--confidence <0..1>] [--quality <0..1>] [--min-confidence <0..1>] [--min-quality <0..1>] [--type check_in|check_out] [--dry-run]\n"
        "  sync status\n"
        "  sync run [--max-retries <n>] [--backoff-base <sec>] [--backoff-max <sec>] [--batch-size <n>] [--timeout-sec <sec>]\n",
        prog_name ? prog_name : "attendance-app"
    );
}
