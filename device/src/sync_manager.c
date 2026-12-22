#include "sync_manager.h"
#include "log.h"
#include "storage_sqlite.h"

#include <arpa/inet.h>
#include <errno.h>
#include <netdb.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/types.h>
#include <unistd.h>

#define SYNC_MAX_BATCH      100
#define SYNC_JSON_BUF_SIZE  65536
#define SYNC_RESP_BUF_SIZE  32768

static const char *MOD = "sync_manager";
static char g_server_url[SSA_MAX_STR] = "http://10.0.2.2:8000";
static int g_initialized = 0;

int sync_manager_init(const app_config_t *cfg) {
    if (!cfg || !storage_sqlite_is_open()) {
        LOG_ERROR(MOD, "invalid config or closed database");
        return -1;
    }
    snprintf(g_server_url, sizeof(g_server_url), "%s", cfg->server_url);
    g_initialized = 1;
    LOG_INFO(MOD, "initialized (server_url=%s)", g_server_url);
    return 0;
}

void sync_manager_shutdown(void) {
    g_initialized = 0;
    LOG_DEBUG(MOD, "shutdown");
}

const char *sync_manager_status(void) {
    return g_initialized ? "ready" : "uninitialized";
}

int sync_parse_http_url(const char *url, char *host_buf, size_t host_size, int *out_port) {
    if (!url || !host_buf || host_size < 2 || !out_port) return -1;
    const char *prefix = "http://";
    size_t plen = strlen(prefix);
    if (strncmp(url, prefix, plen) != 0) return -1;

    const char *start = url + plen;
    if (*start == '\0') return -1;

    const char *slash = strchr(start, '/');
    const char *authority_end = slash ? slash : start + strlen(start);
    const char *colon = NULL;
    for (const char *p = start; p < authority_end; p++) {
        if (*p == ':') { colon = p; break; }
    }

    size_t host_len = colon ? (size_t)(colon - start) : (size_t)(authority_end - start);
    if (host_len == 0 || host_len >= host_size) return -1;
    memcpy(host_buf, start, host_len);
    host_buf[host_len] = '\0';

    int port = 80;
    if (colon) {
        char port_str[16];
        size_t port_len = (size_t)(authority_end - (colon + 1));
        if (port_len == 0 || port_len >= sizeof(port_str)) return -1;
        memcpy(port_str, colon + 1, port_len);
        port_str[port_len] = '\0';
        char *end = NULL;
        long val = strtol(port_str, &end, 10);
        if (end == port_str || *end != '\0' || val < 1 || val > 65535) return -1;
        port = (int)val;
    }
    *out_port = port;
    return 0;
}

int sync_compute_backoff_sec(int attempt, int base_sec, int max_sec) {
    if (attempt <= 0 || base_sec <= 0 || max_sec <= 0) return 0;
    int val = base_sec;
    for (int i = 1; i < attempt; i++) {
        if (val >= max_sec) return max_sec;
        if (val > max_sec / 2) return max_sec;
        val *= 2;
    }
    return val > max_sec ? max_sec : val;
}

static int append_json_escaped(char *buf, size_t buf_size, size_t *pos, const char *src) {
    if (!buf || !pos || !src) return -1;
    if (*pos + 2 >= buf_size) return -1;
    buf[(*pos)++] = '"';
    for (const unsigned char *p = (const unsigned char *)src; *p != '\0'; p++) {
        if (*p == '"' || *p == '\\') {
            if (*pos + 2 >= buf_size) return -1;
            buf[(*pos)++] = '\\';
            buf[(*pos)++] = (char)*p;
        } else if (*p == '\n' || *p == '\r' || *p == '\t') {
            if (*pos + 2 >= buf_size) return -1;
            buf[(*pos)++] = '\\';
            buf[(*pos)++] = (*p == '\n') ? 'n' : ((*p == '\r') ? 'r' : 't');
        } else if (*p < 0x20) {
            if (*pos + 6 >= buf_size) return -1;
            int n = snprintf(buf + *pos, buf_size - *pos, "\\u%04x", (unsigned int)*p);
            if (n < 0 || *pos + (size_t)n >= buf_size) return -1;
            *pos += (size_t)n;
        } else {
            if (*pos + 1 >= buf_size) return -1;
            buf[(*pos)++] = (char)*p;
        }
    }
    if (*pos + 1 >= buf_size) return -1;
    buf[(*pos)++] = '"';
    buf[*pos] = '\0';
    return 0;
}

static int append_raw(char *buf, size_t buf_size, size_t *pos, const char *src) {
    size_t len = strlen(src);
    if (*pos + len >= buf_size) return -1;
    memcpy(buf + *pos, src, len);
    *pos += len;
    buf[*pos] = '\0';
    return 0;
}

ssa_status_t sync_build_batch_json(const attendance_event_t *events, size_t count, char *buf, size_t buf_size, size_t *out_len) {
    if (!events || !buf || buf_size < 16 || !out_len) return SSA_ERR_INVALID;
    size_t pos = 0;
    buf[0] = '\0';
    if (append_raw(buf, buf_size, &pos, "{\"events\":[") != 0) return SSA_ERR_INVALID;
    for (size_t i = 0; i < count; i++) {
        if (i > 0 && append_raw(buf, buf_size, &pos, ",") != 0) return SSA_ERR_INVALID;
        if (append_raw(buf, buf_size, &pos, "{\"event_id\":") != 0 ||
            append_json_escaped(buf, buf_size, &pos, events[i].event_id) != 0 ||
            append_raw(buf, buf_size, &pos, ",\"student_id\":") != 0 ||
            append_json_escaped(buf, buf_size, &pos, events[i].student_id) != 0 ||
            append_raw(buf, buf_size, &pos, ",\"event_timestamp_utc\":") != 0 ||
            append_json_escaped(buf, buf_size, &pos, events[i].event_timestamp_utc) != 0 ||
            append_raw(buf, buf_size, &pos, ",\"event_type\":") != 0 ||
            append_json_escaped(buf, buf_size, &pos, events[i].event_type) != 0 ||
            append_raw(buf, buf_size, &pos, ",\"recognition_method\":") != 0 ||
            append_json_escaped(buf, buf_size, &pos, events[i].recognition_method) != 0 ||
            append_raw(buf, buf_size, &pos, ",\"device_id\":") != 0 ||
            append_json_escaped(buf, buf_size, &pos, events[i].device_id) != 0 ||
            append_raw(buf, buf_size, &pos, "}") != 0) {
            return SSA_ERR_INVALID;
        }
    }
    if (append_raw(buf, buf_size, &pos, "]}") != 0) return SSA_ERR_INVALID;
    *out_len = pos;
    return SSA_OK;
}

int sync_json_contains_ack_id(const char *json_body, const char *event_id) {
    if (!json_body || !event_id || event_id[0] == '\0') return 0;
    const char *key = strstr(json_body, "\"acknowledged_ids\"");
    if (!key) return 0;
    const char *arr_start = strchr(key, '[');
    if (!arr_start) return 0;
    const char *arr_end = strchr(arr_start, ']');
    if (!arr_end) return 0;

    char quoted[SSA_UUID_LEN + 4];
    int qlen = snprintf(quoted, sizeof(quoted), "\"%s\"", event_id);
    if (qlen <= 2 || (size_t)qlen >= sizeof(quoted)) return 0;

    const char *p = arr_start + 1;
    while (p < arr_end) {
        const char *hit = strstr(p, quoted);
        if (!hit || hit >= arr_end) return 0;
        char before = *(hit - 1);
        char after = *(hit + qlen);
        if ((before == '[' || before == ',' || before == ' ' || before == '\n' || before == '\r' || before == '\t') &&
            (after == ']' || after == ',' || after == ' ' || after == '\n' || after == '\r' || after == '\t')) {
            return 1;
        }
        p = hit + 1;
    }
    return 0;
}

static int connect_tcp(const char *host, int port, int timeout_sec) {
    struct timeval tv;
    tv.tv_sec = timeout_sec > 0 ? timeout_sec : 5;
    tv.tv_usec = 0;

    /* Fast path for numeric IPv4 (avoids NSS overhead in static ARM64 builds) */
    struct in_addr ipv4;
    if (inet_pton(AF_INET, host, &ipv4) == 1) {
        int fd = socket(AF_INET, SOCK_STREAM, 0);
        if (fd < 0) return -1;
        setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
        struct sockaddr_in addr;
        memset(&addr, 0, sizeof(addr));
        addr.sin_family = AF_INET;
        addr.sin_port = htons((uint16_t)port);
        addr.sin_addr = ipv4;
        if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) == 0) return fd;
        close(fd);
        return -1;
    }

    char port_str[16];
    snprintf(port_str, sizeof(port_str), "%d", port);
    struct addrinfo hints, *res = NULL;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(host, port_str, &hints, &res) != 0) return -1;

    int connected_fd = -1;
    for (struct addrinfo *it = res; it != NULL; it = it->ai_next) {
        int fd = socket(it->ai_family, it->ai_socktype, it->ai_protocol);
        if (fd < 0) continue;
        setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
        if (connect(fd, it->ai_addr, it->ai_addrlen) == 0) {
            connected_fd = fd;
            break;
        }
        close(fd);
    }
    freeaddrinfo(res);
    return connected_fd;
}

static int http_post_json(const char *host, int port, const char *path,
                          const char *api_key, const char *body, size_t body_len,
                          int timeout_sec, int *out_status, char *resp_body, size_t resp_body_size) {
    if (!out_status || !resp_body || resp_body_size == 0) return -1;
    *out_status = 0;
    resp_body[0] = '\0';

    int fd = connect_tcp(host, port, timeout_sec);
    if (fd < 0) return -1;

    char header[1024];
    int hlen = snprintf(header, sizeof(header),
                        "POST %s HTTP/1.1\r\n"
                        "Host: %s:%d\r\n"
                        "Content-Type: application/json\r\n"
                        "X-API-Key: %s\r\n"
                        "Content-Length: %zu\r\n"
                        "Connection: close\r\n\r\n",
                        path, host, port, api_key ? api_key : "", body_len);
    if (hlen < 0 || (size_t)hlen >= sizeof(header)) { close(fd); return -1; }

    size_t sent = 0;
    while (sent < (size_t)hlen) {
        ssize_t n = send(fd, header + sent, (size_t)hlen - sent, 0);
        if (n <= 0) { close(fd); return -1; }
        sent += (size_t)n;
    }
    sent = 0;
    while (sent < body_len) {
        ssize_t n = send(fd, body + sent, body_len - sent, 0);
        if (n <= 0) { close(fd); return -1; }
        sent += (size_t)n;
    }

    char raw[SYNC_RESP_BUF_SIZE];
    size_t total = 0;
    while (total < sizeof(raw) - 1) {
        ssize_t n = recv(fd, raw + total, sizeof(raw) - 1 - total, 0);
        if (n <= 0) break;
        total += (size_t)n;
    }
    close(fd);
    raw[total] = '\0';

    if (total == 0) return -2;
    int status_code = 0;
    if (sscanf(raw, "HTTP/%*d.%*d %d", &status_code) != 1) return -2;
    *out_status = status_code;

    const char *sep = strstr(raw, "\r\n\r\n");
    if (sep) {
        snprintf(resp_body, resp_body_size, "%s", sep + 4);
    }
    return 0;
}

ssa_status_t sync_manager_run(const sync_options_t *opts, sync_run_result_t *out_result) {
    if (!g_initialized || !opts || !out_result) return SSA_ERR_INVALID;
    memset(out_result, 0, sizeof(*out_result));

    if (!opts->api_key || opts->api_key[0] == '\0') {
        snprintf(out_result->last_error, sizeof(out_result->last_error), "missing_api_key");
        LOG_ERROR(MOD, "SSA_API_KEY is not set; refusing unauthenticated sync");
        return SSA_ERR_INVALID;
    }

    char host[SSA_MAX_STR];
    int port = 80;
    if (sync_parse_http_url(g_server_url, host, sizeof(host), &port) != 0) {
        snprintf(out_result->last_error, sizeof(out_result->last_error), "invalid_server_url");
        LOG_ERROR(MOD, "invalid server URL (expected http://host:port): %s", g_server_url);
        return SSA_ERR_INVALID;
    }

    int batch_size = opts->batch_size > 0 && opts->batch_size <= SYNC_MAX_BATCH ? opts->batch_size : 25;
    int max_retries = opts->max_retries >= 0 ? opts->max_retries : 2;
    int backoff_base = opts->backoff_base_sec >= 0 ? opts->backoff_base_sec : 1;
    int backoff_max = opts->backoff_max_sec >= 0 ? opts->backoff_max_sec : 16;
    int timeout_sec = opts->timeout_sec > 0 ? opts->timeout_sec : 5;

    attendance_event_t events[SYNC_MAX_BATCH];
    size_t count = 0;
    ssa_status_t st = storage_event_list_unsynced((size_t)batch_size, events, SYNC_MAX_BATCH, &count);
    if (st != SSA_OK) return st;
    if (count == 0) {
        LOG_INFO(MOD, "no pending or failed events to sync");
        return SSA_OK;
    }

    out_result->attempted = (int)count;
    static char req_json[SYNC_JSON_BUF_SIZE];
    size_t req_len = 0;
    st = sync_build_batch_json(events, count, req_json, sizeof(req_json), &req_len);
    if (st != SSA_OK) return st;

    static char resp_body[SYNC_RESP_BUF_SIZE];
    int http_rc = -1;
    int http_status = 0;

    for (int attempt = 1; attempt <= max_retries + 1; attempt++) {
        http_rc = http_post_json(host, port, "/api/v1/attendance/sync",
                                 opts->api_key, req_json, req_len,
                                 timeout_sec, &http_status, resp_body, sizeof(resp_body));
        out_result->last_http_status = http_status;
        if (http_rc == 0 && http_status == 200) {
            break;
        }
        if (http_rc == -1) {
            snprintf(out_result->last_error, sizeof(out_result->last_error), "connect_failed");
        } else if (http_rc == -2) {
            snprintf(out_result->last_error, sizeof(out_result->last_error), "bad_http_response");
        } else {
            snprintf(out_result->last_error, sizeof(out_result->last_error), "http_%d", http_status);
        }
        /* Don't retry client auth/validation errors (4xx) */
        if (http_rc == 0 && http_status >= 400 && http_status < 500) {
            LOG_WARN(MOD, "sync aborted on HTTP %d (check API key/payload)", http_status);
            break;
        }
        if (attempt <= max_retries) {
            int delay = sync_compute_backoff_sec(attempt, backoff_base, backoff_max);
            LOG_WARN(MOD, "sync attempt %d failed (%s); retrying in %ds", attempt, out_result->last_error, delay);
            if (opts->sleep_enabled && delay > 0) sleep((unsigned int)delay);
        }
    }

    if (http_rc != 0 || http_status != 200) {
        for (size_t i = 0; i < count; i++) {
            storage_event_set_sync_status(events[i].event_id, "failed", out_result->last_error, 1);
            out_result->failed++;
        }
        LOG_WARN(MOD, "sync failed (%s); %d event(s) retained locally for retry", out_result->last_error, out_result->failed);
        return SSA_ERR_SYSTEM;
    }

    for (size_t i = 0; i < count; i++) {
        if (sync_json_contains_ack_id(resp_body, events[i].event_id)) {
            storage_event_set_sync_status(events[i].event_id, "synced", "", 1);
            out_result->synced++;
        } else {
            storage_event_set_sync_status(events[i].event_id, "failed", "not_acknowledged", 1);
            out_result->failed++;
            snprintf(out_result->last_error, sizeof(out_result->last_error), "not_acknowledged");
        }
    }

    LOG_INFO(MOD, "sync complete (attempted=%d synced=%d failed=%d)",
             out_result->attempted, out_result->synced, out_result->failed);
    return out_result->failed == 0 ? SSA_OK : SSA_ERR_SYSTEM;
}
