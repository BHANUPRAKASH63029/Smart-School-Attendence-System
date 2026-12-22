#include "storage_sqlite.h"
#include "log.h"
#include "time_manager.h"
#include "sqlite3.h"

#include <stdio.h>
#include <string.h>

static const char *MOD = "storage_sqlite";
static sqlite3 *g_db = NULL;

const char *ssa_status_str(ssa_status_t status) {
    switch (status) {
        case SSA_OK:            return "ok";
        case SSA_ERR_INVALID:   return "invalid_input";
        case SSA_ERR_NOT_FOUND: return "not_found";
        case SSA_ERR_CONFLICT:  return "conflict";
        case SSA_ERR_INACTIVE:  return "inactive_student";
        case SSA_ERR_DUPLICATE: return "duplicate_event";
        case SSA_ERR_DB:        return "database_error";
        case SSA_ERR_SYSTEM:    return "system_error";
        default:                return "unknown_error";
    }
}

static void copy_col_text(sqlite3_stmt *stmt, int col, char *dst, size_t dst_size) {
    if (!dst || dst_size == 0) return;
    const unsigned char *txt = sqlite3_column_text(stmt, col);
    if (!txt) { dst[0] = '\0'; return; }
    snprintf(dst, dst_size, "%s", (const char *)txt);
}

static int exec_sql(const char *sql) {
    char *err = NULL;
    if (sqlite3_exec(g_db, sql, NULL, NULL, &err) != SQLITE_OK) {
        LOG_ERROR(MOD, "SQL error: %s", err ? err : sqlite3_errmsg(g_db));
        sqlite3_free(err);
        return -1;
    }
    return 0;
}

static int run_migrations(void) {
    const char *schema_sql =
        "BEGIN IMMEDIATE;"
        "CREATE TABLE IF NOT EXISTS schema_migrations ("
        "  version INTEGER PRIMARY KEY,"
        "  applied_at TEXT NOT NULL"
        ");"
        "CREATE TABLE IF NOT EXISTS students ("
        "  student_id TEXT PRIMARY KEY,"
        "  admission_number TEXT,"
        "  display_name TEXT NOT NULL,"
        "  class_name TEXT NOT NULL,"
        "  active_status INTEGER NOT NULL DEFAULT 1 CHECK (active_status IN (0, 1)),"
        "  created_at TEXT NOT NULL,"
        "  updated_at TEXT NOT NULL"
        ");"
        "CREATE TABLE IF NOT EXISTS attendance_events ("
        "  event_id TEXT PRIMARY KEY,"
        "  student_id TEXT NOT NULL REFERENCES students(student_id),"
        "  event_timestamp_utc TEXT NOT NULL,"
        "  event_epoch_sec INTEGER NOT NULL,"
        "  event_type TEXT NOT NULL,"
        "  recognition_method TEXT NOT NULL,"
        "  device_id TEXT NOT NULL,"
        "  sync_status TEXT NOT NULL DEFAULT 'pending' "
        "    CHECK (sync_status IN ('pending', 'synced', 'failed')),"
        "  sync_attempts INTEGER NOT NULL DEFAULT 0,"
        "  last_error TEXT,"
        "  created_at TEXT NOT NULL"
        ");"
        "CREATE INDEX IF NOT EXISTS idx_events_student_epoch "
        "  ON attendance_events(student_id, event_epoch_sec DESC);"
        "CREATE INDEX IF NOT EXISTS idx_events_sync_status "
        "  ON attendance_events(sync_status);"
        "COMMIT;";
    if (exec_sql(schema_sql) != 0) {
        exec_sql("ROLLBACK;");
        return -1;
    }

    char now_iso[SSA_TS_LEN];
    int valid = 0;
    if (time_manager_utc_now_iso(now_iso, sizeof(now_iso), &valid) != 0) {
        snprintf(now_iso, sizeof(now_iso), "1970-01-01T00:00:00Z");
    }
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(g_db, "INSERT OR IGNORE INTO schema_migrations(version, applied_at) VALUES (1, ?1);", -1, &stmt, NULL) != SQLITE_OK) {
        LOG_ERROR(MOD, "prepare migration failed: %s", sqlite3_errmsg(g_db));
        return -1;
    }
    sqlite3_bind_text(stmt, 1, now_iso, -1, SQLITE_TRANSIENT);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE ? 0 : -1;
}

int storage_sqlite_init(const app_config_t *cfg) {
    if (!cfg || cfg->db_path[0] == '\0') return -1;
    if (g_db != NULL) storage_sqlite_shutdown();

    if (sqlite3_open_v2(cfg->db_path, &g_db, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, NULL) != SQLITE_OK) {
        LOG_ERROR(MOD, "failed to open SQLite DB '%s': %s", cfg->db_path, g_db ? sqlite3_errmsg(g_db) : "oom");
        if (g_db) { sqlite3_close(g_db); g_db = NULL; }
        return -1;
    }
    sqlite3_busy_timeout(g_db, 5000);
    /* DELETE journal + FULL sync flushes every commit directly to the single DB file. */
    if (exec_sql("PRAGMA foreign_keys = ON;") != 0 ||
        exec_sql("PRAGMA journal_mode = DELETE;") != 0 ||
        exec_sql("PRAGMA synchronous = FULL;") != 0 ||
        run_migrations() != 0) {
        storage_sqlite_shutdown();
        return -1;
    }
    LOG_INFO(MOD, "initialized (db_path=%s, sqlite=%s, sync=FULL)", cfg->db_path, sqlite3_libversion());
    return 0;
}

void storage_sqlite_shutdown(void) {
    if (g_db != NULL) { sqlite3_close(g_db); g_db = NULL; }
}

const char *storage_sqlite_status(void) { return g_db != NULL ? "ready" : "closed"; }
int storage_sqlite_is_open(void) { return g_db != NULL ? 1 : 0; }

ssa_status_t storage_student_insert(const student_record_t *student) {
    if (!g_db || !student) return SSA_ERR_DB;
    const char *sql =
        "INSERT INTO students (student_id, admission_number, display_name, class_name, active_status, created_at, updated_at) "
        "VALUES (?1, NULLIF(?2, ''), ?3, ?4, ?5, ?6, ?7);";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, NULL) != SQLITE_OK) return SSA_ERR_DB;
    sqlite3_bind_text(stmt, 1, student->student_id, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, student->admission_number, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 3, student->display_name, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 4, student->class_name, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(stmt, 5, student->active_status ? 1 : 0);
    sqlite3_bind_text(stmt, 6, student->created_at, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 7, student->updated_at, -1, SQLITE_TRANSIENT);
    int rc = sqlite3_step(stmt);
    int ext_rc = sqlite3_extended_errcode(g_db);
    sqlite3_finalize(stmt);
    if (rc == SQLITE_DONE) return SSA_OK;
    if (ext_rc == SQLITE_CONSTRAINT_PRIMARYKEY || ext_rc == SQLITE_CONSTRAINT_UNIQUE) return SSA_ERR_CONFLICT;
    LOG_ERROR(MOD, "student insert failed: %s", sqlite3_errmsg(g_db));
    return SSA_ERR_DB;
}

static void read_student_row(sqlite3_stmt *stmt, student_record_t *r) {
    memset(r, 0, sizeof(*r));
    copy_col_text(stmt, 0, r->student_id, sizeof(r->student_id));
    copy_col_text(stmt, 1, r->admission_number, sizeof(r->admission_number));
    copy_col_text(stmt, 2, r->display_name, sizeof(r->display_name));
    copy_col_text(stmt, 3, r->class_name, sizeof(r->class_name));
    r->active_status = sqlite3_column_int(stmt, 4);
    copy_col_text(stmt, 5, r->created_at, sizeof(r->created_at));
    copy_col_text(stmt, 6, r->updated_at, sizeof(r->updated_at));
}

ssa_status_t storage_student_get(const char *student_id, student_record_t *out_student) {
    if (!g_db || !student_id || !out_student) return SSA_ERR_DB;
    const char *sql =
        "SELECT student_id, COALESCE(admission_number, ''), display_name, class_name, active_status, created_at, updated_at "
        "FROM students WHERE student_id = ?1;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, NULL) != SQLITE_OK) return SSA_ERR_DB;
    sqlite3_bind_text(stmt, 1, student_id, -1, SQLITE_TRANSIENT);
    int rc = sqlite3_step(stmt);
    if (rc == SQLITE_ROW) { read_student_row(stmt, out_student); sqlite3_finalize(stmt); return SSA_OK; }
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE ? SSA_ERR_NOT_FOUND : SSA_ERR_DB;
}

ssa_status_t storage_student_list(int include_inactive, student_record_t *out_items, size_t max_items, size_t *out_count) {
    if (!g_db || !out_items || !out_count) return SSA_ERR_DB;
    *out_count = 0;
    const char *sql = include_inactive
        ? "SELECT student_id, COALESCE(admission_number, ''), display_name, class_name, active_status, created_at, updated_at FROM students ORDER BY student_id ASC;"
        : "SELECT student_id, COALESCE(admission_number, ''), display_name, class_name, active_status, created_at, updated_at FROM students WHERE active_status = 1 ORDER BY student_id ASC;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, NULL) != SQLITE_OK) return SSA_ERR_DB;
    size_t idx = 0;
    int rc = SQLITE_OK;
    while (idx < max_items && (rc = sqlite3_step(stmt)) == SQLITE_ROW) read_student_row(stmt, &out_items[idx++]);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE && rc != SQLITE_ROW && idx < max_items) return SSA_ERR_DB;
    *out_count = idx;
    return SSA_OK;
}

ssa_status_t storage_student_update(const student_record_t *student) {
    if (!g_db || !student) return SSA_ERR_DB;
    const char *sql =
        "UPDATE students SET admission_number = NULLIF(?2, ''), display_name = ?3, class_name = ?4, updated_at = ?5 "
        "WHERE student_id = ?1;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, NULL) != SQLITE_OK) return SSA_ERR_DB;
    sqlite3_bind_text(stmt, 1, student->student_id, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, student->admission_number, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 3, student->display_name, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 4, student->class_name, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 5, student->updated_at, -1, SQLITE_TRANSIENT);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) return SSA_ERR_DB;
    return sqlite3_changes(g_db) > 0 ? SSA_OK : SSA_ERR_NOT_FOUND;
}

ssa_status_t storage_student_set_active(const char *student_id, int active_status, const char *updated_at_utc) {
    if (!g_db || !student_id || !updated_at_utc) return SSA_ERR_DB;
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(g_db, "UPDATE students SET active_status = ?2, updated_at = ?3 WHERE student_id = ?1;", -1, &stmt, NULL) != SQLITE_OK) return SSA_ERR_DB;
    sqlite3_bind_text(stmt, 1, student_id, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(stmt, 2, active_status ? 1 : 0);
    sqlite3_bind_text(stmt, 3, updated_at_utc, -1, SQLITE_TRANSIENT);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) return SSA_ERR_DB;
    return sqlite3_changes(g_db) > 0 ? SSA_OK : SSA_ERR_NOT_FOUND;
}

static void read_event_row(sqlite3_stmt *stmt, attendance_event_t *ev) {
    memset(ev, 0, sizeof(*ev));
    copy_col_text(stmt, 0, ev->event_id, sizeof(ev->event_id));
    copy_col_text(stmt, 1, ev->student_id, sizeof(ev->student_id));
    copy_col_text(stmt, 2, ev->event_timestamp_utc, sizeof(ev->event_timestamp_utc));
    ev->event_epoch_sec = sqlite3_column_int64(stmt, 3);
    copy_col_text(stmt, 4, ev->event_type, sizeof(ev->event_type));
    copy_col_text(stmt, 5, ev->recognition_method, sizeof(ev->recognition_method));
    copy_col_text(stmt, 6, ev->device_id, sizeof(ev->device_id));
    copy_col_text(stmt, 7, ev->sync_status, sizeof(ev->sync_status));
    ev->sync_attempts = sqlite3_column_int(stmt, 8);
    copy_col_text(stmt, 9, ev->last_error, sizeof(ev->last_error));
    copy_col_text(stmt, 10, ev->created_at, sizeof(ev->created_at));
}

ssa_status_t storage_event_insert(const attendance_event_t *ev) {
    if (!g_db || !ev) return SSA_ERR_DB;
    const char *sql =
        "INSERT INTO attendance_events "
        "(event_id, student_id, event_timestamp_utc, event_epoch_sec, event_type, "
        "recognition_method, device_id, sync_status, sync_attempts, last_error, created_at) "
        "VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, NULLIF(?10, ''), ?11);";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, NULL) != SQLITE_OK) return SSA_ERR_DB;
    sqlite3_bind_text(stmt, 1, ev->event_id, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, ev->student_id, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 3, ev->event_timestamp_utc, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(stmt, 4, ev->event_epoch_sec);
    sqlite3_bind_text(stmt, 5, ev->event_type, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 6, ev->recognition_method, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 7, ev->device_id, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 8, ev->sync_status, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(stmt, 9, ev->sync_attempts);
    sqlite3_bind_text(stmt, 10, ev->last_error, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 11, ev->created_at, -1, SQLITE_TRANSIENT);
    int rc = sqlite3_step(stmt);
    int ext_rc = sqlite3_extended_errcode(g_db);
    sqlite3_finalize(stmt);
    if (rc == SQLITE_DONE) return SSA_OK;
    if (ext_rc == SQLITE_CONSTRAINT_PRIMARYKEY || ext_rc == SQLITE_CONSTRAINT_UNIQUE) return SSA_ERR_CONFLICT;
    if (ext_rc == SQLITE_CONSTRAINT_FOREIGNKEY) return SSA_ERR_NOT_FOUND;
    LOG_ERROR(MOD, "event insert failed: %s", sqlite3_errmsg(g_db));
    return SSA_ERR_DB;
}

ssa_status_t storage_event_find_recent(const char *student_id, const char *event_type, int64_t since_epoch_sec, int64_t up_to_epoch_sec, attendance_event_t *out_event, int *out_found) {
    if (!g_db || !student_id || !event_type || !out_found) return SSA_ERR_DB;
    *out_found = 0;
    const char *sql =
        "SELECT event_id, student_id, event_timestamp_utc, event_epoch_sec, event_type, "
        "recognition_method, device_id, sync_status, sync_attempts, COALESCE(last_error, ''), created_at "
        "FROM attendance_events WHERE student_id = ?1 AND event_type = ?2 "
        "AND event_epoch_sec > ?3 AND event_epoch_sec <= ?4 "
        "ORDER BY event_epoch_sec DESC LIMIT 1;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, NULL) != SQLITE_OK) return SSA_ERR_DB;
    sqlite3_bind_text(stmt, 1, student_id, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, event_type, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(stmt, 3, since_epoch_sec);
    sqlite3_bind_int64(stmt, 4, up_to_epoch_sec);
    int rc = sqlite3_step(stmt);
    if (rc == SQLITE_ROW) { if (out_event) read_event_row(stmt, out_event); *out_found = 1; sqlite3_finalize(stmt); return SSA_OK; }
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE ? SSA_OK : SSA_ERR_DB;
}

ssa_status_t storage_event_list(const char *student_id_filter, size_t limit, attendance_event_t *out_items, size_t max_items, size_t *out_count) {
    if (!g_db || !out_items || !out_count) return SSA_ERR_DB;
    *out_count = 0;
    if (limit == 0 || limit > max_items) limit = max_items;
    const char *sql = (student_id_filter && student_id_filter[0] != '\0')
        ? "SELECT event_id, student_id, event_timestamp_utc, event_epoch_sec, event_type, recognition_method, device_id, sync_status, sync_attempts, COALESCE(last_error, ''), created_at FROM attendance_events WHERE student_id = ?1 ORDER BY event_epoch_sec DESC, created_at DESC LIMIT ?2;"
        : "SELECT event_id, student_id, event_timestamp_utc, event_epoch_sec, event_type, recognition_method, device_id, sync_status, sync_attempts, COALESCE(last_error, ''), created_at FROM attendance_events ORDER BY event_epoch_sec DESC, created_at DESC LIMIT ?1;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, NULL) != SQLITE_OK) return SSA_ERR_DB;
    if (student_id_filter && student_id_filter[0] != '\0') {
        sqlite3_bind_text(stmt, 1, student_id_filter, -1, SQLITE_TRANSIENT);
        sqlite3_bind_int64(stmt, 2, (sqlite3_int64)limit);
    } else {
        sqlite3_bind_int64(stmt, 1, (sqlite3_int64)limit);
    }
    size_t idx = 0;
    int rc = SQLITE_OK;
    while (idx < max_items && (rc = sqlite3_step(stmt)) == SQLITE_ROW) read_event_row(stmt, &out_items[idx++]);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE && rc != SQLITE_ROW && idx < max_items) return SSA_ERR_DB;
    *out_count = idx;
    return SSA_OK;
}

ssa_status_t storage_event_set_sync_status(const char *event_id, const char *sync_status, const char *last_error, int increment_attempts) {
    if (!g_db || !event_id || !sync_status) return SSA_ERR_INVALID;
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(g_db, "UPDATE attendance_events SET sync_status = ?2, last_error = NULLIF(?3, ''), sync_attempts = sync_attempts + ?4 WHERE event_id = ?1;", -1, &stmt, NULL) != SQLITE_OK) return SSA_ERR_DB;
    sqlite3_bind_text(stmt, 1, event_id, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, sync_status, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 3, last_error ? last_error : "", -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(stmt, 4, increment_attempts ? 1 : 0);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) return SSA_ERR_DB;
    return sqlite3_changes(g_db) > 0 ? SSA_OK : SSA_ERR_NOT_FOUND;
}

ssa_status_t storage_sync_get_counts(sync_counts_t *out_counts) {
    if (!g_db || !out_counts) return SSA_ERR_DB;
    memset(out_counts, 0, sizeof(*out_counts));
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(g_db, "SELECT sync_status, COUNT(*) FROM attendance_events GROUP BY sync_status;", -1, &stmt, NULL) != SQLITE_OK) return SSA_ERR_DB;
    int rc = SQLITE_OK;
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
        const unsigned char *s = sqlite3_column_text(stmt, 0);
        int c = sqlite3_column_int(stmt, 1);
        if (!s) continue;
        if (strcmp((const char *)s, "pending") == 0) out_counts->pending = c;
        else if (strcmp((const char *)s, "synced") == 0) out_counts->synced = c;
        else if (strcmp((const char *)s, "failed") == 0) out_counts->failed = c;
        out_counts->total += c;
    }
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE ? SSA_OK : SSA_ERR_DB;
}

ssa_status_t storage_event_list_unsynced(size_t limit, attendance_event_t *out_items, size_t max_items, size_t *out_count) {
    if (!g_db || !out_items || !out_count) return SSA_ERR_DB;
    *out_count = 0;
    if (limit == 0 || limit > max_items) limit = max_items;
    const char *sql =
        "SELECT event_id, student_id, event_timestamp_utc, event_epoch_sec, event_type, "
        "recognition_method, device_id, sync_status, sync_attempts, COALESCE(last_error, ''), created_at "
        "FROM attendance_events WHERE sync_status IN ('pending', 'failed') "
        "ORDER BY event_epoch_sec ASC, created_at ASC LIMIT ?1;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, NULL) != SQLITE_OK) return SSA_ERR_DB;
    sqlite3_bind_int64(stmt, 1, (sqlite3_int64)limit);
    size_t idx = 0;
    int rc = SQLITE_OK;
    while (idx < max_items && (rc = sqlite3_step(stmt)) == SQLITE_ROW) read_event_row(stmt, &out_items[idx++]);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE && rc != SQLITE_ROW && idx < max_items) return SSA_ERR_DB;
    *out_count = idx;
    return SSA_OK;
}
