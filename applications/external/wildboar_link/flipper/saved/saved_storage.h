#pragma once
#include "saved_data.h"
#include "slots.h"

SlotRead saved_storage_load(SavedData* data, uint8_t* slot);
bool saved_storage_write(SavedData* data, uint8_t* slot);
bool saved_storage_export(const SavedData* data, uint32_t timestamp);
const char* saved_log_name(uint8_t kind);
