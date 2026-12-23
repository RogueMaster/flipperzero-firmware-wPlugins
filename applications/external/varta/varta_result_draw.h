/**
 * @file varta_result_draw.h
 * @brief What a result screen shows, and its drawing. Canvas only, so it also renders on a PC.
 */
#pragma once

#include "ink/ink.h"

typedef struct {
    const char* label; // NULL for a key this screen does not offer
    uint32_t event; // sent when it is pressed
} VartaResultKey;

/** What a verdict says, for the tables that have a row per verdict. */
typedef struct {
    // Beside the words, so a verdict added later cannot get a warning for its words and a default
    // mark in silence. A question mark means no answer was reached and trying again may get one.
    InkGlyph glyph;
    const char* title;
    // Two lines at most, broken by hand, or empty where the title says it all. A line over 100 px
    // ends in "..", so rewording one needs measuring.
    const char* detail;
} VartaResultText;

typedef struct {
    char header[20]; // the ID when there is one: "FF FF FF FF FF"
    char info[20]; // the evidence behind the verdict, or empty
    InkGlyph glyph;
    const char* title;
    char detail[48]; // empty, one line, or two with a line break between them
    VartaResultKey left;
    VartaResultKey ok;
    VartaResultKey right;
} VartaResult;

void varta_result_draw(Canvas* canvas, const VartaResult* result);
