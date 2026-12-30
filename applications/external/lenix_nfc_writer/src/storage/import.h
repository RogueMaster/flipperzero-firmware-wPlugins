// SPDX-FileCopyrightText: 2026 LENIX Network Solutions e.U.
// SPDX-License-Identifier: GPL-3.0-only

#pragma once
#include "../nfc/payload.h"

enum {
    MaxFileSize = 8192
};

// The caller supplies a mutable, null-terminated buffer.
bool parse_dump(char* text, TagReading* output);
