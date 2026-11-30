#pragma once

#include <stdbool.h>
#include <stdint.h>

// * the four levels stay together and in order of severity, the filter compares them as numbers
typedef enum {
    FlipperLogRecordTypeRaw,
    FlipperLogRecordTypeDebug,
    FlipperLogRecordTypeInfo,
    FlipperLogRecordTypeWarn,
    FlipperLogRecordTypeError,
    FlipperLogRecordTypeValue,
    FlipperLogRecordTypeBoot,
    FlipperLogRecordTypeHeartbeat,

    FlipperLogRecordTypeCount,
} FlipperLogRecordType;

typedef struct {
    FlipperLogRecordType type;
    uint32_t uptime;
    const char* payload;
} FlipperLogRecord;

void flipperlog_record_parse(const char* line, FlipperLogRecord* record);
bool flipperlog_record_is_level(FlipperLogRecordType type);
const char* flipperlog_record_type_word(FlipperLogRecordType type);
bool flipperlog_record_find_uint(const char* payload, const char* key, uint32_t* value);
