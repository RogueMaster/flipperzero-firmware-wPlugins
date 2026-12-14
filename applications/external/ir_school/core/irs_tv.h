#pragma once

#include <stddef.h>

#include "irs_types.h"

#define IRS_TV_CHANNEL_MIN 1
#define IRS_TV_CHANNEL_MAX 99
#define IRS_TV_VOLUME_MAX  20
#define IRS_TV_TEXT_MAX    80

typedef enum {
    IrsTvButtonPower,
    IrsTvButtonVolumeUp,
    IrsTvButtonVolumeDown,
    IrsTvButtonChannelUp,
    IrsTvButtonChannelDown,
    IrsTvButtonCount,
} IrsTvButton;

typedef enum {
    IrsTvStagePair, /* waiting for the first decoded press */
    IrsTvStageTeach, /* asking for each button in IrsTvButton order */
    IrsTvStageWatch, /* acting on presses */
} IrsTvStage;

/* The part of a capture a receiver acts on: small enough for the stack. */
typedef struct {
    char protocol[IRS_PROTOCOL_NAME_MAX];
    bool is_decoded;
    uint32_t address;
    uint32_t command;
    uint8_t address_bits; /* hex width in messages */
    uint8_t command_bits;
} IrsCode;

typedef enum {
    IrsTvVerdictNone, /* nothing new to show: see irs_tv_hear */
    IrsTvVerdictPaired,
    IrsTvVerdictCannotPair,
    IrsTvVerdictTaught,
    IrsTvVerdictAlreadyTaught, /* the command belongs to another button already */
    IrsTvVerdictSkipped,
    IrsTvVerdictReady, /* the last prompt was answered, the TV now watches */
    IrsTvVerdictNotMyRemote,
    IrsTvVerdictNoJob, /* paired remote, but no button was taught this command */
    IrsTvVerdictPowerOn,
    IrsTvVerdictPowerOff,
    IrsTvVerdictVolume,
    IrsTvVerdictChannel,
    IrsTvVerdictHeldOnce, /* first repeat of a button that acts once per press */
    IrsTvVerdictOff, /* TV off: only Power reacts */
} IrsTvVerdict;

/* A make-believe TV that pairs with one remote, learns five of its buttons and
 * then shows what a real TV does with address, command and repeat codes. */
typedef struct {
    IrsTvStage stage;
    IrsCode paired;
    uint32_t commands[IrsTvButtonCount];
    bool is_taught[IrsTvButtonCount];
    uint8_t teach_index; /* next prompt while teaching */
    bool is_on;
    uint8_t channel;
    uint8_t volume;
    bool is_hold_explained; /* the current hold already got its HeldOnce */
    bool was_repeat; /* the last verdict came from a repeat code */
    IrsTvButton last_button; /* button the last verdict was about */
    IrsTvButton duplicate_of; /* for AlreadyTaught */
    IrsCode last_heard;
} IrsTv;

typedef struct {
    const char* title;
    char text[IRS_TV_TEXT_MAX]; /* up to 3 lines */
} IrsTvMessage;

IrsCode irs_code_from_capture(const IrsCapture* capture);

/* Forgets the remote and everything taught: the Back-long unpair. */
void irs_tv_reset(IrsTv* tv);

/* One press (is_repeat false) or one repeat code of a held button. Repeats never
 * pair or teach. Watching, Volume steps on every repeat while Power and Channel
 * act once per press: their first repeat returns HeldOnce, later ones None. */
IrsTvVerdict irs_tv_hear(IrsTv* tv, const IrsCode* code, bool is_repeat);

/* Right while teaching: leaves the prompted button without a command. None
 * outside the Teach stage. */
IrsTvVerdict irs_tv_skip(IrsTv* tv);

/* The button the Teach stage is asking for. */
IrsTvButton irs_tv_prompt(const IrsTv* tv);

const char* irs_tv_button_name(IrsTvButton button);

/* Title and text for a verdict hear or skip just returned, using what the TV
 * remembers of that moment. None gives the prompt of the current stage. */
void irs_tv_message(const IrsTv* tv, IrsTvVerdict verdict, IrsTvMessage* message);
