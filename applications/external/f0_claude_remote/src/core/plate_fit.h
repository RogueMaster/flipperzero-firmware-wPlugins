#pragma once

#include <stddef.h>

#include "layout.h"

typedef struct {
    size_t least;
    size_t most;
} PlateFitRange;

typedef struct {
    size_t before;
    size_t width;
    size_t after;
} PlateFitLabel;

/* The widths ascend: what both halves together may take, the joint between them left out. */
typedef struct {
    const PlateFitRange* widths;
    size_t width_count;
    size_t least[LayoutGestureMAX];
} PlateFitPlate;

size_t plate_fit_most(const PlateFitPlate* plate);

void plate_fit(
    const PlateFitPlate* plate,
    const PlateFitLabel labels[LayoutGestureMAX],
    size_t widths[LayoutGestureMAX]);

size_t plate_fit_offset(size_t width, const PlateFitLabel* label);
