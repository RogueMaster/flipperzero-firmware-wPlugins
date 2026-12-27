// A Meshtastic link as a QR code, for a phone with no NFC: one screen pixel a module.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// The largest that fits the screen's 64 rows with a module of quiet zone each side:
// version 11, 61 modules.
#define MT_QR_MAX_VERSION 11
#define MT_QR_BUFFER_LEN \
    ((((MT_QR_MAX_VERSION * 4 + 17) * (MT_QR_MAX_VERSION * 4 + 17)) + 7) / 8 + 1)

// Encodes text (a link) into qr, with the strongest error correction that still fits.
// temp is scratch of the same size. Returns the code's size in modules, or 0 when the text
// is too long for MT_QR_MAX_VERSION.
int mt_qr_encode(const char* text, uint8_t qr[MT_QR_BUFFER_LEN], uint8_t temp[MT_QR_BUFFER_LEN]);

// Whether the module at x, y is dark.
bool mt_qr_module(const uint8_t qr[MT_QR_BUFFER_LEN], int x, int y);
