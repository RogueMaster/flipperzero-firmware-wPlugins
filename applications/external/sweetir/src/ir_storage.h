#pragma once

#include <infrared.h>
#include <storage/storage.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SWEETIR_IR_DIR          EXT_PATH("infrared")
#define SWEETIR_DEFAULT_IR_FILE EXT_PATH("infrared/Remote.ir")

/* Tells whether the app has a button for a signal with this name. */
typedef bool (*IrStorageNameFilter)(const char* name);

/* Only signals accepted by the filter are kept in memory. */
void ir_storage_init(IrStorageNameFilter filter);
void ir_storage_set_path(const char* path);
void ir_storage_get_name(char* out, size_t out_size);
void ir_storage_ensure_file(void);
bool ir_storage_recover(Storage* storage, const char* path);
bool ir_storage_has_button(const char* name);
bool ir_storage_send_button(const char* name);
bool ir_storage_save_parsed(const char* name, const InfraredMessage* message);
bool ir_storage_save_raw(const char* name, const uint32_t* timings, size_t timings_cnt);
void ir_storage_free(void);
