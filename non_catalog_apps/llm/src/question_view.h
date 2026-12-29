/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris */

/* The screen where a question is written. */
#ifndef QUESTION_VIEW_H
#define QUESTION_VIEW_H

#include <gui/view.h>

struct question_view;

/* Called when the question is ready. */
typedef void (*question_view_fn)(void* context);

struct question_view* question_view_alloc(question_view_fn sent, void* context);
void question_view_free(struct question_view* question);
View* question_view_get_view(struct question_view* question);

/* Starts an empty question. The title is copied. */
void question_view_reset(struct question_view* question, const char* title);

/* Keeps the question, to be edited or replaced by the next key. */
void question_view_edit(struct question_view* question);

/* Copies the question in `text`, of TEXT_QUESTION_SIZE bytes. */
void question_view_read(struct question_view* question, char* text);

#endif
