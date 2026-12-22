#ifndef SSA_SYNC_MANAGER_H
#define SSA_SYNC_MANAGER_H

#include "config.h"

/* Phase 2 skeleton: offline retry queue & idempotent HTTP sync implemented in Phase 4. */
int sync_manager_init(const app_config_t *cfg);
void sync_manager_shutdown(void);
const char *sync_manager_status(void);

#endif
