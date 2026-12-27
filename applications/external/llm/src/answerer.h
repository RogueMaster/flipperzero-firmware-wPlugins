/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris */

/* A thread that answers a question with a language model. */
#ifndef ANSWERER_H
#define ANSWERER_H

struct answerer;

/* Called from the thread of the answerer when its text has changed. */
typedef void (*answerer_fn)(void *context);

struct answerer *answerer_alloc(answerer_fn changed, void *context);

/* Stops answering first. */
void answerer_free(struct answerer *answerer);

/* Starts to answer a question, as it was typed, with a .tlm file. */
void answerer_start(struct answerer *answerer, const char *model_path,
		    const char *question);

/* Stops answering, and waits for the end of the thread. */
void answerer_stop(struct answerer *answerer);

/* The question and its answer so far. Always terminated, even while written. */
const char *answerer_get_text(const struct answerer *answerer);

#endif
