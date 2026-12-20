#pragma once

#include <stdbool.h>

typedef enum {
    SeaderSamStateIdle,
    SeaderSamStateDetectPending,
    SeaderSamStateConversation,
    SeaderSamStateFinishing,
    SeaderSamStateClearPending,
    SeaderSamStateVersionPending,
    SeaderSamStateSerialPending,
    SeaderSamStateCapabilityPending,
} SeaderSamState;

typedef enum {
    SeaderSamIntentNone,
    SeaderSamIntentReadPacs2,
    SeaderSamIntentConfig,
    SeaderSamIntentMaintenance,
} SeaderSamIntent;

typedef enum {
    SeaderSamResponseActionIgnore,
    SeaderSamResponseActionAbort,
    SeaderSamResponseActionFinishConfig,
    SeaderSamResponseActionParseVersion,
    SeaderSamResponseActionParseSerial,
    SeaderSamResponseActionConsumeCapability,
    SeaderSamResponseActionProcessConfigCard,
    SeaderSamResponseActionRequestPacs,
    SeaderSamResponseActionClearCard,
} SeaderSamResponseAction;

SeaderSamResponseAction
    seader_sam_response_action(SeaderSamState state, SeaderSamIntent intent);
bool seader_sam_pacs_response_allowed(
    SeaderSamState state,
    SeaderSamIntent intent,
    bool response_contains_pacs);
bool seader_sam_state_can_accept_card(SeaderSamState state);
bool seader_sam_state_has_active_card(SeaderSamState state);
bool seader_sam_state_is_starting_up(bool sam_present, SeaderSamState state);
