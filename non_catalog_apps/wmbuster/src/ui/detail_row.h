#pragma once
/* One label/value row of the detail screen. No furi includes, so what builds
 * rows can be tested on the host. */

typedef struct {
    char label[12];
    char value[20];
} DetailRow;
