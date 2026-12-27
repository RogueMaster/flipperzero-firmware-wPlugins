// The node store's file, on the Flipper's SD card (mt_store.h says what is in it).
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "mt_store.h"

#include <storage/storage.h>

#define MT_STORE_PATH APP_DATA_PATH("nodes.db")

typedef struct MtStoreFile MtStoreFile;

// Opens it: made (empty slots, half a megabyte) the first time, grown from version 1 when it is
// that. NULL without a card.
MtStoreFile* mt_store_file_open(Storage* storage);
void mt_store_file_close(MtStoreFile* store);

// Writes what is known now of a node, merged with what the store had. False when full.
bool mt_store_file_put(MtStoreFile* store, const MtStoreRecord* now);
// Every node in the store, in no order. Any thread (the store keeps to one at a time).
void mt_store_file_scan(
    MtStoreFile* store,
    void (*callback)(void* context, const MtStoreRecord* record),
    void* context);

// What the store has of a node; false when nothing.
bool mt_store_file_get(MtStoreFile* store, uint32_t num, MtStoreRecord* out);
