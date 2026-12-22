#ifndef SSA_MODELS_H
#define SSA_MODELS_H

#include "config.h"
#include <stdint.h>

#define SSA_UUID_LEN        37
#define SSA_TS_LEN          32
#define SSA_EVENT_TYPE_LEN  16
#define SSA_METHOD_LEN      24
#define SSA_SYNC_STATUS_LEN 16
#define SSA_ERR_MSG_LEN     160

typedef enum {
    SSA_OK            =  0,
    SSA_ERR_INVALID   = -1,
    SSA_ERR_NOT_FOUND = -2,
    SSA_ERR_CONFLICT  = -3,
    SSA_ERR_INACTIVE  = -4,
    SSA_ERR_DUPLICATE = -5,
    SSA_ERR_DB        = -6,
    SSA_ERR_SYSTEM    = -7
} ssa_status_t;

typedef struct {
    char student_id[SSA_MAX_STR];
    char admission_number[SSA_MAX_STR];
    char display_name[SSA_MAX_STR];
    char class_name[SSA_MAX_STR];
    int active_status;
    char created_at[SSA_TS_LEN];
    char updated_at[SSA_TS_LEN];
} student_record_t;

typedef struct {
    char event_id[SSA_UUID_LEN];
    char student_id[SSA_MAX_STR];
    char event_timestamp_utc[SSA_TS_LEN];
    int64_t event_epoch_sec;
    char event_type[SSA_EVENT_TYPE_LEN];
    char recognition_method[SSA_METHOD_LEN];
    char device_id[SSA_MAX_STR];
    char sync_status[SSA_SYNC_STATUS_LEN];
    int sync_attempts;
    char last_error[SSA_ERR_MSG_LEN];
    char created_at[SSA_TS_LEN];
} attendance_event_t;

typedef struct {
    int pending;
    int synced;
    int failed;
    int total;
} sync_counts_t;

const char *ssa_status_str(ssa_status_t status);

#endif
