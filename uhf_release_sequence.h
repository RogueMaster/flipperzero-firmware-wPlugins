#pragma once

#include <stdbool.h>

typedef void (*SeaderUhfReleaseCallback)(void* context);

typedef struct {
    void* context;
    bool plugin_active;
    bool manager_active;
    SeaderUhfReleaseCallback plugin_end;
    SeaderUhfReleaseCallback plugin_free;
    SeaderUhfReleaseCallback manager_unload;
} SeaderUhfReleaseSequence;

void seader_uhf_release_sequence_run(const SeaderUhfReleaseSequence* sequence);
