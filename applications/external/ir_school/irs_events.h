#pragma once

/* Custom events posted to the view dispatcher. Menu item indexes share the same
 * number space and start at 0, so these start well above them. */
typedef enum {
    IrsEventCaptured = 100, /* the latest capture changed: a press, repeat or refresh */
    IrsEventOpenCard,
    IrsEventToggleMark,
    IrsEventTvPreviousRemote,
    IrsEventTvNextRemote, /* also skips the prompted button while teaching */
    IrsEventTvPreviousButton,
    IrsEventTvNextButton,
    IrsEventTvPress,
    IrsEventTvHold,
    IrsEventTvUnpair,
} IrsEvent;
