#pragma once

/* Custom events posted to the view dispatcher. Menu item indexes share the same
 * number space and start at 0, so these start well above them. */
typedef enum {
    SsEventCaptured = 100,
    SsEventFrequencyPrevious,
    SsEventFrequencyNext,
    SsEventOpenMenu,
    SsEventToggleMark,
    SsEventReceiverLeft,
    SsEventReceiverRight,
    SsEventReceiverCopy,
} SsEvent;
