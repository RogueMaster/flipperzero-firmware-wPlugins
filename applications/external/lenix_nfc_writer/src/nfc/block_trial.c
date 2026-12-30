// SPDX-FileCopyrightText: 2026 LENIX Network Solutions e.U.
// SPDX-License-Identifier: GPL-3.0-only

#include "block_trial.h"
#include <string.h>

static bool eligible(const TrialScan* scan) {
    if(!scan || !scan->complete_without_retry || !valid_reading(&scan->tag)) return false;
    const Payload* data = &scan->tag.payload;
    // UID bit 37 distinguishes SLIX-L from the older SLI-L.
    if(!(scan->tag.uid[3] & 0x10) || !data->has_status || data->status_error) return false;
    for(unsigned i = 0; i < BlockCount; ++i) {
        if(data->status[i] != 0) return false;
    }
    return true;
}

bool trial_same_target(const TrialScan* initial, const TrialScan* current) {
    return eligible(initial) && eligible(current) && initial->afi == current->afi &&
           initial->dsfid == current->dsfid && initial->ic_reference == current->ic_reference &&
           !memcmp(initial->tag.uid, current->tag.uid, sizeof(initial->tag.uid));
}

static uint8_t differences(const uint8_t* before, const uint8_t* after) {
    uint8_t mask = 0;
    for(unsigned block = 0; block < BlockCount; ++block) {
        size_t offset = block * BlockSize;
        if(memcmp(before + offset, after + offset, BlockSize)) mask |= 1U << block;
    }
    return mask;
}

bool trial_prepare_file(BlockTrial* trial, const TrialScan* initial, const Payload* source) {
    if(trial->state != TrialIdle) return false;
    trial->state = TrialStopped;
    if(!source || !eligible(initial)) return false;

    const TagReading* target = &initial->tag;
    trial->original = *initial;
    TrialConsent* plan = &trial->plan;
    memcpy(plan->uid, target->uid, sizeof(plan->uid));
    memcpy(plan->bytes, source->bytes, PayloadSize);
    plan->changed = differences(target->payload.bytes, plan->bytes);
    if(!plan->changed) {
        trial->state = TrialIdentical;
        return false;
    }
    if(backup_data(target, trial->backup) != BackupOk) return false;
    trial->state = TrialPrepared;
    return true;
}

// Reconstruct the entire expected image from the backup and verified changes.
// For an uncertain attempt only its own four bytes may differ from that image.
static void expected_bytes(const BlockTrial* trial, uint8_t bytes[PayloadSize]) {
    memcpy(bytes, trial->original.tag.payload.bytes, PayloadSize);
    for(unsigned block = 0; block < BlockCount; ++block) {
        if(!(trial->verified & (1U << block))) continue;
        size_t offset = block * BlockSize;
        memcpy(bytes + offset, trial->plan.bytes + offset, BlockSize);
    }
}

void trial_reconcile(BlockTrial* trial, const TrialScan* reread) {
    bool acknowledged = trial->state == TrialAwaitingRead;
    if(!acknowledged && trial->state != TrialUnknown) return;
    trial->state = TrialUnknown;
    if(!trial_same_target(&trial->original, reread) || trial->block >= BlockCount) return;

    uint8_t expected[PayloadSize];
    expected_bytes(trial, expected);
    const uint8_t* actual = reread->tag.payload.bytes;
    if(!memcmp(actual, expected, PayloadSize)) {
        trial->state = TrialObservedOld;
        return;
    }
    size_t offset = trial->block * BlockSize;
    memcpy(expected + offset, trial->plan.bytes + offset, BlockSize);
    if(memcmp(actual, expected, PayloadSize)) {
        trial->state = TrialUnexpected;
        return;
    }
    if(!acknowledged) {
        trial->state = TrialObservedNew;
        return;
    }
    trial->verified |= 1U << trial->block;
    if(trial->verified != trial->plan.changed) {
        trial->state = TrialProgress;
    } else {
        trial->state = memcmp(actual, trial->plan.bytes, PayloadSize) ? TrialUnexpected :
                                                                        TrialVerified;
    }
}

void trial_confirm(
    BlockTrial* trial,
    const TrialConsent* consent,
    TrialInspect inspect,
    TrialAttempt attempt,
    void* context) {
    if(trial->state != TrialPrepared) return;
    trial->state = TrialStopped;
    const TrialConsent* plan = &trial->plan;
    const TagReading* original = &trial->original.tag;
    if(!consent || !inspect || !attempt || trial->verified || !plan->changed ||
       consent->changed != plan->changed ||
       memcmp(consent->uid, original->uid, sizeof(original->uid)) ||
       memcmp(plan->uid, original->uid, sizeof(original->uid)) ||
       memcmp(consent->bytes, plan->bytes, PayloadSize) ||
       differences(original->payload.bytes, plan->bytes) != plan->changed)
        return;

    Payload backup;
    if(!load_backup(trial->backup, &backup) ||
       memcmp(backup.bytes, original->payload.bytes, PayloadSize))
        return;

    TrialScan fresh = {0};
    if(!inspect(context, &fresh) || !trial_same_target(&trial->original, &fresh) ||
       memcmp(backup.bytes, fresh.tag.payload.bytes, PayloadSize))
        return;

    // The full addressed readback is also the live check immediately before the
    // next block. Only the expected prefix may have changed since confirmation.
    for(uint8_t block = 0; block < BlockCount; ++block) {
        if(!(plan->changed & (1U << block))) continue;
        trial->block = block;
        trial->state = TrialUnknown;
        if(!attempt(context, original->uid, block, plan->bytes + block * BlockSize)) return;

        trial->state = TrialAwaitingRead;
        if(!inspect(context, &fresh)) {
            trial->state = TrialUnknown;
            return;
        }
        trial_reconcile(trial, &fresh);
        if(trial->state != TrialProgress) return;
    }
}
