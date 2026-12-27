/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris */

/*
 * The texts of the application: what the models are asked, and the lines of
 * what they answer. Nothing here needs the Flipper.
 */
#ifndef TEXT_H
#define TEXT_H

#include <stddef.h>

/* Longest question, with its terminator. The answer has to fit the model too */
#define TEXT_QUESTION_SIZE 48

/* Width of a character on the screen, in pixels. */
typedef size_t (*text_width_fn)(void* context, char character);

/*
 * Writes a question as the models learnt them: lowercase, single spaces.
 * `out` has room for TEXT_QUESTION_SIZE bytes. Returns the length.
 */
size_t text_normalize(const char* question, char* out);

/*
 * Returns where the line after the one of `text` starts, for lines of `width`
 * pixels. Words stay whole unless they are longer than a line, and a space may
 * go past the end, where it does not show. *length gets the size of the line,
 * without its line feed.
 */
const char* text_next_line(
    const char* text,
    size_t width,
    text_width_fn measure,
    void* context,
    size_t* length);

#endif
