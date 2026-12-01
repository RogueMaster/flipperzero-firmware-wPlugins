/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 C. Conrad Cady */

/* Word wrapping, shared by the app and the previewer.
 *
 * The app measures text through the canvas and the previewer through u8g2, so
 * the measuring is passed in and the wrapping itself lives in one place. It is
 * used both for long names on the game screen and for the wrapped pages, which
 * is why it is worth not having two copies of: the two already drifted once
 * when they were separately written.
 *
 * This is a header of static functions rather than a .c file because the app is
 * built from "*.c*" globs and the previewer from an explicit list; including it
 * keeps each side's build unchanged.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>

/* Width of `text` in the font currently selected, in pixels. */
typedef int32_t (*TextMeasureFn)(void* ctx, const char* text);

/* Copy the next display line of `p` into `out`, breaking at spaces so the line
 * measures no wider than `max_width`. Returns the start of the following line.
 *
 * A single word wider than the screen is split mid-word rather than left
 * intact, so this can never loop forever; taking at least one character
 * guarantees the caller makes progress. */
static const char* text_wrap_next_line(
    const char* p,
    char* out,
    size_t out_size,
    int32_t max_width,
    TextMeasureFn measure,
    void* ctx) {
    size_t n = 0;
    out[0] = '\0';

    while(*p == ' ')
        p++;

    while(*p && *p != '\n') {
        /* Skip the separators between words. Without this the scan below reads
         * a zero-length "word" at every space and the line never gets past its
         * first word. */
        while(*p == ' ')
            p++;
        if(!*p || *p == '\n') break;

        const char* word = p;
        while(*p && *p != ' ' && *p != '\n')
            p++;
        size_t wlen = (size_t)(p - word);
        size_t sep = n ? 1 : 0;

        /* Try the word whole, if it could fit at all. */
        if(n + sep + wlen < out_size) {
            if(sep) out[n] = ' ';
            memcpy(out + n + sep, word, wlen);
            out[n + sep + wlen] = '\0';

            if(measure(ctx, out) <= max_width) {
                n += sep + wlen;
                continue; /* accepted; p is already past the word */
            }
            out[n] = '\0'; /* undo */
        }

        if(n == 0) {
            /* The line is empty and this word alone is too wide, so split it
             * mid-word. This is the only case where that is acceptable. */
            size_t take = 0;
            while(take < wlen && take + 1 < out_size) {
                out[take] = word[take];
                out[take + 1] = '\0';
                if(measure(ctx, out) > max_width) {
                    out[take] = '\0';
                    break;
                }
                take++;
            }
            if(take == 0) {
                out[0] = word[0];
                out[1] = '\0';
                take = 1;
            }
            n = take;
            p = word + take;
        } else {
            p = word; /* start the next line with it */
        }
        break;
    }

    if(*p == '\n') p++;
    return p;
}
