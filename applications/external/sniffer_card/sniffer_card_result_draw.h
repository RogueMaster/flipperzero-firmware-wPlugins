/**
 * @file sniffer_card_result_draw.h
 * @brief What a result screen shows, and its drawing. Canvas only, so it also renders on a PC.
 */
#pragma once

#include "ink/ink.h"
#include "sniffer_card.h"

/** Every capture, a UID above each in the worst case, the three warnings a read can carry,
 * and the pairs already in the log. */
#define SNIFFER_CARD_RESULT_ROWS (2 * SNIFFER_CARD_TRACE_SLOTS + 4)

typedef struct {
    const char* label; // NULL for a key this screen does not offer
    uint32_t event; // sent when it is pressed
} SnifferCardResultKey;

typedef struct {
    InkGlyph glyph;
    char label[32];
    char value[20];
} SnifferCardResultRow;

/** A verdict, or a list when there are rows: the captures need the space a verdict takes. */
typedef struct {
    char header[32]; // the UID when there is one: "04A1 B2C3 D4E5 F6"
    char info[24]; // a short fact beside the header, or empty

    InkGlyph glyph;
    char title[24];
    // Two lines at most, broken by hand. A line over 100 px ends in "..", so rewording one needs
    // measuring.
    char detail[64];

    SnifferCardResultRow rows[SNIFFER_CARD_RESULT_ROWS];
    uint8_t row_count;
    uint8_t offset; // the first row on screen

    SnifferCardResultKey left;
    SnifferCardResultKey ok;
    SnifferCardResultKey right;
} SnifferCardResult;

/** Move the list by delta rows, stopping at its ends. @return whether it moved */
bool sniffer_card_result_scroll(SnifferCardResult* result, int32_t delta);

void sniffer_card_result_draw(Canvas* canvas, const SnifferCardResult* result);
