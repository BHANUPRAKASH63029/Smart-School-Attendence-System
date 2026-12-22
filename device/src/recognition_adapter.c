#include "recognition_adapter.h"
#include "log.h"

#include <string.h>

static const char *MOD = "recognition_adapter";

int recognition_adapter_init(void) {
    LOG_INFO(MOD, "stub adapter initialized (name=%s; no real biometric model loaded)",
             recognition_adapter_name());
    return 0;
}

void recognition_adapter_shutdown(void) {
    LOG_DEBUG(MOD, "shutdown");
}

const char *recognition_adapter_name(void) {
    return "mock-skeleton";
}

int recognition_adapter_identify_stub(recognition_result_t *out_result) {
    if (!out_result) {
        return -1;
    }
    memset(out_result, 0, sizeof(*out_result));
    out_result->matched = 0;
    out_result->confidence = 0.0;
    strncpy(out_result->method, "mock", sizeof(out_result->method) - 1);
    return 0;
}
