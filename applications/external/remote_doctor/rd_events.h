#pragma once

/* Custom events posted to the view dispatcher. Menu item indexes share the same
 * number space and start at 0, so these start well above them. */
typedef enum {
    RdEventHeard = 100, /* the receiver heard something: a frame or a whole signal */
    RdEventOpenVerdict,
} RdEvent;
