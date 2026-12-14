#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <storage/storage.h>

#define WILDBOAR_DATA_DIR EXT_PATH("apps_data/wildboar_link")
enum {
    SlotReadOnly = 2
};
typedef enum {
    SlotReadOk,
    SlotMissing,
    SlotDamaged,
    SlotUnavailable
} SlotRead;

SlotRead slot_read(File* file, const char* path, uint8_t* out, size_t capacity, size_t* count);
bool slot_write(const char* path, const uint8_t* data, size_t count);
