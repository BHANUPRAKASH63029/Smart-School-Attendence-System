#include "attendance_manager.h"
#include "config.h"
#include "log.h"
#include "recognition_adapter.h"
#include "storage_sqlite.h"
#include "student_manager.h"
#include "sync_manager.h"
#include "time_manager.h"

#include <stdio.h>
#include <sys/utsname.h>

static const char *MOD = "main";

int main(int argc, char **argv) {
    app_config_t cfg;
    char err[128] = {0};

    config_init_defaults(&cfg);
    if (config_parse_args(&cfg, argc, argv, err, (int)sizeof(err)) != 0) {
        fprintf(stderr, "config error: %s\n", err);
        config_print_usage(argv[0]);
        return 1;
    }

    if (cfg.show_help) {
        config_print_usage(argv[0]);
        return 0;
    }
    if (cfg.show_version) {
        printf("smart-school-attendance %s\n", SSA_VERSION);
        return 0;
    }

    log_set_level(cfg.log_level);

    struct utsname uts;
    const char *machine = "unknown";
    if (uname(&uts) == 0) {
        machine = uts.machine;
    }

    LOG_INFO(MOD, "starting smart-school-attendance %s (device_id=%s, arch=%s)",
             SSA_VERSION, cfg.device_id, machine);

    if (time_manager_init() != 0 ||
        storage_sqlite_init(&cfg) != 0 ||
        student_manager_init() != 0 ||
        recognition_adapter_init() != 0 ||
        attendance_manager_init(&cfg) != 0 ||
        sync_manager_init(&cfg) != 0) {
        LOG_ERROR(MOD, "initialization failed");
        return 1;
    }

    printf("SSA skeleton OK | version=%s | device_id=%s | arch=%s | recognition=%s\n",
           SSA_VERSION, cfg.device_id, machine, recognition_adapter_name());

    if (cfg.self_check_only) {
        LOG_INFO(MOD, "self-check completed");
    }

    sync_manager_shutdown();
    attendance_manager_shutdown();
    recognition_adapter_shutdown();
    student_manager_shutdown();
    storage_sqlite_shutdown();
    time_manager_shutdown();

    LOG_INFO(MOD, "clean shutdown complete");
    return 0;
}
