#include "attendance_manager.h"
#include "log.h"

static const char *MOD = "attendance_manager";

int attendance_manager_init(const app_config_t *cfg) {
    if (!cfg) {
        return -1;
    }
    LOG_INFO(MOD, "stub initialized (dup_window_sec=%d; rules added in Phase 3)",
             cfg->duplicate_window_sec);
    return 0;
}

void attendance_manager_shutdown(void) {
    LOG_DEBUG(MOD, "shutdown");
}

const char *attendance_manager_status(void) {
    return "stub-ready";
}
