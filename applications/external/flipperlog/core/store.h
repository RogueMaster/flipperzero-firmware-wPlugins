#pragma once

#include <furi.h>

#include "record.h"

typedef struct FlipperLogStore FlipperLogStore;

// ? clock is the time of day the line arrived at, in seconds
typedef struct {
    FlipperLogRecordType type;
    uint32_t uptime;
    uint32_t clock;
    char text[];
} FlipperLogLine;

FlipperLogStore* flipperlog_store_alloc(size_t capacity);
void flipperlog_store_free(FlipperLogStore* store);

void flipperlog_store_set_capacity(FlipperLogStore* store, size_t capacity);
void flipperlog_store_push(
    FlipperLogStore* store,
    FlipperLogRecordType type,
    uint32_t uptime,
    uint32_t clock,
    const char* text,
    size_t length);
void flipperlog_store_clear(FlipperLogStore* store);

void flipperlog_store_lock(FlipperLogStore* store);
void flipperlog_store_unlock(FlipperLogStore* store);

// * the readers below need the store locked
size_t flipperlog_store_count(const FlipperLogStore* store);
uint32_t flipperlog_store_first_sequence(const FlipperLogStore* store);
const FlipperLogLine* flipperlog_store_get(const FlipperLogStore* store, size_t index);
