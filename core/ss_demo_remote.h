#pragma once

#include "ss_receiver.h"

typedef enum {
    SsDemoLight, /* Princeton, fixed code */
    SsDemoGate, /* KeeLoq, rolling code */
} SsDemoRemote;

/* The code a made-up remote sends on its nth press. Codes are invented: the gate
 * remote's hop only looks encrypted, and no real receiver would accept it. */
SsCode ss_demo_remote_press(SsDemoRemote remote, uint32_t press);
