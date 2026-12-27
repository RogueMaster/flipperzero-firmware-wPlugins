#pragma once

#include "action.h"

/* Action has no …MAX to run a loop to, so a test walks this list and skips what it does not mean. */
static const Action action_list[] = {
    ActionNone,
    ActionSend,
    ActionVoiceStart,
    ActionVoiceStop,
    ActionExit,
    ActionGiveUp,
    ActionStartOver,
    ActionNextLayout,
    ActionPreviousLayout,
};
