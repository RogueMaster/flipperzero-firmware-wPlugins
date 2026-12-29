/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "sniff_stream.h"

#define SNIFF_TITLE_BYTES 24U
#define SNIFF_NAME_BYTES  64U /* name of a saved trace, without its extension */

/* In the order of the menu. */
typedef enum {
    SniffProtocol14443A,
    SniffProtocol14443B,
    SniffProtocol15693,
    SniffProtocolFelica,
    SniffProtocolCount
} SniffProtocol;

/* The functions below are different for each protocol: they are in its plugin,
 * in protocols/<protocol>/<protocol>_messages.c. */

/* Position in a MIFARE Classic login: 1 card nonce, 2 reader answer, 3 card
 * answer, 4 anything encrypted after it. 0 means the message is not part of one.
 * Those messages carry no readable CRC, so a mismatch says nothing about them. */
unsigned sniff_log_login_step(const SniffLog* log, size_t index, const SniffLogView* view);

/* Short name of a message, as Proxmark's trace list gives it. Never decrypts. */
void sniff_log_title(
    const SniffLog* log,
    size_t index,
    const SniffLogView* view,
    char title[SNIFF_TITLE_BYTES]);
