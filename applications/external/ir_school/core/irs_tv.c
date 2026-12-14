#include "irs_tv.h"

#include <stdio.h>
#include <string.h>

#include "irs_format.h"

#define START_CHANNEL      1
#define START_VOLUME       10
/* Codes without a reported width print as full 32-bit values. */
#define DEFAULT_FIELD_BITS 32
#define HEX_TEXT_MAX       9 /* 8 hex digits and the terminator */

static const char* const button_names[IrsTvButtonCount] = {
    "Power",
    "Volume +",
    "Volume -",
    "Channel +",
    "Channel -",
};

IrsCode irs_code_from_capture(const IrsCapture* capture) {
    IrsCode code = {0};
    memcpy(code.protocol, capture->protocol, sizeof(code.protocol));
    code.protocol[sizeof(code.protocol) - 1] = '\0';
    code.is_decoded = capture->is_decoded;
    code.address = capture->address;
    code.command = capture->command;
    code.address_bits = capture->address_bits;
    code.command_bits = capture->command_bits;
    return code;
}

void irs_tv_reset(IrsTv* tv) {
    memset(tv, 0, sizeof(*tv));
    tv->stage = IrsTvStagePair;
}

const char* irs_tv_button_name(IrsTvButton button) {
    return button < IrsTvButtonCount ? button_names[button] : "";
}

IrsTvButton irs_tv_prompt(const IrsTv* tv) {
    return tv->teach_index < IrsTvButtonCount ? (IrsTvButton)tv->teach_index : IrsTvButtonPower;
}

static bool is_my_remote(const IrsTv* tv, const IrsCode* code) {
    return code->is_decoded && strcmp(code->protocol, tv->paired.protocol) == 0 &&
           code->address == tv->paired.address;
}

/* The button taught this command, or IrsTvButtonCount. */
static IrsTvButton button_for(const IrsTv* tv, uint32_t command) {
    for(uint8_t i = 0; i < IrsTvButtonCount; i++) {
        if(tv->is_taught[i] && tv->commands[i] == command) return (IrsTvButton)i;
    }
    return IrsTvButtonCount;
}

static void start_watching(IrsTv* tv) {
    tv->stage = IrsTvStageWatch;
    tv->is_on = true;
    tv->channel = START_CHANNEL;
    tv->volume = START_VOLUME;
}

static IrsTvVerdict next_prompt(IrsTv* tv, IrsTvVerdict verdict) {
    tv->last_button = (IrsTvButton)tv->teach_index;
    tv->teach_index++;
    if(tv->teach_index < IrsTvButtonCount) return verdict;
    start_watching(tv);
    return IrsTvVerdictReady;
}

static IrsTvVerdict hear_while_pairing(IrsTv* tv, const IrsCode* code) {
    if(!code->is_decoded) return IrsTvVerdictCannotPair;
    tv->paired = *code;
    tv->stage = IrsTvStageTeach;
    tv->teach_index = 0;
    return IrsTvVerdictPaired;
}

static IrsTvVerdict hear_while_teaching(IrsTv* tv, const IrsCode* code) {
    if(!is_my_remote(tv, code)) return IrsTvVerdictNotMyRemote;
    const IrsTvButton owner = button_for(tv, code->command);
    if(owner != IrsTvButtonCount) {
        tv->duplicate_of = owner;
        return IrsTvVerdictAlreadyTaught;
    }
    tv->commands[tv->teach_index] = code->command;
    tv->is_taught[tv->teach_index] = true;
    return next_prompt(tv, IrsTvVerdictTaught);
}

static uint8_t step_volume(uint8_t volume, bool is_up) {
    if(is_up) return volume < IRS_TV_VOLUME_MAX ? volume + 1 : volume;
    return volume > 0 ? volume - 1 : volume;
}

static uint8_t step_channel(uint8_t channel, bool is_up) {
    if(is_up) return channel < IRS_TV_CHANNEL_MAX ? channel + 1 : IRS_TV_CHANNEL_MIN;
    return channel > IRS_TV_CHANNEL_MIN ? channel - 1 : IRS_TV_CHANNEL_MAX;
}

static bool is_volume(IrsTvButton button) {
    return button == IrsTvButtonVolumeUp || button == IrsTvButtonVolumeDown;
}

/* Power and Channel act once per press; the first repeat says so. */
static IrsTvVerdict held_once(IrsTv* tv) {
    if(tv->is_hold_explained) return IrsTvVerdictNone;
    tv->is_hold_explained = true;
    return IrsTvVerdictHeldOnce;
}

static IrsTvVerdict act(IrsTv* tv, IrsTvButton button, bool is_repeat) {
    if(button == IrsTvButtonPower) {
        if(is_repeat) return held_once(tv);
        tv->is_on = !tv->is_on;
        return tv->is_on ? IrsTvVerdictPowerOn : IrsTvVerdictPowerOff;
    }
    if(!tv->is_on) return IrsTvVerdictOff;
    if(is_volume(button)) {
        tv->volume = step_volume(tv->volume, button == IrsTvButtonVolumeUp);
        return IrsTvVerdictVolume;
    }
    if(is_repeat) return held_once(tv);
    tv->channel = step_channel(tv->channel, button == IrsTvButtonChannelUp);
    return IrsTvVerdictChannel;
}

static IrsTvVerdict hear_while_watching(IrsTv* tv, const IrsCode* code, bool is_repeat) {
    if(!is_my_remote(tv, code)) return IrsTvVerdictNotMyRemote;
    const IrsTvButton button = button_for(tv, code->command);
    if(button == IrsTvButtonCount) return IrsTvVerdictNoJob;
    if(!is_repeat) tv->is_hold_explained = false;
    tv->last_button = button;
    return act(tv, button, is_repeat);
}

IrsTvVerdict irs_tv_hear(IrsTv* tv, const IrsCode* code, bool is_repeat) {
    tv->last_heard = *code;
    tv->was_repeat = is_repeat;
    switch(tv->stage) {
    case IrsTvStagePair:
        return is_repeat ? IrsTvVerdictNone : hear_while_pairing(tv, code);
    case IrsTvStageTeach:
        return is_repeat ? IrsTvVerdictNone : hear_while_teaching(tv, code);
    default:
        return hear_while_watching(tv, code, is_repeat);
    }
}

IrsTvVerdict irs_tv_skip(IrsTv* tv) {
    if(tv->stage != IrsTvStageTeach) return IrsTvVerdictNone;
    return next_prompt(tv, IrsTvVerdictSkipped);
}

/* ---- Messages ---- */

static void hex_of(uint32_t value, uint8_t bits, char* out) {
    irs_format_hex(value, bits ? bits : DEFAULT_FIELD_BITS, out, HEX_TEXT_MAX);
}

static const char* next_prompt_name(const IrsTv* tv) {
    return irs_tv_button_name(irs_tv_prompt(tv));
}

static void write_prompt(const IrsTv* tv, IrsTvMessage* message) {
    switch(tv->stage) {
    case IrsTvStagePair:
        message->title = "Pair";
        snprintf(message->text, IRS_TV_TEXT_MAX, "%s", "Press any button on\nyour remote.");
        break;
    case IrsTvStageTeach:
        message->title = "Teach";
        snprintf(
            message->text, IRS_TV_TEXT_MAX, "Press %s.\nRight skips it.", next_prompt_name(tv));
        break;
    default:
        message->title = "Watching";
        snprintf(message->text, IRS_TV_TEXT_MAX, "%s", "Use your remote.");
        break;
    }
}

static void write_stranger(const IrsTv* tv, IrsTvMessage* message) {
    const IrsCode* heard = &tv->last_heard;
    message->title = "Not mine";
    if(!heard->is_decoded) {
        snprintf(message->text, IRS_TV_TEXT_MAX, "%s", "Not my remote:\nI cannot read it.");
    } else if(strcmp(heard->protocol, tv->paired.protocol) != 0) {
        snprintf(
            message->text,
            IRS_TV_TEXT_MAX,
            "Not my remote:\n%s\n(mine is %s)",
            heard->protocol,
            tv->paired.protocol);
    } else {
        char theirs[HEX_TEXT_MAX];
        char mine[HEX_TEXT_MAX];
        hex_of(heard->address, heard->address_bits, theirs);
        hex_of(tv->paired.address, tv->paired.address_bits, mine);
        snprintf(
            message->text,
            IRS_TV_TEXT_MAX,
            "Not my remote:\naddress 0x%s\n(mine is 0x%s)",
            theirs,
            mine);
    }
}

static void write_teaching(const IrsTv* tv, IrsTvVerdict verdict, IrsTvMessage* message) {
    char command[HEX_TEXT_MAX];
    hex_of(tv->last_heard.command, tv->last_heard.command_bits, command);
    if(verdict == IrsTvVerdictTaught) {
        message->title = "Learned";
        snprintf(
            message->text,
            IRS_TV_TEXT_MAX,
            "%s is 0x%s.\nNow press %s.",
            irs_tv_button_name(tv->last_button),
            command,
            next_prompt_name(tv));
    } else if(verdict == IrsTvVerdictAlreadyTaught) {
        message->title = "Refused";
        snprintf(
            message->text,
            IRS_TV_TEXT_MAX,
            "0x%s is already\n%s.",
            command,
            irs_tv_button_name(tv->duplicate_of));
    } else {
        message->title = "Skipped";
        snprintf(
            message->text,
            IRS_TV_TEXT_MAX,
            "No %s button.\nNow press %s.",
            irs_tv_button_name(tv->last_button),
            next_prompt_name(tv));
    }
}

static void write_pairing(const IrsTv* tv, IrsTvVerdict verdict, IrsTvMessage* message) {
    if(verdict == IrsTvVerdictCannotPair) {
        message->title = "Can't pair";
        snprintf(message->text, IRS_TV_TEXT_MAX, "%s", "I cannot read this\nremote.");
        return;
    }
    char address[HEX_TEXT_MAX];
    hex_of(tv->paired.address, tv->paired.address_bits, address);
    message->title = "Paired";
    snprintf(
        message->text,
        IRS_TV_TEXT_MAX,
        "Address 0x%s.\nNow press %s.",
        address,
        next_prompt_name(tv));
}

static void write_volume(const IrsTv* tv, IrsTvMessage* message) {
    message->title = "Volume";
    snprintf(
        message->text,
        IRS_TV_TEXT_MAX,
        tv->was_repeat ? "Volume %u of %u.\nHeld: it keeps going." : "Volume %u of %u.",
        (unsigned)tv->volume,
        (unsigned)IRS_TV_VOLUME_MAX);
}

static void write_no_job(const IrsTv* tv, IrsTvMessage* message) {
    char command[HEX_TEXT_MAX];
    hex_of(tv->last_heard.command, tv->last_heard.command_bits, command);
    message->title = "No job";
    snprintf(message->text, IRS_TV_TEXT_MAX, "Button 0x%s: this TV\nhas no job for it.", command);
}

static void write_fixed(IrsTvMessage* message, const char* title, const char* text) {
    message->title = title;
    snprintf(message->text, IRS_TV_TEXT_MAX, "%s", text);
}

void irs_tv_message(const IrsTv* tv, IrsTvVerdict verdict, IrsTvMessage* message) {
    switch(verdict) {
    case IrsTvVerdictPaired:
    case IrsTvVerdictCannotPair:
        write_pairing(tv, verdict, message);
        break;
    case IrsTvVerdictTaught:
    case IrsTvVerdictAlreadyTaught:
    case IrsTvVerdictSkipped:
        write_teaching(tv, verdict, message);
        break;
    case IrsTvVerdictReady:
        write_fixed(message, "Ready", "All set. Use your\nremote on the TV.");
        break;
    case IrsTvVerdictNotMyRemote:
        write_stranger(tv, message);
        break;
    case IrsTvVerdictNoJob:
        write_no_job(tv, message);
        break;
    case IrsTvVerdictPowerOn:
        write_fixed(message, "On", "Power on.");
        break;
    case IrsTvVerdictPowerOff:
        write_fixed(message, "Off", "Power off. Only Power\nworks now.");
        break;
    case IrsTvVerdictVolume:
        write_volume(tv, message);
        break;
    case IrsTvVerdictChannel:
        message->title = "Channel";
        snprintf(message->text, IRS_TV_TEXT_MAX, "Channel %u.", (unsigned)tv->channel);
        break;
    case IrsTvVerdictHeldOnce:
        write_fixed(
            message,
            "Held",
            tv->last_button == IrsTvButtonPower ? "Held: power acts once." :
                                                  "Held: channel changes\nonce.");
        break;
    case IrsTvVerdictOff:
        write_fixed(message, "Off", "The TV is off. Only\nPower works.");
        break;
    default:
        write_prompt(tv, message);
        break;
    }
}
