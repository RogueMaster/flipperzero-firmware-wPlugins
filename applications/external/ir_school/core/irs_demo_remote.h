#pragma once

#include "irs_tv.h"

/* Two made-up NEC remotes for when no real remote is at hand. They share button
 * numbers and differ only in address, which is the lesson. */
typedef enum {
    IrsDemoRemoteTv,
    IrsDemoRemoteSoundbar,
    IrsDemoRemoteCount,
} IrsDemoRemote;

const char* irs_demo_remote_name(IrsDemoRemote remote);

/* The code the remote's button sends, as the firmware would report it. */
IrsCode irs_demo_remote_press(IrsDemoRemote remote, IrsTvButton button);
