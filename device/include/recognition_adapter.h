#ifndef SSA_RECOGNITION_ADAPTER_H
#define SSA_RECOGNITION_ADAPTER_H

#include "config.h"
#include "models.h"

typedef struct {
    const char *input_path;       /* Optional synthetic sample/manifest path */
    const char *hint_student_id;  /* Optional deterministic mock identity */
    double mock_confidence;       /* Used only by mock adapter (0.0..1.0) */
    double mock_quality;          /* Used only by mock adapter (0.0..1.0) */
    double min_confidence;        /* Acceptance threshold (default 0.80) */
    double min_quality;           /* Quality threshold (default 0.50) */
} recognition_input_t;

typedef struct {
    int matched;
    char student_id[SSA_MAX_STR];
    double confidence;
    double quality_score;
    int liveness_checked;         /* 0 for mock: face match != liveness proof */
    char method[SSA_METHOD_LEN];  /* e.g. "mock" — never mislabel mock as real AI */
    char adapter_name[48];
    char reason[96];
} recognition_result_t;

typedef struct {
    const char *name;
    int (*init)(void);
    void (*shutdown)(void);
    int (*identify)(const recognition_input_t *input, recognition_result_t *out_result);
} recognition_backend_t;

/* Default built-in deterministic mock/sample adapter */
const recognition_backend_t *recognition_mock_backend(void);

/* Swap the recognition engine without touching attendance/storage/sync modules */
int recognition_adapter_register_backend(const recognition_backend_t *backend);

int recognition_adapter_init(void);
void recognition_adapter_shutdown(void);
const char *recognition_adapter_name(void);

void recognition_input_init_defaults(recognition_input_t *input);
int recognition_adapter_identify(const recognition_input_t *input, recognition_result_t *out_result);
int recognition_adapter_identify_stub(recognition_result_t *out_result);

#endif
