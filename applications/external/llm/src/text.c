/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris */

#include "text.h"

#include <ctype.h>
#include <stdbool.h>

size_t text_normalize(const char* question, char* out) {
    size_t length = 0;

    for(; *question && length < TEXT_QUESTION_SIZE - 1; question++) {
        bool after_space = length == 0 || out[length - 1] == ' ';

        if(*question == ' ' && after_space) continue;
        out[length++] = (char)tolower((unsigned char)*question);
    }
    if(length > 0 && out[length - 1] == ' ') length--;
    out[length] = '\0';
    return length;
}

const char* text_next_line(
    const char* text,
    size_t width,
    text_width_fn measure,
    void* context,
    size_t* length) {
    const char* after_word = NULL;
    const char* end = text;
    size_t used = 0;

    for(; *end && *end != '\n'; end++) {
        used += measure(context, *end);
        if(used > width && *end != ' ') {
            /* At least one character, or the text never ends. */
            if(after_word)
                end = after_word;
            else if(end == text)
                end++;
            *length = (size_t)(end - text);
            return end;
        }
        if(*end == ' ') after_word = end + 1;
    }
    *length = (size_t)(end - text);
    return *end ? end + 1 : end;
}
