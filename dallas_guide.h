#pragma once

// What the Test screen shows, one page for each value.
typedef struct {
    const char* name; // as on the Test screen
    const char* text;
} DallasGuidePage;

#define DALLAS_GUIDE_PAGES (8)

extern const DallasGuidePage dallas_guide[DALLAS_GUIDE_PAGES];
