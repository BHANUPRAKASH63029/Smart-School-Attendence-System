#ifndef SSA_STORAGE_SQLITE_H
#define SSA_STORAGE_SQLITE_H

#include "config.h"
#include "models.h"
#include <stddef.h>

int storage_sqlite_init(const app_config_t *cfg);
void storage_sqlite_shutdown(void);
const char *storage_sqlite_status(void);
int storage_sqlite_is_open(void);

ssa_status_t storage_student_insert(const student_record_t *student);
ssa_status_t storage_student_get(const char *student_id, student_record_t *out_student);
ssa_status_t storage_student_list(int include_inactive, student_record_t *out_items, size_t max_items, size_t *out_count);
ssa_status_t storage_student_update(const student_record_t *student);
ssa_status_t storage_student_set_active(const char *student_id, int active_status, const char *updated_at_utc);

ssa_status_t storage_event_insert(const attendance_event_t *event);
ssa_status_t storage_event_find_recent(const char *student_id, const char *event_type, int64_t since_epoch_sec, int64_t up_to_epoch_sec, attendance_event_t *out_event, int *out_found);
ssa_status_t storage_event_list(const char *student_id_filter, size_t limit, attendance_event_t *out_items, size_t max_items, size_t *out_count);
ssa_status_t storage_event_list_unsynced(size_t limit, attendance_event_t *out_items, size_t max_items, size_t *out_count);
ssa_status_t storage_event_set_sync_status(const char *event_id, const char *sync_status, const char *last_error, int increment_attempts);
ssa_status_t storage_sync_get_counts(sync_counts_t *out_counts);

#endif
