#include "student_manager.h"
#include "log.h"

static const char *MOD = "student_manager";

int student_manager_init(void) {
    LOG_INFO(MOD, "stub initialized (CRUD added in Phase 3)");
    return 0;
}

void student_manager_shutdown(void) {
    LOG_DEBUG(MOD, "shutdown");
}

const char *student_manager_status(void) {
    return "stub-ready";
}
