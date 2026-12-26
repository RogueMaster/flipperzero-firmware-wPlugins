#pragma once

#include <stddef.h>
#include <stdint.h>

#define ELEMENT_COUNT 118

typedef enum {
    FamilyAlkali,
    FamilyAlkaline,
    FamilyTransition,
    FamilyPostTransition,
    FamilyMetalloid,
    FamilyNonmetal,
    FamilyHalogen,
    FamilyNoble,
    FamilyLanthanide,
    FamilyActinide,
    FamilyUnknown,
    FamilyCount,
} Family;

typedef enum {
    StateSolid,
    StateLiquid,
    StateGas,
} MatterState;

typedef struct {
    const char* name;
    const char* symbol;
    uint8_t group; /* 0 for the f-block, which has no group */
    uint8_t period;
    uint8_t family;
    uint8_t state;
    uint16_t mass; /* rounded */
    int16_t year; /* negative: known since antiquity */
    uint8_t col; /* 1-18, place on the table */
    uint8_t row; /* 1-7, then 8 and 9 for the f-block */
    const char* fact; /* NULL: use the family's fact */
} Element;

/* Indexed by atomic number - 1. */
extern const Element elements[ELEMENT_COUNT];
extern const char* const family_facts[FamilyCount];
