/**
 * @file paxton_draw.h
 * @brief The screens this app draws itself. Canvas and plain values only, so they render on a PC.
 */
#pragma once

#include "ink/ink.h"
#include "paxton_fob.h"

typedef enum {
    PaxtonScreenRead,
    PaxtonScreenFob,
    PaxtonScreenMemory,
    PaxtonScreenMessage,
} PaxtonScreenKind;

typedef enum {
    PaxtonMessageTalksFirst,
    PaxtonMessageNoMemory,
    PaxtonMessageNoNumber,
    PaxtonMessageSaved,
    PaxtonMessageExported,
    PaxtonMessageExportedBefore,
} PaxtonMessage;

typedef struct {
    const char* left; // NULL for a key this screen does not offer
    const char* ok;
    const char* right;
} PaxtonKeys;

#define PAXTON_TICK_MS (100)

typedef struct {
    PaxtonScreenKind kind;
    PaxtonKeys keys;
    PaxtonFob fob;
    PaxtonInfo info; // Fob, Memory
    bool heard; // Read: a fob is there
    uint8_t pages; // Read: how many came out in the last round
    uint32_t waited; // Read: ticks without progress. Also moves the waiting bar
    InkList list; // Memory
    PaxtonMessage message;
} PaxtonScreen;

void paxton_draw(Canvas* canvas, const PaxtonScreen* screen);
