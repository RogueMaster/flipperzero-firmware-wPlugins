#include "store.h"

#include "../config.h"

struct FlipperLogStore {
    FuriMutex* mutex;
    FlipperLogLine** lines;
    size_t capacity;
    size_t head;
    size_t count;
    size_t bytes;
    uint32_t first_sequence;
};

static size_t flipperlog_store_line_size(size_t length) {
    return sizeof(FlipperLogLine) + length + 1;
}

static void flipperlog_store_drop_oldest(FlipperLogStore* store) {
    FlipperLogLine* line = store->lines[store->head];

    store->bytes -= flipperlog_store_line_size(strlen(line->text));
    free(line);

    store->head = (store->head + 1) % store->capacity;
    store->count--;
    store->first_sequence++;
}

FlipperLogStore* flipperlog_store_alloc(size_t capacity) {
    furi_assert(capacity > 0);

    FlipperLogStore* store = malloc(sizeof(FlipperLogStore));
    store->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    store->lines = malloc(sizeof(FlipperLogLine*) * capacity);
    store->capacity = capacity;

    return store;
}

void flipperlog_store_free(FlipperLogStore* store) {
    furi_assert(store);

    flipperlog_store_clear(store);
    furi_mutex_free(store->mutex);
    free(store->lines);
    free(store);
}

void flipperlog_store_set_capacity(FlipperLogStore* store, size_t capacity) {
    furi_assert(store);
    furi_assert(capacity > 0);

    flipperlog_store_lock(store);

    if(capacity != store->capacity) {
        while(store->count > capacity) {
            flipperlog_store_drop_oldest(store);
        }

        FlipperLogLine** lines = malloc(sizeof(FlipperLogLine*) * capacity);
        for(size_t i = 0; i < store->count; i++) {
            lines[i] = store->lines[(store->head + i) % store->capacity];
        }

        free(store->lines);
        store->lines = lines;
        store->capacity = capacity;
        store->head = 0;
    }

    flipperlog_store_unlock(store);
}

void flipperlog_store_push(
    FlipperLogStore* store,
    FlipperLogRecordType type,
    uint32_t uptime,
    uint32_t clock,
    const char* text,
    size_t length) {
    furi_assert(store);
    furi_assert(text);

    const size_t size = flipperlog_store_line_size(length);

    flipperlog_store_lock(store);

    while(store->count == store->capacity ||
          (store->count > 0 && store->bytes + size > FLIPPERLOG_STORE_BYTES_MAX)) {
        flipperlog_store_drop_oldest(store);
    }

    FlipperLogLine* line = malloc(size);
    line->type = type;
    line->uptime = uptime;
    line->clock = clock;
    memcpy(line->text, text, length);
    line->text[length] = '\0';

    store->lines[(store->head + store->count) % store->capacity] = line;
    store->count++;
    store->bytes += size;

    flipperlog_store_unlock(store);
}

void flipperlog_store_clear(FlipperLogStore* store) {
    furi_assert(store);

    flipperlog_store_lock(store);

    while(store->count > 0) {
        flipperlog_store_drop_oldest(store);
    }

    flipperlog_store_unlock(store);
}

void flipperlog_store_lock(FlipperLogStore* store) {
    furi_check(furi_mutex_acquire(store->mutex, FuriWaitForever) == FuriStatusOk);
}

void flipperlog_store_unlock(FlipperLogStore* store) {
    furi_check(furi_mutex_release(store->mutex) == FuriStatusOk);
}

size_t flipperlog_store_count(const FlipperLogStore* store) {
    return store->count;
}

uint32_t flipperlog_store_first_sequence(const FlipperLogStore* store) {
    return store->first_sequence;
}

const FlipperLogLine* flipperlog_store_get(const FlipperLogStore* store, size_t index) {
    furi_assert(index < store->count);

    return store->lines[(store->head + index) % store->capacity];
}
