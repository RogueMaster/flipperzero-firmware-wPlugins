#pragma once

#include "action.h"
#include "key_sequence.h"
#include "transport.h"

void actions_perform(Transport* transport, Action action, const KeySequence* sequence);
