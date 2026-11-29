#include "high_scores.h"
#include <string.h>
#include "screen_gameplay_game.h"

#define HIGH_SCORE_MAGIC              0xCD
#define HIGH_SCORE_VERSION            2
#define HIGH_SCORE_LEGACY_VERSION     1
#define HIGH_SCORE_HEADER_SIZE        4
#define HIGH_SCORE_RECORD_SIZE        10
#define HIGH_SCORE_LEGACY_RECORD_SIZE 7

_Static_assert(
    HIGH_SCORES_SERIALIZED_SIZE == HIGH_SCORE_HEADER_SIZE + MAX_SCORES * HIGH_SCORE_RECORD_SIZE,
    "Serialized size must match the file format");

static void encode_u16(uint16_t value, uint8_t* out) {
    out[0] = (uint8_t)(value & 0xff);
    out[1] = (uint8_t)((value >> 8) & 0xff);
}

static void encode_score(uint32_t score, uint8_t* out) {
    out[0] = (uint8_t)(score & 0xff);
    out[1] = (uint8_t)((score >> 8) & 0xff);
    out[2] = (uint8_t)((score >> 16) & 0xff);
    out[3] = (uint8_t)((score >> 24) & 0xff);
}

static uint32_t decode_score(const uint8_t* in) {
    return (uint32_t)in[0] | ((uint32_t)in[1] << 8) | ((uint32_t)in[2] << 16) |
           ((uint32_t)in[3] << 24);
}

static void sort_high_scores(HighScoreTable* table) {
    for(uint8_t i = 1; i < table->count; i++) {
        HighScore key = table->entries[i];
        int j = (int)i - 1;
        while(j >= 0 && table->entries[j].score < key.score) {
            table->entries[j + 1] = table->entries[j];
            j--;
        }
        table->entries[j + 1] = key;
    }
}

void high_scores_clear(HighScoreTable* table) {
    memset(table, 0, sizeof(*table));
}

bool high_scores_qualifies(const HighScoreTable* table, uint32_t score) {
    if(score == 0) return false;
    if(table->count < MAX_SCORES) return true;
    return score >= table->entries[MAX_SCORES - 1].score;
}

bool high_scores_add(
    HighScoreTable* table,
    const char* initials,
    uint32_t score,
    uint16_t level,
    uint8_t cause) {
    if(!high_scores_qualifies(table, score)) return false;

    HighScore entry;
    memset(&entry, 0, sizeof(entry));
    strncpy(entry.initials, initials, 3);
    entry.initials[3] = '\0';
    entry.score = score;
    entry.level = level;
    entry.cause = cause < DeathCauseCount ? cause : 0;

    if(table->count < MAX_SCORES) {
        table->entries[table->count++] = entry;
    } else {
        table->entries[MAX_SCORES - 1] = entry;
    }

    sort_high_scores(table);
    return true;
}

uint16_t high_scores_serialize(const HighScoreTable* table, uint8_t* buffer, size_t buffer_size) {
    uint16_t needed = (uint16_t)(HIGH_SCORE_HEADER_SIZE + table->count * HIGH_SCORE_RECORD_SIZE);
    if(buffer_size < needed) return 0;

    buffer[0] = HIGH_SCORE_MAGIC;
    buffer[1] = HIGH_SCORE_VERSION;
    buffer[2] = table->count;
    buffer[3] = 0;

    for(uint8_t i = 0; i < table->count; i++) {
        uint8_t* record = &buffer[HIGH_SCORE_HEADER_SIZE + i * HIGH_SCORE_RECORD_SIZE];
        const HighScore* entry = &table->entries[i];
        record[0] = (uint8_t)entry->initials[0];
        record[1] = (uint8_t)entry->initials[1];
        record[2] = (uint8_t)entry->initials[2];
        encode_score(entry->score, &record[3]);
        encode_u16(entry->level, &record[7]);
        record[9] = entry->cause;
    }

    return needed;
}

bool high_scores_deserialize(HighScoreTable* table, const uint8_t* buffer, size_t length) {
    if(length < HIGH_SCORE_HEADER_SIZE) return false;
    if(buffer[0] != HIGH_SCORE_MAGIC) return false;

    uint8_t version = buffer[1];
    uint8_t record_size;
    if(version == HIGH_SCORE_VERSION) {
        record_size = HIGH_SCORE_RECORD_SIZE;
    } else if(version == HIGH_SCORE_LEGACY_VERSION) {
        record_size = HIGH_SCORE_LEGACY_RECORD_SIZE;
    } else {
        return false;
    }

    uint8_t count = buffer[2];
    if(count > MAX_SCORES) return false;
    if(length < HIGH_SCORE_HEADER_SIZE + (size_t)count * record_size) return false;

    high_scores_clear(table);
    for(uint8_t i = 0; i < count; i++) {
        const uint8_t* record = &buffer[HIGH_SCORE_HEADER_SIZE + i * record_size];
        HighScore* entry = &table->entries[table->count++];
        entry->initials[0] = (char)record[0];
        entry->initials[1] = (char)record[1];
        entry->initials[2] = (char)record[2];
        entry->initials[3] = '\0';
        entry->score = decode_score(&record[3]);

        if(version == HIGH_SCORE_VERSION) {
            entry->level = (uint16_t)((uint16_t)record[7] | ((uint16_t)record[8] << 8));
            entry->cause = record[9] < DeathCauseCount ? record[9] : 0;
        } else {
            entry->level = 1;
            entry->cause = DeathNone;
        }
    }

    sort_high_scores(table);
    return true;
}
