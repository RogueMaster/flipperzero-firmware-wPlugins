// SPDX-FileCopyrightText: 2026 LENIX Network Solutions e.U.
// SPDX-License-Identifier: GPL-3.0-only

#pragma once

#include "block_trial.h"

typedef struct TagReader TagReader;

typedef enum {
    ReadWaiting,
    ReadComplete,
    ReadTimeout,
    ReadUnsupported,
    ReadGeometryError,
    ReadBlockError,
    ReadTagChanged,
    ReadCommunicationError,
} ReadResult;

TagReader* reader_start(void);
TagReader* reader_preflight(void);
bool reader_snapshot(TagReader* reader, TrialScan* output);
TagReader* reader_attempt(BlockTrial* trial, const TrialConsent* consent);
// Poll from the dispatcher. Only a complete result replaces the caller's data.
ReadResult reader_poll(TagReader* reader, TagReading* output);
// Always call from the dispatcher, including on Back and timeout.
void reader_free(TagReader* reader);
