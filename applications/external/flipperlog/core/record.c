#include "record.h"

#include <stddef.h>
#include <string.h>

#define UINT32_DIGITS_MAX 10

typedef struct {
    const char* word;
    FlipperLogRecordType type;
} FlipperLogRecordWord;

// * the full words come first, flipperlog_record_type_word returns the first match of a type
static const FlipperLogRecordWord flipperlog_record_words[] = {
    {"DEBUG", FlipperLogRecordTypeDebug},
    {"INFO", FlipperLogRecordTypeInfo},
    {"WARN", FlipperLogRecordTypeWarn},
    {"ERROR", FlipperLogRecordTypeError},
    {"VALUE", FlipperLogRecordTypeValue},
    {"BOOT", FlipperLogRecordTypeBoot},
    {"HEARTBEAT", FlipperLogRecordTypeHeartbeat},
    {"D", FlipperLogRecordTypeDebug},
    {"I", FlipperLogRecordTypeInfo},
    {"W", FlipperLogRecordTypeWarn},
    {"E", FlipperLogRecordTypeError},
    {"V", FlipperLogRecordTypeValue},
    {"B", FlipperLogRecordTypeBoot},
    {"H", FlipperLogRecordTypeHeartbeat},
};

static const size_t flipperlog_record_words_count =
    sizeof(flipperlog_record_words) / sizeof(flipperlog_record_words[0]);

static const char* flipperlog_record_skip_word(const char* line, FlipperLogRecordType* type) {
    for(size_t i = 0; i < flipperlog_record_words_count; i++) {
        const size_t length = strlen(flipperlog_record_words[i].word);

        if(strncmp(line, flipperlog_record_words[i].word, length) == 0 && line[length] == ' ') {
            *type = flipperlog_record_words[i].type;
            return line + length + 1;
        }
    }

    return NULL;
}

static const char* flipperlog_record_read_uint(const char* cursor, uint32_t* value) {
    uint64_t number = 0;
    size_t digits = 0;

    while(digits < UINT32_DIGITS_MAX && cursor[digits] >= '0' && cursor[digits] <= '9') {
        number = number * 10 + (uint64_t)(cursor[digits] - '0');
        digits++;
    }

    if(digits == 0 || number > UINT32_MAX) {
        return NULL;
    }

    *value = (uint32_t)number;

    return cursor + digits;
}

void flipperlog_record_parse(const char* line, FlipperLogRecord* record) {
    record->type = FlipperLogRecordTypeRaw;
    record->uptime = 0;
    record->payload = line;

    FlipperLogRecordType type;
    uint32_t uptime = 0;

    const char* cursor = flipperlog_record_skip_word(line, &type);
    if(cursor == NULL) {
        return;
    }

    cursor = flipperlog_record_read_uint(cursor, &uptime);
    if(cursor == NULL) {
        return;
    }

    if(*cursor == ' ') {
        cursor++;
    } else if(*cursor != '\0') {
        return;
    }

    record->type = type;
    record->uptime = uptime;
    record->payload = cursor;
}

bool flipperlog_record_is_level(FlipperLogRecordType type) {
    return type >= FlipperLogRecordTypeDebug && type <= FlipperLogRecordTypeError;
}

const char* flipperlog_record_type_word(FlipperLogRecordType type) {
    for(size_t i = 0; i < flipperlog_record_words_count; i++) {
        if(flipperlog_record_words[i].type == type) {
            return flipperlog_record_words[i].word;
        }
    }

    return "";
}

bool flipperlog_record_find_uint(const char* payload, const char* key, uint32_t* value) {
    const size_t key_length = strlen(key);
    const char* pair = payload;

    while(*pair != '\0') {
        if(strncmp(pair, key, key_length) == 0 && pair[key_length] == '=') {
            const char* end = flipperlog_record_read_uint(pair + key_length + 1, value);

            return end != NULL && (*end == ' ' || *end == '\0');
        }

        while(*pair != '\0' && *pair != ' ') {
            pair++;
        }
        while(*pair == ' ') {
            pair++;
        }
    }

    return false;
}
