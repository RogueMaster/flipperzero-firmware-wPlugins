#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

// munit can fork each case. Record successful opens across child processes.
static inline FILE* seader_test_vector_open(const char* path) {
    FILE* vector = fopen(path, "r");
    const char* log_path = getenv("SEADER_VECTOR_LOG");
    if(vector && log_path) {
        FILE* log = fopen(log_path, "a");
        if(!log) {
            fclose(vector);
            return NULL;
        }
        fprintf(log, "%s\n", path);
        fclose(log);
    }
    return vector;
}

static inline bool seader_test_vector_hex_bytes(
    const char* hex, size_t digits, uint8_t* out, size_t capacity, size_t* length) {
    if(!hex || !out || !length || (digits & 1U) || digits / 2U > capacity) return false;
    for(size_t i = 0U; i < digits / 2U; ++i) {
        unsigned high = (unsigned char)hex[i * 2U];
        unsigned low = (unsigned char)hex[i * 2U + 1U];
        high = high >= '0' && high <= '9' ? high - '0' :
               high >= 'a' && high <= 'f' ? high - 'a' + 10U :
               high >= 'A' && high <= 'F' ? high - 'A' + 10U : 16U;
        low = low >= '0' && low <= '9' ? low - '0' :
              low >= 'a' && low <= 'f' ? low - 'a' + 10U :
              low >= 'A' && low <= 'F' ? low - 'A' + 10U : 16U;
        if(high > 15U || low > 15U) return false;
        out[i] = (uint8_t)((high << 4U) | low);
    }
    *length = digits / 2U;
    return true;
}
