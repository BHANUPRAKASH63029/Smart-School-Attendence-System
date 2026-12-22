#include "storage_sqlite.h"
#include "log.h"

static const char *MOD = "storage_sqlite";

int storage_sqlite_init(const app_config_t *cfg) {
    if (!cfg) {
        return -1;
    }
    LOG_INFO(MOD, "stub initialized (db_path=%s; real SQLite added in Phase 3)", cfg->db_path);
    return 0;
}

void storage_sqlite_shutdown(void) {
    LOG_DEBUG(MOD, "shutdown");
}

const char *storage_sqlite_status(void) {
    return "stub-ready";
}
