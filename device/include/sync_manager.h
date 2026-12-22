#ifndef SSA_SYNC_MANAGER_H
#define SSA_SYNC_MANAGER_H

#include "config.h"
#include "models.h"
#include <stddef.h>

typedef struct {
    int attempted;
    int synced;
    int failed;
    int last_http_status;
    char last_error[SSA_ERR_MSG_LEN];
} sync_run_result_t;

typedef struct {
    const char *api_key;
    int max_retries;
    int backoff_base_sec;
    int backoff_max_sec;
    int batch_size;
    int timeout_sec;
    int sleep_enabled;
} sync_options_t;

int sync_manager_init(const app_config_t *cfg);
void sync_manager_shutdown(void);
const char *sync_manager_status(void);

int sync_parse_http_url(const char *url, char *host_buf, size_t host_size, int *out_port);
int sync_compute_backoff_sec(int attempt, int base_sec, int max_sec);
int sync_json_contains_ack_id(const char *json_body, const char *event_id);
ssa_status_t sync_build_batch_json(const attendance_event_t *events, size_t count, char *buf, size_t buf_size, size_t *out_len);
ssa_status_t sync_manager_run(const sync_options_t *opts, sync_run_result_t *out_result);

#endif
