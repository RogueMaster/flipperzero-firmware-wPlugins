/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "sniff_names.h"

#define SNIFF_SUMMARY_BYTES 96U

typedef enum {
    SniffLowMemory, /* no usable ring: only Back works */
    SniffBusy,
    SniffRecording,
    SniffSaved, /* the picture after saving */
    SniffDone, /* summary of the trace */
    SniffFiles, /* saved traces */
    SniffList,
    SniffMessage,
} SniffState;

typedef struct SniffUi SniffUi;

/* Called on the UI thread. None of them may block. */
typedef struct {
    void (*record)(void* context, SniffProtocol protocol);
    void (*stop)(void* context); /* ask a running capture to end */
    void (*suggest)(void* context, char* name, size_t size); /* a name to save as */
    void (*save)(void* context, const char* name); /* the name stays until SniffDone */
    void (*list)(void* context); /* ends in sniff_ui_files() and SniffFiles */
    void (*open)(void* context, size_t file); /* ends in sniff_ui_trace() and SniffDone */
} SniffUiActions;

SniffUi* sniff_ui_alloc(const SniffUiActions* actions, void* context);
/* Returns when the user leaves the app. Never leaves a running capture behind. */
void sniff_ui_run(SniffUi* ui);
void sniff_ui_free(SniffUi* ui);

/* Safe from the worker. Only sniff_ui_state() asks for a redraw. */
void sniff_ui_state(SniffUi* ui, SniffState state);
void sniff_ui_message(
    SniffUi* ui,
    const char* title,
    const char* note); /* NULL keeps the old text */
/* Up to three summary lines, and the trace the user may look through (NULL: none).
 * The log may only change while the state is SniffBusy or SniffRecording. */
void sniff_ui_trace(SniffUi* ui, const SniffLog* log, const char* summary);
/* Names of the saved traces. They must stay until the state is SniffBusy again. */
void sniff_ui_files(
    SniffUi* ui,
    const char (*names)[SNIFF_NAME_BYTES],
    size_t count,
    size_t selected);
/* The capture ring there is memory for, for the menu title. Below SNIFF_LIVE_RING_MIN
 * the restart advice is shown instead, and the user can only leave. Call it before
 * sniff_ui_run(), and again after a change while the state is SniffBusy. */
#define SNIFF_UI_NO_DECODER 255U /* instead of a size: its plugin did not load */
void sniff_ui_buffer(SniffUi* ui, uint32_t ring_kib);
