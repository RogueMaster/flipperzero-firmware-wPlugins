#include "sam_response_policy.h"

SeaderSamResponseAction
    seader_sam_response_action(SeaderSamState state, SeaderSamIntent intent) {
    switch(state) {
    case SeaderSamStateConversation:
    case SeaderSamStateFinishing:
        return intent == SeaderSamIntentConfig ? SeaderSamResponseActionFinishConfig :
                                                 SeaderSamResponseActionAbort;
    case SeaderSamStateVersionPending:
        return SeaderSamResponseActionParseVersion;
    case SeaderSamStateSerialPending:
        return SeaderSamResponseActionParseSerial;
    case SeaderSamStateCapabilityPending:
        return SeaderSamResponseActionConsumeCapability;
    case SeaderSamStateDetectPending:
        if(intent == SeaderSamIntentConfig) return SeaderSamResponseActionProcessConfigCard;
        if(intent == SeaderSamIntentReadPacs2) return SeaderSamResponseActionRequestPacs;
        return SeaderSamResponseActionAbort;
    case SeaderSamStateClearPending:
        return SeaderSamResponseActionClearCard;
    case SeaderSamStateIdle:
        return SeaderSamResponseActionIgnore;
    default:
        return SeaderSamResponseActionAbort;
    }
}

bool seader_sam_pacs_response_allowed(
    SeaderSamState state,
    SeaderSamIntent intent,
    bool response_contains_pacs) {
    return response_contains_pacs && intent == SeaderSamIntentReadPacs2 &&
           (state == SeaderSamStateConversation || state == SeaderSamStateFinishing);
}

bool seader_sam_state_can_accept_card(SeaderSamState state) {
    return state == SeaderSamStateIdle;
}

bool seader_sam_state_has_active_card(SeaderSamState state) {
    return state == SeaderSamStateDetectPending || state == SeaderSamStateConversation ||
           state == SeaderSamStateFinishing;
}

bool seader_sam_state_is_starting_up(bool sam_present, SeaderSamState state) {
    return sam_present &&
           (state == SeaderSamStateVersionPending || state == SeaderSamStateSerialPending ||
            state == SeaderSamStateCapabilityPending);
}
