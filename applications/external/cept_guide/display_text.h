#pragma once

#include "database.h"

enum {
    CEPT_COLUMNS = 25,
    CEPT_LINE_BYTES = CEPT_COLUMNS * 2 + 1,
    CEPT_CALLSIGN_MAX = 23,
    CEPT_CALLSIGN_BYTES = CEPT_PREFIX_MAX + CEPT_CALLSIGN_MAX + 2,
};

typedef struct {
    char title[CEPT_LINE_BYTES];
    char right[CEPT_LINE_BYTES];
    char second[CEPT_LINE_BYTES];
    bool second_right;
} CeptHeader;

/* Wrap at a space where possible. The source span advances by the consumed UTF-8 bytes. */
void cept_display_line(CeptText* source, unsigned columns, char output[CEPT_LINE_BYTES]);

void cept_callsign(char output[CEPT_CALLSIGN_BYTES], const char* prefix, const char* callsign);
void cept_header(CeptHeader* header, const char* title, const char* prefix, const char* callsign);
void cept_section_footer(
    char output[CEPT_LINE_BYTES],
    bool english,
    bool sections,
    bool bands,
    bool notes,
    bool prefixes);
