#ifndef SSA_STORAGE_SQLITE_H
#define SSA_STORAGE_SQLITE_H

#include "config.h"

/* Phase 2 skeleton: real SQLite persistence is implemented in Phase 3. */
int storage_sqlite_init(const app_config_t *cfg);
void storage_sqlite_shutdown(void);
const char *storage_sqlite_status(void);

#endif
