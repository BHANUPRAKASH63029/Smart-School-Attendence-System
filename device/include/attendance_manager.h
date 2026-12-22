#ifndef SSA_ATTENDANCE_MANAGER_H
#define SSA_ATTENDANCE_MANAGER_H

#include "config.h"
#include "models.h"
#include <stddef.h>
#include <stdint.h>

int attendance_manager_init(const app_config_t *cfg);
void attendance_manager_shutdown(void);
const char *attendance_manager_status(void);

ssa_status_t attendance_generate_uuid_v4(char out_uuid[SSA_UUID_LEN]);
ssa_status_t attendance_manager_record(const char *student_id, const char *event_type, const char *recognition_method, attendance_event_t *out_event);
ssa_status_t attendance_manager_record_at(const char *student_id, const char *event_type, const char *recognition_method, int64_t event_epoch_sec, attendance_event_t *out_event);
ssa_status_t attendance_manager_list(const char *student_id_filter, size_t limit, attendance_event_t *out_items, size_t max_items, size_t *out_count);
ssa_status_t attendance_manager_get_sync_counts(sync_counts_t *out_counts);

#endif
