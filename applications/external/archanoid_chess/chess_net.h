/*
 * Archanoid Chess for Flipper Zero
 * Copyright (C) 2026 Prevo128
 * SPDX-License-Identifier: GPL-3.0-or-later
 * This program is free software: you can redistribute it and/or modify it
 * under the terms of the GNU General Public License, version 3 or later.
 * See the LICENSE file.
 */
/*
 * Online play between two Flippers over the Sub-GHz radio.
 *
 * One Flipper hosts and sends a short beacon twice a second; the other
 * listens, lists the hosts it hears and joins one. After that, every
 * message that matters (moves, resign, draw offers) is numbered and sent
 * again until the other side confirms it, because radio packets do get
 * lost. Nothing here touches the radio itself: the shell passes bytes in
 * and out, so the whole protocol also runs in tests on a computer.
 */
#pragma once

#include "chess_state.h"

typedef enum {
    NetMenu, /* host or join? */
    NetHostSetup, /* the host picks colors and clock */
    NetHosting, /* waiting for someone to join */
    NetScanning, /* listening for hosts */
    NetJoining, /* asked a host, waiting for the answer */
    NetPlaying,
} NetPhase;

#define NET_FOUND_MAX 3
#define NET_QUEUE     6
#define NET_MSG_MAX   24

typedef struct {
    uint16_t id;
    char name[NAME_LEN + 1];
    uint8_t color, clock; /* the host's choices */
    uint32_t seen;
} NetHost;

typedef struct NetState {
    NetPhase phase;
    uint8_t menu_index;
    uint8_t host_row;
    uint8_t host_color; /* the host's color: 0 white, 1 black, 2 random */
    uint8_t host_clock;
    uint16_t my_id, peer_id;
    char peer_name[NAME_LEN + 1];

    NetHost found[NET_FOUND_MAX];
    uint8_t found_count, found_index;
    uint32_t join_started;

    /* reliable messages: numbered, sent again until confirmed */
    uint8_t tx_seq, rx_next;
    struct {
        uint8_t len;
        uint8_t data[NET_MSG_MAX];
    } queue[NET_QUEUE];
    uint8_t q_head, q_count;
    uint32_t last_send, last_heard, last_beacon, last_ping;

    /* bytes for the radio, and bytes from it */
    uint8_t out[96];
    uint8_t out_len;
    uint8_t in[48];
    uint8_t in_len;

    bool draw_offered; /* the other player offers a draw */
    bool draw_sent;
    bool rematch_me, rematch_peer;
    bool radio_error;
    bool closing;
    uint8_t byes_left;
    uint32_t closing_at;
    uint32_t opened_at;
} NetState;

/* The radio could not be started (shell). */
void chess_net_radio_failed(ChessState* s);
/* After leaving: free the state once the goodbye had time to go out. */
bool chess_net_done(const ChessState* s, uint32_t now);
void chess_net_free(ChessState* s);
/* Nothing heard from the other Flipper for a while. */
bool chess_net_signal_lost(const ChessState* s, uint32_t now);
