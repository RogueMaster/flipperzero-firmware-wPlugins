#pragma once

#include <furi.h>

#define EMPTY_ACTION_INDEX -1

struct Item;

void action_ql_resolve(
    void* context,
    const FuriString* action_path,
    FuriString* new_path,
    FuriString* error);

/** Transmit the selected item and put any failure message in error. */
void action_tx(void* context, struct Item* item, FuriString* error);
