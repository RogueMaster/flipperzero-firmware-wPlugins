// "mesh" in the Flipper's command line (USB serial), while the app runs: a computer's
// keyboard for the messages the Flipper's own cannot type.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "mt_model.h"
#include "mt_proto.h"

typedef struct MtCli MtCli;

// Adds the command; it is there until mt_cli_free.
MtCli* mt_cli_alloc(MtModel* model, MtProto* proto);
// Takes the command away, waiting for one that is running.
void mt_cli_free(MtCli* cli);
