/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris */

#include "check.h"
#include "text.h"

#include <string.h>

/* Every character is as wide, for the lines to be counted by hand. */
static size_t one(void* context, char character) {
    (void)context;
    (void)character;
    return 1;
}

/* The lines of a text, separated by bars. */
static const char* wrap(const char* text, size_t width) {
    static char out[256];
    size_t used = 0;

    while(*text) {
        size_t length;
        const char* next = text_next_line(text, width, one, NULL, &length);

        CHECK(next > text);
        CHECK(used + length + 2 < sizeof(out));
        memcpy(&out[used], text, length);
        used += length;
        out[used++] = '|';
        text = next;
    }
    out[used] = '\0';
    return out;
}

static void test_a_question_is_written_as_the_models_learnt(void) {
    char out[TEXT_QUESTION_SIZE];

    CHECK(text_normalize("  Which  PIN is Ground ", out) == 19);
    CHECK(strcmp(out, "which pin is ground") == 0);
    CHECK(text_normalize("   ", out) == 0);
    CHECK(out[0] == '\0');
}

static void test_a_long_question_is_cut(void) {
    char question[100];
    char out[TEXT_QUESTION_SIZE];

    memset(question, 'A', sizeof(question) - 1);
    question[sizeof(question) - 1] = '\0';
    CHECK(text_normalize(question, out) == TEXT_QUESTION_SIZE - 1);
    CHECK(strlen(out) == TEXT_QUESTION_SIZE - 1);
}

static void test_words_stay_whole(void) {
    CHECK(strcmp(wrap("a rolling code changes", 10), "a rolling |code |changes|") == 0);
    CHECK(strcmp(wrap("> why\n\nbecause", 10), "> why||because|") == 0);
    CHECK(strcmp(wrap("", 10), "") == 0);
}

static void test_a_space_goes_past_the_end(void) {
    CHECK(strcmp(wrap("rolling codes", 7), "rolling |codes|") == 0);
}

static void test_a_word_longer_than_a_line_is_cut(void) {
    CHECK(strcmp(wrap("abcdefgh ij", 3), "abc|def|gh |ij|") == 0);
    CHECK(strcmp(wrap("ab", 0), "a|b|") == 0);
}

int main(void) {
    test_a_question_is_written_as_the_models_learnt();
    test_a_long_question_is_cut();
    test_words_stay_whole();
    test_a_space_goes_past_the_end();
    test_a_word_longer_than_a_line_is_cut();
    puts("text: ok");
    return 0;
}
