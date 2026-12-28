#pragma once

#include "database.h"

typedef struct {
    CeptText heading;
    CeptText body;
    int known;
} CeptBand;

typedef struct {
    CeptText number;
    CeptText unit;
    uint64_t hz;
} CeptFrequency;

typedef struct {
    CeptText heading;
    CeptText body;
    CeptText privileges;
    CeptText notes;
    CeptFrequency lower;
    CeptFrequency upper;
    CeptText range_suffix;
    bool combinable;
    bool combined;
} CeptSection;

typedef struct {
    CeptText bands;
    CeptBand band;
    CeptBand selected;
    bool empty_section;
} CeptSections;

CeptBand cept_take_band(CeptText* source);
bool cept_next_section(CeptSections* sections, CeptSection* section);
