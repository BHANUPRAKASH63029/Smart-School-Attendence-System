#include "sync_manager.h"
#include "log.h"

static const char *MOD = "sync_manager";

int sync_manager_init(const app_config_t *cfg) {
    if (!cfg) {
        return -1;
    }
    LOG_INFO(MOD, "stub initialized (server_url=%s; retry sync added in Phase 4)",
             cfg->server_url);
    return 0;
}

void sync_manager_shutdown(void) {
    LOG_DEBUG(MOD, "shutdown");
}

const char *sync_manager_status(void) {
    return "stub-ready";
}
