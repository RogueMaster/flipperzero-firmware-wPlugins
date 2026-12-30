// SPDX-FileCopyrightText: 2026 LENIX Network Solutions e.U.
// SPDX-License-Identifier: GPL-3.0-only

#pragma once
#include "block_trial.h"
#include "lock_read.h"

// Borrowed buffers and poller are valid only inside the current Ready event.
typedef struct {
    Iso15693_3Poller* iso;
    BitBuffer* tx;
    BitBuffer* rx;
    TagReading target;
    const BlockTrial* transaction;
} TrialRadio;

bool radio_inspect(void* context, TrialScan* scan);
void radio_confirm(TrialRadio* radio, BlockTrial* trial, const TrialConsent* consent);
