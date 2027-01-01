#include "telemetry.h"

#include <stdlib.h>
#include <string.h>

static void telemetry_copy_field(char* dst, size_t dst_size, const char* src, size_t len) {
    if(dst_size == 0) {
        return;
    }

    size_t copy_len = len < dst_size - 1 ? len : dst_size - 1;
    memcpy(dst, src, copy_len);
    dst[copy_len] = '\0';
}

static int8_t telemetry_parse_pct(const char* src, size_t len) {
    if(len == 0 || len > 4) {
        return -1;
    }

    char buf[5];
    memcpy(buf, src, len);
    buf[len] = '\0';

    char* end = NULL;
    long val = strtol(buf, &end, 10);

    if(end == buf || *end != '\0' || val < 0 || val > 100) {
        return -1;
    }

    return (int8_t)val;
}

static bool telemetry_is_busy_state(const char* state) {
    return strcmp(state, "working") == 0 || strcmp(state, "tool_use") == 0;
}

static bool telemetry_is_attention_state(const char* state) {
    return strcmp(state, "idle") == 0 || strcmp(state, "reviewing") == 0 ||
           strcmp(state, "error") == 0;
}

void telemetry_init(Telemetry* telemetry) {
    memset(telemetry, 0, sizeof(*telemetry));
    telemetry->quota_pct = -1;
    telemetry->context_pct = -1;
}

bool telemetry_parse_line(Telemetry* telemetry, const char* line) {
    if(line == NULL || strncmp(line, "AGY|", 4) != 0) {
        return false;
    }

    const char* cursor = line + 4;
    bool updated = false;

    while(*cursor != '\0') {
        const char* sep = strchr(cursor, '|');
        size_t token_len = sep != NULL ? (size_t)(sep - cursor) : strlen(cursor);

        const char* eq = memchr(cursor, '=', token_len);
        if(eq != NULL) {
            size_t key_len = (size_t)(eq - cursor);
            const char* val = eq + 1;
            size_t val_len = token_len - key_len - 1;

            if(key_len == 1 && cursor[0] == 'm') {
                telemetry_copy_field(telemetry->model, sizeof(telemetry->model), val, val_len);
                updated = true;
            } else if(key_len == 1 && cursor[0] == 'e') {
                telemetry_copy_field(telemetry->effort, sizeof(telemetry->effort), val, val_len);
                updated = true;
            } else if(key_len == 1 && cursor[0] == 'r') {
                telemetry_copy_field(telemetry->reset, sizeof(telemetry->reset), val, val_len);
                updated = true;
            } else if(key_len == 1 && cursor[0] == 's') {
                telemetry_copy_field(telemetry->state, sizeof(telemetry->state), val, val_len);
                updated = true;
            } else if(key_len == 2 && cursor[0] == 'm' && cursor[1] == 'd') {
                telemetry_copy_field(telemetry->mode, sizeof(telemetry->mode), val, val_len);
                updated = true;
            } else if(key_len == 1 && cursor[0] == 'q') {
                telemetry->quota_pct = telemetry_parse_pct(val, val_len);
                updated = true;
            } else if(key_len == 1 && cursor[0] == 'c') {
                telemetry->context_pct = telemetry_parse_pct(val, val_len);
                updated = true;
            }
        }

        if(sep == NULL) {
            break;
        }
        cursor = sep + 1;
    }

    if(updated) {
        telemetry->received = true;
    }

    return updated;
}

bool telemetry_should_notify(const char* prev_state, const char* next_state) {
    if(prev_state == NULL || next_state == NULL) {
        return false;
    }

    return telemetry_is_busy_state(prev_state) && telemetry_is_attention_state(next_state);
}
