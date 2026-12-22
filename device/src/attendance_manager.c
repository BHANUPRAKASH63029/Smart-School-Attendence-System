#include "attendance_manager.h"
#include "log.h"
#include "storage_sqlite.h"
#include "student_manager.h"
#include "time_manager.h"

#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static const char *MOD = "attendance_manager";
static char g_device_id[SSA_MAX_STR] = "terminal-dev-01";
static int g_dup_window_sec = 300;
static int g_initialized = 0;

static int is_valid_event_type(const char *t) {
    return t && (strcmp(t, "check_in") == 0 || strcmp(t, "check_out") == 0);
}

static int is_valid_method(const char *m) {
    return m && (strcmp(m, "manual_id") == 0 || strcmp(m, "teacher_confirm") == 0 ||
                 strcmp(m, "rfid") == 0 || strcmp(m, "mock") == 0);
}

ssa_status_t attendance_generate_uuid_v4(char out_uuid[SSA_UUID_LEN]) {
    if (!out_uuid) return SSA_ERR_INVALID;
    unsigned char b[16];
    int fd = open("/dev/urandom", O_RDONLY);
    if (fd < 0) {
        LOG_ERROR(MOD, "failed to open /dev/urandom for UUID generation");
        return SSA_ERR_SYSTEM;
    }
    size_t total = 0;
    while (total < sizeof(b)) {
        ssize_t n = read(fd, b + total, sizeof(b) - total);
        if (n <= 0) { close(fd); LOG_ERROR(MOD, "failed reading /dev/urandom"); return SSA_ERR_SYSTEM; }
        total += (size_t)n;
    }
    close(fd);
    b[6] = (unsigned char)((b[6] & 0x0FU) | 0x40U);
    b[8] = (unsigned char)((b[8] & 0x3FU) | 0x80U);
    snprintf(out_uuid, SSA_UUID_LEN,
             "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x",
             b[0], b[1], b[2], b[3], b[4], b[5], b[6], b[7],
             b[8], b[9], b[10], b[11], b[12], b[13], b[14], b[15]);
    return SSA_OK;
}

int attendance_manager_init(const app_config_t *cfg) {
    if (!cfg || !storage_sqlite_is_open()) {
        LOG_ERROR(MOD, "invalid config or closed database");
        return -1;
    }
    snprintf(g_device_id, sizeof(g_device_id), "%s", cfg->device_id);
    g_dup_window_sec = cfg->duplicate_window_sec;
    g_initialized = 1;
    LOG_INFO(MOD, "initialized (device_id=%s, dup_window_sec=%d)", g_device_id, g_dup_window_sec);
    return 0;
}

void attendance_manager_shutdown(void) { g_initialized = 0; LOG_DEBUG(MOD, "shutdown"); }
const char *attendance_manager_status(void) { return g_initialized ? "ready" : "uninitialized"; }

ssa_status_t attendance_manager_record_at(const char *student_id, const char *event_type, const char *recognition_method, int64_t event_epoch_sec, attendance_event_t *out_event) {
    if (!g_initialized) return SSA_ERR_DB;
    if (!student_id || student_id[0] == '\0' || strlen(student_id) >= SSA_MAX_STR) return SSA_ERR_INVALID;
    if (!is_valid_event_type(event_type) || !is_valid_method(recognition_method)) return SSA_ERR_INVALID;

    student_record_t student;
    ssa_status_t st = student_manager_get(student_id, &student);
    if (st == SSA_ERR_NOT_FOUND) { LOG_WARN(MOD, "rejected unknown student_id=%s", student_id); return SSA_ERR_NOT_FOUND; }
    if (st != SSA_OK) return st;
    if (!student.active_status) { LOG_WARN(MOD, "rejected inactive student_id=%s", student_id); return SSA_ERR_INACTIVE; }

    if (g_dup_window_sec > 0) {
        attendance_event_t recent;
        int found = 0;
        st = storage_event_find_recent(student_id, event_type,
                                       event_epoch_sec - (int64_t)g_dup_window_sec,
                                       event_epoch_sec, &recent, &found);
        if (st != SSA_OK) return st;
        if (found) {
            LOG_WARN(MOD, "suppressed duplicate event student_id=%s type=%s (prev=%s at %s)",
                     student_id, event_type, recent.event_id, recent.event_timestamp_utc);
            return SSA_ERR_DUPLICATE;
        }
    }

    attendance_event_t ev;
    memset(&ev, 0, sizeof(ev));
    st = attendance_generate_uuid_v4(ev.event_id);
    if (st != SSA_OK) return st;
    snprintf(ev.student_id, sizeof(ev.student_id), "%s", student_id);
    ev.event_epoch_sec = event_epoch_sec;
    if (time_manager_format_utc_iso((time_t)event_epoch_sec, ev.event_timestamp_utc, sizeof(ev.event_timestamp_utc)) != 0) return SSA_ERR_SYSTEM;
    if (!time_manager_is_epoch_valid((time_t)event_epoch_sec)) LOG_WARN(MOD, "recording event with untrustworthy system clock (%s)", ev.event_timestamp_utc);

    snprintf(ev.event_type, sizeof(ev.event_type), "%s", event_type);
    snprintf(ev.recognition_method, sizeof(ev.recognition_method), "%s", recognition_method);
    snprintf(ev.device_id, sizeof(ev.device_id), "%s", g_device_id);
    snprintf(ev.sync_status, sizeof(ev.sync_status), "pending");
    snprintf(ev.created_at, sizeof(ev.created_at), "%s", ev.event_timestamp_utc);

    st = storage_event_insert(&ev);
    if (st != SSA_OK) return st;
    LOG_INFO(MOD, "recorded event_id=%s student_id=%s type=%s method=%s status=pending",
             ev.event_id, ev.student_id, ev.event_type, ev.recognition_method);
    if (out_event) *out_event = ev;
    return SSA_OK;
}

ssa_status_t attendance_manager_record(const char *student_id, const char *event_type, const char *recognition_method, attendance_event_t *out_event) {
    time_t now = time(NULL);
    if (now == (time_t)-1) return SSA_ERR_SYSTEM;
    return attendance_manager_record_at(student_id, event_type, recognition_method, (int64_t)now, out_event);
}

ssa_status_t attendance_manager_list(const char *student_id_filter, size_t limit, attendance_event_t *out_items, size_t max_items, size_t *out_count) {
    return storage_event_list(student_id_filter, limit, out_items, max_items, out_count);
}

ssa_status_t attendance_manager_get_sync_counts(sync_counts_t *out_counts) {
    return storage_sync_get_counts(out_counts);
}
