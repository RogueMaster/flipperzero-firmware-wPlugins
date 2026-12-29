#pragma once

#include "grid.h"

/* Internal model queries shared by navigation, themes and the LCD preview. */
enum {
    SectionPinned,
    SectionRecent,
    SectionFolders
};
enum {
    SetLayout,
    SetMark,
    SetRows
};

typedef enum {
    NavGrid, /* across by app, up/down by row, hold for folders */
    NavHorizontal, /* across by app, up/down by folder */
    NavVertical, /* up/down by app, across by folder */
} GridNavigation;

typedef struct {
    const char* name;
    void (*draw)(const Grid* grid, Canvas* canvas);
    GridNavigation navigation;
    uint8_t cols, rows;
    bool joined;
} GridLayoutSpec;

extern const GridLayoutSpec grid_layouts[GridLayoutCount];

typedef struct {
    uint16_t first; /* cell */
    uint8_t n, section; /* the section of its first cell */
} Row;

uint8_t section_count(const Grid* g);
const char* section_name(const Grid* g, uint8_t section);
uint16_t section_size(const Grid* g, uint8_t section);
uint8_t section_of(const Grid* g, uint16_t cell);
uint8_t section_beside(const Grid* g, uint8_t section, int step);
uint16_t rows_for(const Grid* g, uint16_t cells);
uint16_t row_count(const Grid* g);
uint16_t row_of(const Grid* g, uint16_t cell);
Row row_at(const Grid* g, uint16_t row);
