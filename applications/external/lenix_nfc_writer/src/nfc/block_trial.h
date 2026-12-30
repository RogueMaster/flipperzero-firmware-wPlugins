// SPDX-FileCopyrightText: 2026 LENIX Network Solutions e.U.
// SPDX-License-Identifier: GPL-3.0-only

#pragma once
#include "../storage/backup.h"

// Identity and permissions always come from a complete, addressed live scan.
typedef struct {
    TagReading tag;
    uint8_t afi;
    uint8_t dsfid;
    uint8_t ic_reference;
    bool complete_without_retry;
} TrialScan;

typedef enum {
    TrialIdle,
    TrialIdentical,
    TrialPrepared,
    TrialStopped,
    TrialUnknown,
    TrialAwaitingRead,
    TrialProgress,
    TrialVerified,
    TrialObservedNew,
    TrialObservedOld,
    TrialUnexpected,
} TrialState;

// Snapshot of the displayed operation. A file never supplies the destination UID.
typedef struct {
    uint8_t uid[8];
    uint8_t changed;
    uint8_t bytes[PayloadSize];
} TrialConsent;

typedef struct {
    TrialState state;
    TrialScan original;
    TrialConsent plan;
    uint8_t verified;
    uint8_t block;
    char backup[BackupPathSize];
} BlockTrial;

// One disposable session per operation. An identical image needs no authorization.
bool trial_prepare_file(BlockTrial* trial, const TrialScan* initial, const Payload* source);
bool trial_same_target(const TrialScan* initial, const TrialScan* current);

// Both callbacks must run in the same live session.
typedef bool (*TrialInspect)(void* context, TrialScan* fresh);
typedef bool (*TrialAttempt)(
    void* context,
    const uint8_t uid[8],
    uint8_t block,
    const uint8_t data[BlockSize]);

void trial_confirm(
    BlockTrial* trial,
    const TrialConsent* consent,
    TrialInspect inspect,
    TrialAttempt attempt,
    void* context);

// Independent read only. Never sends or authorizes another attempt.
void trial_reconcile(BlockTrial* trial, const TrialScan* reread);
