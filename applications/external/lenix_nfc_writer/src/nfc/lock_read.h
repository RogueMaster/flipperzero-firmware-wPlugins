// SPDX-FileCopyrightText: 2026 LENIX Network Solutions e.U.
// SPDX-License-Identifier: GPL-3.0-only

#pragma once
#include "payload.h"
#include <nfc/protocols/iso15693_3/iso15693_3_poller.h>

// Call only from the active ISO15693-3 Ready callback, after checking geometry.
bool read_addressed_blocks(Iso15693_3Poller* iso, BitBuffer* tx, BitBuffer* rx, TagReading* tag);
void read_lock_bits(Iso15693_3Poller* iso, BitBuffer* tx, BitBuffer* rx, TagReading* tag);
const char* lock_error_name(int error);
