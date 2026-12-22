#include "recognition_adapter.h"
#include "log.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *MOD = "recognition_adapter";

static int parse_unit_double(const char *s, double *out_val) {
    if (!s || s[0] == '\0' || !out_val) return -1;
    char *end = NULL;
    errno = 0;
    double v = strtod(s, &end);
    if (errno != 0 || end == s || (*end != '\0' && *end != '\n' && *end != '\r')) return -1;
    if (v < 0.0 || v > 1.0) return -1;
    *out_val = v;
    return 0;
}

static void trim_crlf(char *line) {
    size_t len = strlen(line);
    while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r' || line[len - 1] == ' ')) {
        line[--len] = '\0';
    }
}

static int mock_init(void) {
    LOG_INFO(MOD, "mock-sample adapter initialized (deterministic test adapter; no real biometric model loaded)");
    return 0;
}

static void mock_shutdown(void) {
    LOG_DEBUG(MOD, "mock-sample adapter shutdown");
}

static int parse_sample_manifest(const char *path, recognition_result_t *out_result) {
    FILE *fp = fopen(path, "r");
    if (!fp) {
        snprintf(out_result->reason, sizeof(out_result->reason), "sample_file_unreadable");
        return -1;
    }
    char line[256];
    int found_id = 0;
    while (fgets(line, sizeof(line), fp) != NULL) {
        trim_crlf(line);
        if (line[0] == '\0' || line[0] == '#') continue;
        if (strncmp(line, "student_id=", 11) == 0) {
            const char *val = line + 11;
            size_t vlen = strlen(val);
            if (vlen >= sizeof(out_result->student_id)) {
                fclose(fp);
                snprintf(out_result->reason, sizeof(out_result->reason), "student_id_too_long");
                return -1;
            }
            memcpy(out_result->student_id, val, vlen + 1);
            found_id = (vlen > 0);
        } else if (strncmp(line, "confidence=", 11) == 0) {
            double c = 0.0;
            if (parse_unit_double(line + 11, &c) == 0) out_result->confidence = c;
        } else if (strncmp(line, "quality=", 8) == 0) {
            double q = 0.0;
            if (parse_unit_double(line + 8, &q) == 0) out_result->quality_score = q;
        }
    }
    fclose(fp);
    if (!found_id) {
        snprintf(out_result->reason, sizeof(out_result->reason), "no_mock_identity_in_sample");
        return 0;
    }
    out_result->matched = 1;
    snprintf(out_result->reason, sizeof(out_result->reason), "mock_manifest_match");
    return 0;
}

static int mock_identify(const recognition_input_t *input, recognition_result_t *out_result) {
    if (!input || !out_result) return -1;
    memset(out_result, 0, sizeof(*out_result));
    snprintf(out_result->method, sizeof(out_result->method), "mock");
    snprintf(out_result->adapter_name, sizeof(out_result->adapter_name), "mock-sample");
    out_result->liveness_checked = 0;

    if (input->hint_student_id && input->hint_student_id[0] != '\0') {
        snprintf(out_result->student_id, sizeof(out_result->student_id), "%s", input->hint_student_id);
        out_result->confidence = input->mock_confidence;
        out_result->quality_score = input->mock_quality;
        out_result->matched = 1;
        snprintf(out_result->reason, sizeof(out_result->reason), "mock_direct_identity");
        return 0;
    }

    if (input->input_path && input->input_path[0] != '\0') {
        out_result->confidence = input->mock_confidence;
        out_result->quality_score = input->mock_quality;
        return parse_sample_manifest(input->input_path, out_result);
    }

    snprintf(out_result->reason, sizeof(out_result->reason), "no_input_provided");
    return 0;
}

static const recognition_backend_t g_mock_backend = {
    .name = "mock-sample",
    .init = mock_init,
    .shutdown = mock_shutdown,
    .identify = mock_identify
};

static const recognition_backend_t *g_active_backend = &g_mock_backend;
static int g_initialized = 0;

const recognition_backend_t *recognition_mock_backend(void) {
    return &g_mock_backend;
}

int recognition_adapter_register_backend(const recognition_backend_t *backend) {
    if (!backend || !backend->name || !backend->identify) return -1;
    if (g_initialized && g_active_backend && g_active_backend->shutdown) {
        g_active_backend->shutdown();
    }
    g_active_backend = backend;
    if (g_initialized && g_active_backend->init) {
        return g_active_backend->init();
    }
    return 0;
}

int recognition_adapter_init(void) {
    if (!g_active_backend) g_active_backend = &g_mock_backend;
    g_initialized = 1;
    if (g_active_backend->init && g_active_backend->init() != 0) {
        g_initialized = 0;
        return -1;
    }
    return 0;
}

void recognition_adapter_shutdown(void) {
    if (g_initialized && g_active_backend && g_active_backend->shutdown) {
        g_active_backend->shutdown();
    }
    g_initialized = 0;
}

const char *recognition_adapter_name(void) {
    return (g_active_backend && g_active_backend->name) ? g_active_backend->name : "unconfigured";
}

void recognition_input_init_defaults(recognition_input_t *input) {
    if (!input) return;
    memset(input, 0, sizeof(*input));
    input->mock_confidence = 0.95;
    input->mock_quality = 0.90;
    input->min_confidence = 0.80;
    input->min_quality = 0.50;
}

int recognition_adapter_identify(const recognition_input_t *input, recognition_result_t *out_result) {
    if (!input || !out_result || !g_active_backend || !g_active_backend->identify) return -1;
    if (!g_initialized) return -1;

    int rc = g_active_backend->identify(input, out_result);
    if (rc != 0) return rc;

    if (out_result->adapter_name[0] == '\0' && g_active_backend->name) {
        snprintf(out_result->adapter_name, sizeof(out_result->adapter_name), "%s", g_active_backend->name);
    }

    /* Enforce shared quality & confidence gates regardless of backend implementation */
    if (out_result->matched) {
        if (out_result->quality_score < input->min_quality) {
            out_result->matched = 0;
            snprintf(out_result->reason, sizeof(out_result->reason), "below_quality_threshold");
        } else if (out_result->confidence < input->min_confidence) {
            out_result->matched = 0;
            snprintf(out_result->reason, sizeof(out_result->reason), "below_confidence_threshold");
        }
    }

    LOG_INFO(MOD, "identify adapter=%s method=%s matched=%d student_id=%s conf=%.2f qual=%.2f liveness=%d reason=%s",
             out_result->adapter_name,
             out_result->method[0] ? out_result->method : "mock",
             out_result->matched,
             out_result->student_id[0] ? out_result->student_id : "-",
             out_result->confidence,
             out_result->quality_score,
             out_result->liveness_checked,
             out_result->reason[0] ? out_result->reason : "-");
    return 0;
}

int recognition_adapter_identify_stub(recognition_result_t *out_result) {
    recognition_input_t input;
    recognition_input_init_defaults(&input);
    return recognition_adapter_identify(&input, out_result);
}
