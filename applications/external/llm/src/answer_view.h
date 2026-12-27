/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris */

/* The screen of an answer, which scrolls and never cuts a word. */
#ifndef ANSWER_VIEW_H
#define ANSWER_VIEW_H

#include <gui/view.h>

struct answer_view;

struct answer_view* answer_view_alloc(void);
void answer_view_free(struct answer_view* answer);
View* answer_view_get_view(struct answer_view* answer);

/* Shows a text from its first line. It is not copied, and may grow. */
void answer_view_set_text(struct answer_view* answer, const char* text);

/* Draws the text again, once it has grown. */
void answer_view_update(struct answer_view* answer);

#endif
