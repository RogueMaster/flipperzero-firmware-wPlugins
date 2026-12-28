/* Host-test harness: fake storage + fake UI hooks used by the test driver. */
#pragma once
#include <furi.h>
#include "fmp.h"

/* Provided by file_manager.c when compiled with -DFMP_HOST_TEST. */
FmpApp* fmp_host_alloc(void);
void fmp_host_free(FmpApp* app);

/* ---- fake storage ------------------------------------------------------- */

Storage* fake_storage_instance(void);
void fake_storage_init(const char* root_dir);
const char* fake_host_path(const char* path, char* out, size_t out_size);

/* Fault injection: allow at most `bytes` more bytes to be written through the
 * fake storage API. -1 disables the limit. Counters reset when set. */
void fake_storage_limit_writes(int64_t bytes);
void fake_storage_reset_write_limit(void);
int64_t fake_storage_bytes_written(void);
/* Fault injection for reads: allow at most `bytes` more bytes to be read
 * through storage_file_read (-1 disables). Lets a test force a short read. */
void fake_storage_limit_reads(int64_t bytes);

/* Host-side helpers for building fixtures; paths are device paths ("/ext/..."). */
bool fake_host_mkdir(const char* path);
bool fake_host_write(const char* path, const void* data, size_t len);
bool fake_host_write_str(const char* path, const char* text);
bool fake_host_exists(const char* path);
bool fake_host_is_dir(const char* path);
uint64_t fake_host_size(const char* path);
size_t fake_host_read(const char* path, void* out, size_t max);
int fake_host_count_entries(const char* dir_path); /* excluding . and .. */

/* ---- fake UI / dispatcher ----------------------------------------------- */

void fake_canvas_reset(void);
const Canvas* fake_render(FmpApp* app);
int fake_count_on(void);
int fake_oob_count(void); /* pixels drawn outside the 128x64 screen since last reset */
bool fake_pixel(int x, int y);

/* Routes an input event the way ViewDispatcher does: current view's input
 * callback first, then the navigation callback on unconsumed Back. */
void fake_input(FmpApp* app, InputKey key, InputType type);
void fake_tap(FmpApp* app, InputKey key); /* Short */
void fake_hold(FmpApp* app, InputKey key); /* Long */
void fake_back(FmpApp* app);               /* Short Back */
void fake_ok(FmpApp* app);                 /* Short OK */
void fake_long_ok(FmpApp* app);            /* Long OK */

/* Simulates accepting the keyboard with `text` (Short OK in the text input). */
bool fake_text_submit(FmpApp* app, const char* text);
bool fake_text_visible(FmpApp* app);

/* Runs dispatcher ticks until the UI no longer needs them, a conflict prompt
 * is shown, or max_ticks is reached. Returns number of ticks executed. */
int fake_run_ticks(FmpApp* app, int max_ticks);
int fake_vibro_count(void);
