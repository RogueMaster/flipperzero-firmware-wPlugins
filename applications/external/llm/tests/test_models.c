/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris */

/* Runs the .tlm files given as arguments, as the application does. */

#include "check.h"
#include "tiny_llama.h"

#include <string.h>

#define MAX_TOKENS 96
/* What a Flipper may have left in one block, with the application loaded. */
#define LARGEST    ((size_t)112 * 1024)

static bool read_file(void* context, uint32_t offset, void* data, size_t size) {
    return fseek(context, (long)offset, SEEK_SET) == 0 && fread(data, 1, size, context) == size;
}

static void
    answer(FILE* file, const TinyLlamaConfig* config, bool in_memory, char* out, size_t size) {
    TinyLlama* llama = tiny_llama_alloc(read_file, file, config, MAX_TOKENS, in_memory);
    uint32_t tokens[MAX_TOKENS] = {TINY_LLAMA_TOKEN_BEGIN};
    size_t used = 0;

    CHECK(llama != NULL);

    uint32_t asked = 1 + tiny_llama_encode(llama, "what can you do\n", &tokens[1]);
    uint32_t token = tokens[0];

    for(uint32_t count = 0; count < MAX_TOKENS;) {
        float* scores = tiny_llama_forward(llama, token, count);

        CHECK(scores != NULL);
        if(++count < asked) {
            token = tokens[count];
            continue;
        }

        uint32_t next = tiny_llama_sample(llama, scores, 0, 1, 0);
        size_t length;

        if(next == TINY_LLAMA_TOKEN_BEGIN || next == TINY_LLAMA_TOKEN_END) break;

        const char* piece = tiny_llama_decode(llama, token, next, &length);

        CHECK(used + length < size);
        memcpy(&out[used], piece, length);
        used += length;
        token = next;
    }
    out[used] = '\0';
    tiny_llama_free(llama);
}

static void test_model(const char* path) {
    FILE* file = fopen(path, "rb");
    TinyLlamaConfig config;
    char in_memory[512];
    char streamed[512];

    CHECK(file != NULL);
    CHECK(tiny_llama_read_config(read_file, file, &config));
    CHECK(config.max_context >= MAX_TOKENS);
    CHECK(tiny_llama_memory_size(&config, MAX_TOKENS, true) <= LARGEST);
    answer(file, &config, true, in_memory, sizeof(in_memory));
    answer(file, &config, false, streamed, sizeof(streamed));
    CHECK(strcmp(in_memory, streamed) == 0);
    /* A sentence that the fonts of the Flipper can show. */
    CHECK(strlen(in_memory) > 10);
    for(const char* c = in_memory; *c; c++)
        CHECK(*c >= ' ' && *c <= '~');
    fclose(file);
    printf("%s: %s\n", path, in_memory);
}

int main(int argc, char** argv) {
    CHECK(argc > 1);
    for(int i = 1; i < argc; i++)
        test_model(argv[i]);
    return 0;
}
