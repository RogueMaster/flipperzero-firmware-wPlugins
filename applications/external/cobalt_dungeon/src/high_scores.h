#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define MAX_SCORES                  10
#define HIGH_SCORES_SERIALIZED_SIZE 104

typedef struct {
    char initials[4];
    uint32_t score;
    uint16_t level;
    uint8_t cause;
} HighScore;

typedef struct {
    HighScore entries[MAX_SCORES];
    uint8_t count;
} HighScoreTable;

void high_scores_clear(HighScoreTable* table);
bool high_scores_qualifies(const HighScoreTable* table, uint32_t score);
bool high_scores_add(
    HighScoreTable* table,
    const char* initials,
    uint32_t score,
    uint16_t level,
    uint8_t cause);
uint16_t high_scores_serialize(const HighScoreTable* table, uint8_t* buffer, size_t buffer_size);
bool high_scores_deserialize(HighScoreTable* table, const uint8_t* buffer, size_t length);
