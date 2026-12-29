#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum {
    CEPT_COUNTRIES = 250,
    CEPT_FIELDS = 8,
    CEPT_MAX_FILE = 4 * 1024 * 1024,
    CEPT_MAX_TEXT = 48000,
    CEPT_CLASSES = 3,
    CEPT_BAND_COUNT = 33,
    CEPT_PREFIX_MAX = 8,
};

typedef enum {
    CeptName,
    CeptSearchKey,
    CeptBands,
    CeptDetails = CeptBands + CEPT_CLASSES,
} CeptColumn;

typedef bool (*CeptRead)(void* source, uint32_t offset, void* buffer, size_t size);

typedef struct {
    CeptRead read;
    void* source;
    unsigned countries;
    char edition[11];
    uint32_t offsets[CEPT_COUNTRIES * CEPT_FIELDS + 1];
} CeptDatabase;

typedef struct {
    const char* text;
    size_t length;
} CeptText;

typedef struct {
    char code[CEPT_PREFIX_MAX + 1];
    CeptText paragraph;
} CeptPrefixChoice;

bool cept_open(CeptDatabase* db, CeptRead read, void* source, uint32_t size);
size_t cept_field_size(const CeptDatabase* db, unsigned country, unsigned column);
bool cept_field(
    const CeptDatabase* db,
    unsigned country,
    unsigned column,
    char* text,
    size_t capacity);

extern const char* const cept_band_names[CEPT_BAND_COUNT];
CeptText cept_take(CeptText* source, const char* separator);
bool cept_note(CeptText line);
int cept_band_index(CeptText heading);
CeptText cept_prefix_sections(const char* details, unsigned kind);
size_t cept_prefix_choices(const char* details, CeptPrefixChoice* choices, size_t capacity);
CeptText cept_prefix_annotation(const CeptPrefixChoice* choices, size_t count, size_t index);
