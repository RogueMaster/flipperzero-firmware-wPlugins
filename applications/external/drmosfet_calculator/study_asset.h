#pragma once
#include <stdbool.h>
#include <stddef.h>
#define STUDY_LESSONS    78u
#define STUDY_RECORD_CAP 256u
/* One lesson, one language: formula needs only the legend; example needs use and description. */
bool study_asset_load(
    unsigned ordinal,
    bool polish,
    bool example,
    char first[STUDY_RECORD_CAP],
    char second[STUDY_RECORD_CAP]);
