#ifndef SSA_ATTENDANCE_MANAGER_H
#define SSA_ATTENDANCE_MANAGER_H

#include "config.h"

/* Phase 2 skeleton: attendance rules & duplicate suppression implemented in Phase 3. */
int attendance_manager_init(const app_config_t *cfg);
void attendance_manager_shutdown(void);
const char *attendance_manager_status(void);

#endif
