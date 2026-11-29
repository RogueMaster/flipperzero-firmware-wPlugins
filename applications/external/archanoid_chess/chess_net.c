/*
 * Archanoid Chess for Flipper Zero
 * Copyright (C) 2026 Prevo128
 * SPDX-License-Identifier: GPL-3.0-or-later
 * This program is free software: you can redistribute it and/or modify it
 * under the terms of the GNU General Public License, version 3 or later.
 * See the LICENSE file.
 */
/*
 * Online play: the protocol. See chess_net.h for the overview.
 *
 * A packet on air:  A5 5A len | type from(2) to(2) seq | payload | check
 * `len` counts type to payload. `check` is a simple sum, the radio has its
 * own CRC as well. Reliable messages carry a sequence number; the receiver
 * answers each with an ACK naming that number.
 */
#include "chess_net.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

uint32_t chess_random(void);

enum {
    T_BEACON = 1, /* host: here I am (unreliable) */
    T_JOIN, /* joiner: I want to play (unreliable, repeated) */
    T_ACK, /* got message `seq` */
    T_PING, /* still here */
    /* reliable from here on */
    T_START, /* host: the game starts, you play this color */
    T_MOVE,
    T_RESIGN,
    T_DRAW_OFFER,
    T_DRAW_ANSWER,
    T_FLAG, /* my time ran out */
    T_REMATCH,
    T_BYE,
};

#define SYNC1        0xA5
#define SYNC2        0x5A
#define RESEND_MS    350
#define BEACON_MS    500
#define JOIN_MS      400
#define PING_MS      2500
#define LOST_MS      15000
#define HOST_GONE_MS 4000
#define JOIN_GIVEUP  10000

static NetState* N(ChessState* s) {
    return s->net;
}

static const char* my_name(const ChessState* s) {
    return s->settings.name[0] ? s->settings.name : "Flipper";
}

/* ---------- sending ---------- */

static void
    emit(NetState* n, uint8_t type, uint16_t to, uint8_t seq, const uint8_t* payload, int plen) {
    int len = 6 + plen; /* type, from, to, seq, payload */
    if(n->out_len + len + 4 > (int)sizeof(n->out)) return; /* full: it is sent again later */
    uint8_t* p = n->out + n->out_len;
    p[0] = SYNC1;
    p[1] = SYNC2;
    p[2] = (uint8_t)len;
    p[3] = type;
    p[4] = (uint8_t)(n->my_id >> 8);
    p[5] = (uint8_t)n->my_id;
    p[6] = (uint8_t)(to >> 8);
    p[7] = (uint8_t)to;
    p[8] = seq;
    if(plen) memcpy(p + 9, payload, (size_t)plen);
    uint8_t sum = 0;
    for(int i = 0; i < len; i++)
        sum = (uint8_t)(sum + p[3 + i] * (i + 1));
    p[3 + len] = sum;
    n->out_len = (uint8_t)(n->out_len + len + 4);
}

/* Queues a message that must arrive; the head of the queue is sent until confirmed. */
static void
    send_reliable(NetState* n, uint8_t type, const uint8_t* payload, int plen, uint32_t now) {
    if(n->q_count >= NET_QUEUE || plen + 2 > NET_MSG_MAX) return;
    int i = (n->q_head + n->q_count) % NET_QUEUE;
    n->queue[i].data[0] = type;
    n->queue[i].data[1] = n->tx_seq++;
    if(plen) memcpy(n->queue[i].data + 2, payload, (size_t)plen);
    n->queue[i].len = (uint8_t)(plen + 2);
    n->q_count++;
    if(n->q_count == 1) n->last_send = now - RESEND_MS; /* go right away */
}

static void pump(NetState* n, uint32_t now) {
    if(!n->q_count) return;
    /* a little jitter from the id, so two Flippers do not keep colliding */
    uint32_t wait = RESEND_MS + (n->my_id % 7) * 23;
    if(now - n->last_send < wait) return;
    n->last_send = now;
    uint8_t* m = n->queue[n->q_head].data;
    emit(n, m[0], n->peer_id, m[1], m + 2, n->queue[n->q_head].len - 2);
}

/* ---------- the parts of the game ---------- */

const char* chess_net_peer_name(const ChessState* s) {
    return s->net && s->net->peer_name[0] ? s->net->peer_name : "Opponent";
}

bool chess_net_draw_offered(const ChessState* s) {
    return s->net && s->net->draw_offered && s->game.result == RESULT_ONGOING;
}

bool chess_net_wants_radio(const ChessState* s) {
    return s->net && !s->net->radio_error;
}

void chess_net_radio_failed(ChessState* s) {
    if(s->net) s->net->radio_error = true;
}

void chess_net_open(ChessState* s, uint32_t now) {
    /* the radio driver, its thread and its buffers need about 8 KB, plus room to breathe */
    if(!s->net && !chess_memory_ok(s, sizeof(NetState) + 9 * 1024, now)) return;
    if(!s->net) {
        s->net = malloc(sizeof(NetState));
        memset(s->net, 0, sizeof(NetState));
    }
    NetState* n = N(s);
    n->phase = NetMenu;
    n->my_id = (uint16_t)(chess_random() | 1);
    n->host_clock = s->clock_choice;
    n->opened_at = now;
    chess_go(s, ScreenOnline, now);
}

void chess_net_free(ChessState* s) {
    free(s->net);
    s->net = NULL;
}

void chess_net_close(ChessState* s) {
    NetState* n = s->net;
    if(!n || n->closing) return;
    /* a goodbye, five times a little apart: one burst could be lost as a whole */
    n->byes_left = n->phase == NetPlaying ? 5 : 0;
    n->closing = true;
    n->closing_at = 0;
}

bool chess_net_done(const ChessState* s, uint32_t now) {
    const NetState* n = s->net;
    return n && n->closing && n->closing_at && now - n->closing_at > 500;
}

void chess_net_send_move(ChessState* s, ChessMove m, uint32_t now) {
    NetState* n = N(s);
    if(!n || n->phase != NetPlaying) return;
    uint16_t ply = (uint16_t)(s->game.ply - 1); /* index of this move */
    int side = s->human_side;
    uint32_t ms = s->clock_ms[side] > 0 ? (uint32_t)s->clock_ms[side] : 0;
    uint8_t p[8] = {
        (uint8_t)(ply >> 8),
        (uint8_t)ply,
        m.from,
        m.to,
        m.promo,
        (uint8_t)(ms >> 16),
        (uint8_t)(ms >> 8),
        (uint8_t)ms};
    send_reliable(n, T_MOVE, p, 8, now);
    n->draw_offered = false; /* moving answers a draw offer with no */
}

void chess_net_send_flag(ChessState* s, int side, uint32_t now) {
    NetState* n = N(s);
    if(!n || n->phase != NetPlaying) return;
    uint8_t p[1] = {(uint8_t)side};
    send_reliable(n, T_FLAG, p, 1, now);
}

void chess_net_resign(ChessState* s, uint32_t now) {
    NetState* n = N(s);
    if(!n || s->game.result != RESULT_ONGOING) return;
    send_reliable(n, T_RESIGN, NULL, 0, now);
    game_resign(&s->game, s->human_side);
    chess_finish(s, now);
}

void chess_net_offer_draw(ChessState* s, uint32_t now) {
    NetState* n = N(s);
    if(!n || n->draw_sent) {
        chess_say(s, "Already offered", now);
        return;
    }
    n->draw_sent = true;
    send_reliable(n, T_DRAW_OFFER, NULL, 0, now);
    chess_say(s, "Draw offered", now);
}

void chess_net_answer_draw(ChessState* s, bool accept, uint32_t now) {
    NetState* n = N(s);
    if(!n || !n->draw_offered) return;
    n->draw_offered = false;
    uint8_t p[1] = {accept};
    send_reliable(n, T_DRAW_ANSWER, p, 1, now);
    if(accept) {
        game_agree_draw(&s->game);
        chess_finish(s, now);
    } else {
        chess_say(s, "Draw declined", now);
    }
}

static void start_rematch(ChessState* s, uint32_t now) {
    NetState* n = N(s);
    n->rematch_me = n->rematch_peer = false;
    n->draw_offered = n->draw_sent = false;
    /* colors swap every game */
    chess_start_online(s, s->human_side == WHITE ? BLACK : WHITE, s->clock_choice, now);
}

void chess_net_rematch(ChessState* s, uint32_t now) {
    NetState* n = N(s);
    if(!n || n->phase != NetPlaying) {
        chess_say(s, "Not connected", now);
        return;
    }
    if(!n->rematch_me) send_reliable(n, T_REMATCH, NULL, 0, now);
    n->rematch_me = true;
    if(n->rematch_peer)
        start_rematch(s, now);
    else
        chess_say(s, "Asked for rematch", now);
}

void chess_net_game_over(ChessState* s, uint32_t now) {
    NetState* n = N(s);
    if(!n) return;
    n->draw_offered = n->draw_sent = false;
    (void)now;
}

/* ---------- receiving ---------- */

static void begin_game(ChessState* s, int my_side, uint8_t clock, uint32_t now) {
    NetState* n = N(s);
    n->phase = NetPlaying;
    n->last_heard = now;
    chess_start_online(s, my_side, clock, now);
    s->fx = FxPromotion; /* a happy buzz: connected */
}

static void handle(ChessState* s, const uint8_t* p, int len, uint32_t now) {
    NetState* n = N(s);
    uint8_t type = p[0], seq = p[5];
    uint16_t from = (uint16_t)(p[1] << 8 | p[2]), to = (uint16_t)(p[3] << 8 | p[4]);
    const uint8_t* pl = p + 6;
    int plen = len - 6;
    if(from == n->my_id) return; /* our own echo */

    if(type == T_BEACON) {
        if(n->phase != NetScanning || plen < 2) return;
        int i = 0;
        while(i < n->found_count && n->found[i].id != from)
            i++;
        if(i == n->found_count) {
            if(n->found_count >= NET_FOUND_MAX) return;
            n->found_count++;
            s->fx = FxEdge;
        }
        NetHost* h = &n->found[i];
        h->id = from;
        h->color = pl[0];
        h->clock = pl[1];
        int nl = plen - 2 > NAME_LEN ? NAME_LEN : plen - 2;
        memcpy(h->name, pl + 2, (size_t)nl);
        h->name[nl] = 0;
        h->seen = now;
        return;
    }
    if(to != n->my_id) return; /* someone else's conversation */

    if(type == T_JOIN) {
        if(n->phase != NetHosting) return;
        n->peer_id = from;
        int nl = plen > NAME_LEN ? NAME_LEN : plen;
        memcpy(n->peer_name, pl, (size_t)nl);
        n->peer_name[nl] = 0;
        int host_side = n->host_color == 2 ? (int)(chess_random() & 1) : n->host_color;
        uint8_t start[2] = {(uint8_t)(host_side ^ 1), n->host_clock};
        n->tx_seq = n->rx_next = 0;
        n->q_count = 0;
        send_reliable(n, T_START, start, 2, now);
        begin_game(s, host_side, n->host_clock, now);
        return;
    }
    if(from != n->peer_id) return;
    n->last_heard = now;

    if(type == T_ACK) {
        if(n->q_count && n->queue[n->q_head].data[1] == seq) {
            n->q_head = (uint8_t)((n->q_head + 1) % NET_QUEUE);
            n->q_count--;
            n->last_send = now - RESEND_MS; /* the next one can go */
        }
        return;
    }
    if(type == T_PING) return;
    if(type == T_BYE) {
        if(s->game.result == RESULT_ONGOING && n->phase == NetPlaying) {
            game_abandon(&s->game, s->human_side ^ 1);
            chess_finish(s, now);
        }
        chess_say(s, "Opponent left", now);
        n->rematch_peer = false;
        return;
    }

    /* reliable: confirm it, and act on it only the first time */
    emit(n, T_ACK, from, seq, NULL, 0);
    if(seq != n->rx_next) return; /* a repeat we already handled */
    n->rx_next++;

    switch(type) {
    case T_START:
        if(n->phase == NetJoining && plen >= 2) begin_game(s, pl[0] ? BLACK : WHITE, pl[1], now);
        break;
    case T_MOVE: {
        if(plen < 8) break;
        uint16_t ply = (uint16_t)(pl[0] << 8 | pl[1]);
        if(ply != s->game.ply) break; /* out of step: ignore */
        ChessMove m = {.from = pl[2], .to = pl[3], .promo = pl[4], .flags = 0};
        int mover = s->game.pos.side;
        uint32_t ms = (uint32_t)pl[5] << 16 | (uint32_t)pl[6] << 8 | pl[7];
        if(chess_peer_move(s, m, now) && s->clock_choice) s->clock_ms[mover] = (int32_t)ms;
        n->draw_sent = false; /* a move declines our draw offer */
        break;
    }
    case T_RESIGN:
        if(s->game.result == RESULT_ONGOING) {
            game_resign(&s->game, s->human_side ^ 1);
            chess_finish(s, now);
        }
        break;
    case T_DRAW_OFFER:
        if(s->game.result == RESULT_ONGOING) {
            n->draw_offered = true;
            s->fx = FxCheck;
        }
        break;
    case T_DRAW_ANSWER:
        n->draw_sent = false;
        if(plen >= 1 && pl[0] && s->game.result == RESULT_ONGOING) {
            game_agree_draw(&s->game);
            chess_finish(s, now);
        } else {
            chess_say(s, "Draw declined", now);
        }
        break;
    case T_FLAG:
        if(plen >= 1 && s->game.result == RESULT_ONGOING) {
            game_timeout(&s->game, pl[0] ? BLACK : WHITE);
            chess_finish(s, now);
        }
        break;
    case T_REMATCH:
        n->rematch_peer = true;
        if(n->rematch_me)
            start_rematch(s, now);
        else
            chess_say(s, "Rematch? Pick New game", now);
        break;
    default:
        break;
    }
}

void chess_net_incoming(ChessState* s, const uint8_t* data, size_t len, uint32_t now) {
    NetState* n = N(s);
    if(!n || n->closing) return;
    for(size_t i = 0; i < len; i++) {
        uint8_t b = data[i];
        /* find the start of a packet, then collect it */
        if(n->in_len == 0 && b != SYNC1) continue;
        if(n->in_len == 1 && b != SYNC2) {
            n->in_len = b == SYNC1 ? 1 : 0;
            continue;
        }
        n->in[n->in_len++] = b;
        if(n->in_len == 3 && (n->in[2] < 6 || n->in[2] > sizeof(n->in) - 4)) {
            n->in_len = 0; /* nonsense length */
            continue;
        }
        if(n->in_len >= 3 && n->in_len == n->in[2] + 4) {
            int plen = n->in[2];
            uint8_t sum = 0;
            for(int k = 0; k < plen; k++)
                sum = (uint8_t)(sum + n->in[3 + k] * (k + 1));
            if(sum == n->in[3 + plen]) handle(s, n->in + 3, plen, now);
            n->in_len = 0;
        }
    }
}

size_t chess_net_outgoing(ChessState* s, uint8_t* buf, size_t size) {
    NetState* n = N(s);
    if(!n || !n->out_len) return 0;
    size_t len = n->out_len < size ? n->out_len : size;
    memcpy(buf, n->out, len);
    memmove(n->out, n->out + len, n->out_len - len);
    n->out_len = (uint8_t)(n->out_len - len);
    return len;
}

void chess_net_tick(ChessState* s, uint32_t now) {
    NetState* n = N(s);
    if(!n) return;
    if(n->closing) {
        if(n->byes_left && now - n->last_send >= 150) {
            n->last_send = now;
            n->byes_left--;
            emit(n, T_BYE, n->peer_id, 0xFF, NULL, 0);
        }
        if(!n->byes_left && !n->closing_at && !n->out_len)
            n->closing_at = now; /* the goodbye is out */
        return;
    }
    switch(n->phase) {
    case NetHosting:
        if(now - n->last_beacon >= BEACON_MS) {
            n->last_beacon = now;
            uint8_t p[2 + NAME_LEN];
            const char* name = my_name(s);
            int nl = (int)strlen(name);
            p[0] = n->host_color;
            p[1] = n->host_clock;
            memcpy(p + 2, name, (size_t)nl);
            emit(n, T_BEACON, 0, 0, p, 2 + nl);
        }
        break;
    case NetScanning:
        /* hosts we have not heard for a while are gone */
        for(int i = 0; i < n->found_count;) {
            if(now - n->found[i].seen > HOST_GONE_MS) {
                memmove(
                    &n->found[i],
                    &n->found[i + 1],
                    (size_t)(n->found_count - i - 1) * sizeof(NetHost));
                n->found_count--;
            } else {
                i++;
            }
        }
        if(n->found_index >= n->found_count)
            n->found_index = n->found_count ? n->found_count - 1 : 0;
        break;
    case NetJoining:
        if(now - n->last_beacon >= JOIN_MS) {
            n->last_beacon = now;
            const char* name = my_name(s);
            emit(n, T_JOIN, n->peer_id, 0, (const uint8_t*)name, (int)strlen(name));
        }
        if(now - n->join_started > JOIN_GIVEUP) {
            n->phase = NetScanning;
            chess_say(s, "No answer", now);
        }
        break;
    case NetPlaying:
        pump(n, now);
        if(now - n->last_ping >= PING_MS) {
            n->last_ping = now;
            emit(n, T_PING, n->peer_id, 0, NULL, 0);
        }
        break;
    default:
        break;
    }
}

bool chess_net_signal_lost(const ChessState* s, uint32_t now) {
    const NetState* n = s->net;
    return n && n->phase == NetPlaying && now - n->last_heard > LOST_MS;
}

/* ---------- the lobby screen ---------- */

void chess_net_input(ChessState* s, InputKey key, InputType type, uint32_t now) {
    NetState* n = N(s);
    if(!n) return;
    bool arrow = key == InputKeyUp || key == InputKeyDown || key == InputKeyLeft ||
                 key == InputKeyRight;
    bool step = arrow ? (type == InputTypePress || type == InputTypeRepeat) :
                        type == InputTypeShort;
    if(!step) return;
    bool ok = key == InputKeyOk, back = key == InputKeyBack;
    switch(n->phase) {
    case NetMenu:
        if(key == InputKeyUp || key == InputKeyDown) n->menu_index ^= 1;
        if(back) {
            chess_net_close(s);
            chess_go(s, ScreenTitle, now);
        }
        if(ok && !n->radio_error) {
            if(n->menu_index == 0) {
                n->phase = NetHostSetup;
                n->host_row = 0;
            } else {
                n->phase = NetScanning;
                n->found_count = 0;
                n->found_index = 0;
            }
        }
        break;
    case NetHostSetup:
        if(key == InputKeyUp || key == InputKeyDown) n->host_row ^= 1;
        if(key == InputKeyLeft || key == InputKeyRight) {
            int d = key == InputKeyRight ? 1 : -1;
            if(n->host_row == 0)
                n->host_color = (uint8_t)((n->host_color + 3 + d) % 3);
            else
                n->host_clock = (uint8_t)((n->host_clock + CLOCK_CHOICES + d) % CLOCK_CHOICES);
        }
        if(ok) {
            n->phase = NetHosting;
            n->last_beacon = now - BEACON_MS;
        }
        if(back) n->phase = NetMenu;
        break;
    case NetHosting:
        if(back) n->phase = NetHostSetup;
        break;
    case NetScanning:
        if(n->found_count) {
            if(key == InputKeyUp)
                n->found_index = (uint8_t)((n->found_index + n->found_count - 1) % n->found_count);
            if(key == InputKeyDown)
                n->found_index = (uint8_t)((n->found_index + 1) % n->found_count);
            if(ok) {
                NetHost* h = &n->found[n->found_index];
                n->peer_id = h->id;
                memcpy(n->peer_name, h->name, sizeof(n->peer_name));
                n->tx_seq = n->rx_next = 0;
                n->q_count = 0;
                n->phase = NetJoining;
                n->join_started = now;
                n->last_beacon = now - JOIN_MS;
            }
        }
        if(back) n->phase = NetMenu;
        break;
    case NetJoining:
        if(back) n->phase = NetScanning;
        break;
    default:
        break;
    }
}
