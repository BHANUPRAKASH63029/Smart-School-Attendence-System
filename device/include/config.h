#ifndef SSA_CONFIG_H
#define SSA_CONFIG_H

#include "log.h"

#define SSA_VERSION "0.6.0-recognition-api"
#define SSA_MAX_STR 128

typedef struct {
    char device_id[SSA_MAX_STR];
    char db_path[SSA_MAX_STR];
    char server_url[SSA_MAX_STR];
    int duplicate_window_sec;
    log_level_t log_level;
    int self_check_only;
    int show_version;
    int show_help;
    int cmd_argc;
    char **cmd_argv;
} app_config_t;

void config_init_defaults(app_config_t *cfg);
int config_parse_args(app_config_t *cfg, int argc, char **argv, char *err_buf, int err_buf_size);
void config_print_usage(const char *prog_name);

#endif
