#include "ss_receiver.h"

#include <string.h>

#include "ss_profiles.h"

/* Which display-key bits name the remote, and which name its button. */
typedef struct {
    uint64_t remote;
    uint64_t button;
    bool has_hop;
} CodeMasks;

static CodeMasks code_masks(const SsCode* code) {
    const SsProfile* profile = ss_profile_find(code->protocol);
    CodeMasks masks = {0};
    for(uint8_t i = 0; i < profile->group_count; i++) {
        const uint64_t mask = ss_group_mask(profile, code->bit_count, i);
        if(strcmp(profile->groups[i].label, "Hop") == 0) {
            masks.has_hop = mask != 0;
        } else if(strcmp(profile->groups[i].label, "Button") == 0) {
            masks.button = mask;
        } else {
            masks.remote |= mask;
        }
    }
    return masks;
}

static bool can_pair(const SsCode* code) {
    const CodeMasks masks = code_masks(code);
    if(masks.remote == 0 || code->key_is_partial) return false;
    return code->kind == SsKindFixed || (code->kind == SsKindRolling && masks.has_hop);
}

static uint64_t changed_bits(const SsCode* a, const SsCode* b) {
    const SsProfile* profile = ss_profile_find(a->protocol);
    return ss_display_key(profile, a->key, a->bit_count) ^
           ss_display_key(profile, b->key, b->bit_count);
}

static bool is_same_format(const SsCode* a, const SsCode* b) {
    return a->bit_count == b->bit_count && a->reported_bits == b->reported_bits &&
           strcmp(a->protocol, b->protocol) == 0;
}

static bool is_used(const SsReceiver* receiver, uint64_t key) {
    for(uint8_t i = 0; i < receiver->used_count; i++) {
        if(receiver->used_keys[i] == key) return true;
    }
    return false;
}

static void accept(SsReceiver* receiver, const SsCode* code) {
    receiver->last_accepted = *code;
    receiver->used_keys[receiver->used_next] = code->key;
    receiver->used_next = (receiver->used_next + 1) % SS_USED_CODES_MAX;
    if(receiver->used_count < SS_USED_CODES_MAX) receiver->used_count++;
}

static SsVerdict judge(const SsReceiver* receiver, const SsCode* code) {
    if(!is_same_format(&receiver->paired, code)) return SsVerdictStranger;
    const CodeMasks masks = code_masks(code);
    const uint64_t changed = changed_bits(&receiver->paired, code);
    if(changed & masks.remote) return SsVerdictStranger;
    if(changed & masks.button) return SsVerdictOtherButton;
    if(code->kind == SsKindRolling && is_used(receiver, code->key)) return SsVerdictUsedCode;
    return SsVerdictOpened;
}

SsCode ss_code_from_capture(const SsCapture* capture) {
    SsCode code = {0};
    memcpy(code.protocol, capture->protocol, sizeof(code.protocol));
    code.kind = capture->kind;
    code.reported_bits = capture->reported_bits;
    code.bit_count = capture->bit_count;
    code.key_is_partial = capture->key_is_partial;
    code.key = capture->key;
    return code;
}

void ss_receiver_reset(SsReceiver* receiver) {
    memset(receiver, 0, sizeof(*receiver));
}

SsVerdict ss_receiver_hear(SsReceiver* receiver, const SsCode* code) {
    if(receiver->is_paired) {
        const SsVerdict verdict = judge(receiver, code);
        if(verdict == SsVerdictOpened) accept(receiver, code);
        return verdict;
    }
    if(!can_pair(code)) return SsVerdictCannotPair;
    receiver->is_paired = true;
    receiver->paired = *code;
    accept(receiver, code);
    return SsVerdictPaired;
}

SsVerdict ss_receiver_replay(SsReceiver* receiver) {
    if(!receiver->is_paired) return SsVerdictWaiting;
    const SsCode copy = receiver->last_accepted;
    return ss_receiver_hear(receiver, &copy);
}

static const char* opened_text(SsKind kind, bool is_replay) {
    if(is_replay) return "The copy worked.\nIt is the very\nsame code.";
    return kind == SsKindRolling ? "Right remote,\nand a new code." : "Same code as\nevery time.";
}

SsReceiverMessage ss_receiver_message(SsVerdict verdict, SsKind kind, bool is_replay) {
    switch(verdict) {
    case SsVerdictPaired:
        return (SsReceiverMessage){"Paired", "Press the same\nbutton again."};
    case SsVerdictCannotPair:
        return (SsReceiverMessage){"Can't pair", "No lesson for\nthis code yet."};
    case SsVerdictOpened:
        return (SsReceiverMessage){"Opened", opened_text(kind, is_replay)};
    case SsVerdictUsedCode:
        return (SsReceiverMessage){
            "Refused",
            is_replay ? "The copy failed.\nThis code was\nused already." :
                        "This code was\nused already."};
    case SsVerdictOtherButton:
        return (SsReceiverMessage){"Refused", "Right remote,\nother button."};
    case SsVerdictStranger:
        return (SsReceiverMessage){"Refused", "Not the paired\nremote."};
    default:
        return (SsReceiverMessage){"Pair a remote", "Press a button\nor use a made-up\nremote:"};
    }
}
