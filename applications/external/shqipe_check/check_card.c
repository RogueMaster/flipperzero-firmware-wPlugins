#include "shqipe_check.h"

#include <furi_hal_random.h>

#define TEMP_FILE   CHECK_DIR "/card_test.tmp"
#define BLOCK_SIZE  4096
#define BLOCK_COUNT 16 // 64 KiB in all
#define TEST_KIB    (BLOCK_SIZE * BLOCK_COUNT / 1024)
#define MIN_FREE    (2ull * BLOCK_SIZE * BLOCK_COUNT)
#define MIB         (1024ull * 1024ull)

static void card_set_progress(CheckApp* app, size_t blocks_done) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    app->s.card.progress = (uint8_t)(blocks_done * 100 / (BLOCK_COUNT * 2));
    furi_mutex_release(app->mutex);
}

// xorshift32: the same seed always gives the same block, so the read pass needs no second buffer
static uint32_t pattern_next(uint32_t* state) {
    uint32_t x = *state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *state = x;
    return x;
}

static uint32_t block_seed(uint32_t seed, size_t block) {
    uint32_t mixed = seed ^ (uint32_t)(block + 1) * 0x9E3779B9u;
    return mixed ? mixed : 1; // xorshift stays at 0 forever
}

static void block_fill(uint8_t* data, uint32_t seed) {
    for(size_t i = 0; i < BLOCK_SIZE; i++)
        data[i] = (uint8_t)pattern_next(&seed);
}

static bool block_matches(const uint8_t* data, uint32_t seed) {
    for(size_t i = 0; i < BLOCK_SIZE; i++) {
        if(data[i] != (uint8_t)pattern_next(&seed)) return false;
    }
    return true;
}

static uint32_t kib_per_second(uint32_t ticks) {
    uint32_t ms = ticks * 1000 / furi_kernel_get_tick_frequency();
    if(ms == 0) ms = 1;
    return TEST_KIB * 1000 / ms;
}

static CardError card_write_pass(CheckApp* app, uint8_t* block, uint32_t seed, uint32_t* speed) {
    CardError error = CardErrorNone;
    File* file = storage_file_alloc(app->storage);
    if(!storage_file_open(file, TEMP_FILE, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        error = CardErrorWrite;
    }
    uint32_t started = furi_get_tick();
    for(size_t i = 0; i < BLOCK_COUNT && error == CardErrorNone; i++) {
        block_fill(block, block_seed(seed, i));
        if(app->card_cancel) {
            error = CardErrorCancelled;
        } else if(storage_file_write(file, block, BLOCK_SIZE) != BLOCK_SIZE) {
            error = CardErrorWrite;
        }
        card_set_progress(app, i + 1);
    }
    // the speed counts the time until the data is really on the card
    if(error == CardErrorNone && !storage_file_sync(file)) error = CardErrorWrite;
    *speed = kib_per_second(furi_get_tick() - started);
    storage_file_close(file);
    storage_file_free(file);
    return error;
}

static CardError card_read_pass(CheckApp* app, uint8_t* block, uint32_t seed, uint32_t* speed) {
    CardError error = CardErrorNone;
    File* file = storage_file_alloc(app->storage);
    if(!storage_file_open(file, TEMP_FILE, FSAM_READ, FSOM_OPEN_EXISTING)) {
        error = CardErrorRead;
    }
    uint32_t started = furi_get_tick();
    for(size_t i = 0; i < BLOCK_COUNT && error == CardErrorNone; i++) {
        if(app->card_cancel) {
            error = CardErrorCancelled;
        } else if(storage_file_read(file, block, BLOCK_SIZE) != BLOCK_SIZE) {
            error = CardErrorRead;
        } else if(!block_matches(block, block_seed(seed, i))) {
            error = CardErrorMismatch;
        }
        card_set_progress(app, BLOCK_COUNT + i + 1);
    }
    *speed = kib_per_second(furi_get_tick() - started);
    storage_file_close(file);
    storage_file_free(file);
    return error;
}

static CardError card_measure_space(CheckApp* app, CardReading* reading) {
    if(storage_sd_status(app->storage) != FSE_OK) return CardErrorNoCard;
    uint64_t total = 0;
    uint64_t free_bytes = 0;
    if(storage_common_fs_info(app->storage, STORAGE_EXT_PATH_PREFIX, &total, &free_bytes) !=
       FSE_OK) {
        return CardErrorNoCard;
    }
    reading->total_mib = (uint32_t)(total / MIB);
    reading->free_mib = (uint32_t)(free_bytes / MIB);
    return free_bytes < MIN_FREE ? CardErrorFull : CardErrorNone;
}

static void card_run(CheckApp* app, CardReading* reading) {
    reading->error = card_measure_space(app, reading);
    if(reading->error != CardErrorNone) return;

    storage_simply_mkdir(app->storage, EXT_PATH("apps_data"));
    storage_simply_mkdir(app->storage, CHECK_DIR);
    uint8_t* block = malloc(BLOCK_SIZE);
    uint32_t seed = furi_hal_random_get();

    reading->error = card_write_pass(app, block, seed, &reading->write_kib_s);
    if(reading->error == CardErrorNone) {
        reading->error = card_read_pass(app, block, seed, &reading->read_kib_s);
    }
    storage_simply_remove(app->storage, TEMP_FILE);
    free(block);
}

static int32_t card_worker(void* context) {
    CheckApp* app = context;
    CardReading reading = {0};
    card_run(app, &reading);
    reading.state = CardDone;
    reading.progress = 100;
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    app->s.card = reading;
    furi_mutex_release(app->mutex);
    return 0;
}

void check_card_start(CheckApp* app) {
    furi_check(!app->card_thread);
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    memset(&app->s.card, 0, sizeof(CardReading));
    app->s.card.state = CardRunning;
    furi_mutex_release(app->mutex);
    app->card_cancel = false;
    app->card_thread = furi_thread_alloc_ex("ShqipeCheckCard", 2048, card_worker, app);
    furi_thread_start(app->card_thread);
}

void check_card_stop(CheckApp* app) {
    if(!app->card_thread) return;
    app->card_cancel = true;
    furi_thread_join(app->card_thread);
    furi_thread_free(app->card_thread);
    app->card_thread = NULL;
}
