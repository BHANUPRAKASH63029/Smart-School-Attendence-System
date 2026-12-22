#ifndef SSA_RECOGNITION_ADAPTER_H
#define SSA_RECOGNITION_ADAPTER_H

#include "config.h"

typedef struct {
    int matched;
    char student_id[SSA_MAX_STR];
    double confidence;
    char method[32]; /* e.g., "mock" — never mislabel mock output as real AI */
} recognition_result_t;

/* Phase 2 skeleton: deterministic mock/sample adapter is implemented in Phase 6. */
int recognition_adapter_init(void);
void recognition_adapter_shutdown(void);
const char *recognition_adapter_name(void);
int recognition_adapter_identify_stub(recognition_result_t *out_result);

#endif
