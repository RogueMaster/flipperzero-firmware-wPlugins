/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris */

#include "answerer.h"

#include "text.h"
#include "tiny_llama.h"

#include <furi.h>
#include <storage/storage.h>

#define TAG "LlmAnswerer"

#define STACK_SIZE (2 * 1024)
#define TEXT_SIZE  512
/* The question and the answer, in tokens. */
#define MAX_TOKENS 96
/* Left to the rest of the system, and to the overhead of the heap. */
#define FREE_HEAP  (8 * 1024)

struct answerer {
    FuriThread* thread;
    answerer_fn changed;
    void* context;
    volatile bool stop;
    FuriString* model_path;
    /* What the models know: the question, then a line feed. */
    char question[TEXT_QUESTION_SIZE + 1];
    /* The last byte is always a terminator. */
    char text[TEXT_SIZE];
    size_t text_length;
    File* file;
};

/*
 * Adds to the text. The screen may be reading it: the terminator is replaced
 * last, once what follows it is complete.
 */
static void append(struct answerer* answerer, const char* text, size_t length) {
    char* end = &answerer->text[answerer->text_length];

    length = MIN(length, TEXT_SIZE - 1 - answerer->text_length);
    if(length == 0) return;
    memcpy(end + 1, text + 1, length - 1);
    end[length] = '\0';
    __atomic_store_n(end, text[0], __ATOMIC_RELEASE);
    answerer->text_length += length;
    answerer->changed(answerer->context);
}

static bool read_model(void* context, uint32_t offset, void* data, size_t size) {
    struct answerer* answerer = context;

    return storage_file_seek(answerer->file, offset, true) &&
           storage_file_read(answerer->file, data, size) == size;
}

/* Returns false when the model cannot be read. */
static bool write_answer(struct answerer* answerer, TinyLlama* llama, uint32_t max_tokens) {
    uint32_t tokens[TEXT_QUESTION_SIZE + 1] = {TINY_LLAMA_TOKEN_BEGIN};
    uint32_t asked = 1 + tiny_llama_encode(llama, answerer->question, &tokens[1]);
    uint32_t token = tokens[0];
    uint32_t count = 0;
    uint32_t start = furi_get_tick();

    while(count < max_tokens && !answerer->stop) {
        float* scores = tiny_llama_forward(llama, token, count);

        if(!scores) return false;
        if(++count < asked) {
            token = tokens[count];
            continue;
        }

        uint32_t next = tiny_llama_sample(llama, scores, 0.0f, 1.0f, 0.0f);
        size_t length;

        if(next == TINY_LLAMA_TOKEN_BEGIN || next == TINY_LLAMA_TOKEN_END) break;

        const char* piece = tiny_llama_decode(llama, token, next, &length);

        append(answerer, piece, length);
        token = next;
    }
    FURI_LOG_I(TAG, "%lu tokens in %lu ms", count, furi_get_tick() - start);
    return true;
}

/* Returns what went wrong, or NULL. */
static const char* run_model(struct answerer* answerer) {
    TinyLlamaConfig config;

    if(!storage_file_open(
           answerer->file,
           furi_string_get_cstr(answerer->model_path),
           FSAM_READ,
           FSOM_OPEN_EXISTING))
        return "Cannot open the model";
    if(!tiny_llama_read_config(read_model, answerer, &config)) return "Unsupported model";

    /* Read from the SD card for each token, a model is much slower. */
    uint32_t max_tokens = MIN(config.max_context, (uint32_t)MAX_TOKENS);
    size_t least = tiny_llama_memory_size(&config, max_tokens, false);
    size_t most = tiny_llama_memory_size(&config, max_tokens, true);
    size_t heap = memmgr_get_free_heap();
    size_t block = memmgr_heap_get_max_free_block();

    if(least + FREE_HEAP > heap) return "Not enough memory";

    bool in_memory = most + FREE_HEAP <= heap && most <= block;

    FURI_LOG_I(
        TAG,
        "%zu bytes, %zu free, block of %zu: %s",
        most,
        heap,
        block,
        in_memory ? "in memory" : "from the SD card");

    TinyLlama* llama = tiny_llama_alloc(read_model, answerer, &config, max_tokens, in_memory);

    if(!llama) return "Cannot read the model";

    bool done = write_answer(answerer, llama, max_tokens);

    tiny_llama_free(llama);
    return done ? NULL : "\nCannot read the SD card";
}

static int32_t answerer_thread(void* context) {
    struct answerer* answerer = context;
    Storage* storage = furi_record_open(RECORD_STORAGE);

    answerer->file = storage_file_alloc(storage);

    const char* error = run_model(answerer);

    if(error) append(answerer, error, strlen(error));
    storage_file_free(answerer->file);
    furi_record_close(RECORD_STORAGE);
    return 0;
}

struct answerer* answerer_alloc(answerer_fn changed, void* context) {
    struct answerer* answerer = malloc(sizeof(*answerer));

    answerer->changed = changed;
    answerer->context = context;
    answerer->model_path = furi_string_alloc();
    answerer->thread = furi_thread_alloc_ex(TAG, STACK_SIZE, answerer_thread, answerer);
    return answerer;
}

void answerer_free(struct answerer* answerer) {
    answerer_stop(answerer);
    furi_thread_free(answerer->thread);
    furi_string_free(answerer->model_path);
    free(answerer);
}

void answerer_start(struct answerer* answerer, const char* model_path, const char* question) {
    answerer_stop(answerer);
    answerer->stop = false;
    furi_string_set(answerer->model_path, model_path);

    size_t length = text_normalize(question, answerer->question);

    memset(answerer->text, 0, sizeof(answerer->text));
    answerer->text_length =
        snprintf(answerer->text, sizeof(answerer->text), "> %s\n\n", answerer->question);
    answerer->question[length] = '\n';
    answerer->question[length + 1] = '\0';
    furi_thread_start(answerer->thread);
}

void answerer_stop(struct answerer* answerer) {
    answerer->stop = true;
    furi_thread_join(answerer->thread);
}

const char* answerer_get_text(const struct answerer* answerer) {
    return answerer->text;
}
