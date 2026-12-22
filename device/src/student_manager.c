#include "student_manager.h"
#include "log.h"
#include "storage_sqlite.h"
#include "time_manager.h"

#include <string.h>

static const char *MOD = "student_manager";

static int is_non_empty(const char *s) { return (s != NULL && s[0] != '\0'); }

static int copy_checked(char *dst, size_t dst_size, const char *src) {
    if (!dst || dst_size == 0) return -1;
    if (!src) { dst[0] = '\0'; return 0; }
    size_t len = strlen(src);
    if (len >= dst_size) return -1;
    memcpy(dst, src, len + 1);
    return 0;
}

int student_manager_init(void) {
    if (!storage_sqlite_is_open()) {
        LOG_ERROR(MOD, "storage_sqlite must be initialized before student_manager");
        return -1;
    }
    LOG_INFO(MOD, "initialized");
    return 0;
}

void student_manager_shutdown(void) { LOG_DEBUG(MOD, "shutdown"); }
const char *student_manager_status(void) { return storage_sqlite_is_open() ? "ready" : "unavailable"; }

ssa_status_t student_manager_register(const char *student_id, const char *display_name, const char *class_name, const char *admission_number) {
    if (!is_non_empty(student_id) || !is_non_empty(display_name) || !is_non_empty(class_name)) return SSA_ERR_INVALID;

    student_record_t rec;
    memset(&rec, 0, sizeof(rec));
    if (copy_checked(rec.student_id, sizeof(rec.student_id), student_id) != 0 ||
        copy_checked(rec.display_name, sizeof(rec.display_name), display_name) != 0 ||
        copy_checked(rec.class_name, sizeof(rec.class_name), class_name) != 0 ||
        copy_checked(rec.admission_number, sizeof(rec.admission_number), admission_number) != 0) {
        return SSA_ERR_INVALID;
    }
    rec.active_status = 1;

    int clock_valid = 0;
    if (time_manager_utc_now_iso(rec.created_at, sizeof(rec.created_at), &clock_valid) != 0) return SSA_ERR_SYSTEM;
    if (!clock_valid) LOG_WARN(MOD, "registering student with untrustworthy system clock (%s)", rec.created_at);
    copy_checked(rec.updated_at, sizeof(rec.updated_at), rec.created_at);

    ssa_status_t st = storage_student_insert(&rec);
    if (st == SSA_OK) LOG_INFO(MOD, "registered student_id=%s class=%s", rec.student_id, rec.class_name);
    else if (st == SSA_ERR_CONFLICT) LOG_WARN(MOD, "student_id already exists: %s", rec.student_id);
    return st;
}

ssa_status_t student_manager_get(const char *student_id, student_record_t *out_student) {
    if (!is_non_empty(student_id) || !out_student) return SSA_ERR_INVALID;
    return storage_student_get(student_id, out_student);
}

ssa_status_t student_manager_list(int include_inactive, student_record_t *out_items, size_t max_items, size_t *out_count) {
    if (!out_items || !out_count) return SSA_ERR_INVALID;
    return storage_student_list(include_inactive, out_items, max_items, out_count);
}

ssa_status_t student_manager_update(const char *student_id, const char *new_display_name, const char *new_class_name, const char *new_admission_number) {
    if (!is_non_empty(student_id)) return SSA_ERR_INVALID;
    student_record_t rec;
    ssa_status_t st = storage_student_get(student_id, &rec);
    if (st != SSA_OK) return st;

    if (new_display_name != NULL && (!is_non_empty(new_display_name) || copy_checked(rec.display_name, sizeof(rec.display_name), new_display_name) != 0)) return SSA_ERR_INVALID;
    if (new_class_name != NULL && (!is_non_empty(new_class_name) || copy_checked(rec.class_name, sizeof(rec.class_name), new_class_name) != 0)) return SSA_ERR_INVALID;
    if (new_admission_number != NULL && copy_checked(rec.admission_number, sizeof(rec.admission_number), new_admission_number) != 0) return SSA_ERR_INVALID;

    int clock_valid = 0;
    if (time_manager_utc_now_iso(rec.updated_at, sizeof(rec.updated_at), &clock_valid) != 0) return SSA_ERR_SYSTEM;
    st = storage_student_update(&rec);
    if (st == SSA_OK) LOG_INFO(MOD, "updated student_id=%s", student_id);
    return st;
}

ssa_status_t student_manager_set_active(const char *student_id, int active_status) {
    if (!is_non_empty(student_id)) return SSA_ERR_INVALID;
    char now_iso[SSA_TS_LEN];
    int clock_valid = 0;
    if (time_manager_utc_now_iso(now_iso, sizeof(now_iso), &clock_valid) != 0) return SSA_ERR_SYSTEM;
    ssa_status_t st = storage_student_set_active(student_id, active_status ? 1 : 0, now_iso);
    if (st == SSA_OK) LOG_INFO(MOD, "set student_id=%s active_status=%d", student_id, active_status ? 1 : 0);
    return st;
}
