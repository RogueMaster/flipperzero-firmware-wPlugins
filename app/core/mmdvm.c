#include "mmdvm.h"

#include <string.h>

#define PROTOCOL_VERSION 2
#define CAP1_DSTAR       0x01
#define CPU_STM32        2

void mmdvm_init(MmdvmModem* m, const MmdvmPlatform* p, void* ctx, DStarTx* tx) {
    memset(m, 0, sizeof(*m));
    m->p = *p;
    m->ctx = ctx;
    m->tx = tx;
    m->mode = MMDVM_MODE_IDLE;
    m->dstar_enabled = true;
    m->simplex = true;
    m->tx_delay_10ms = 10;
    strncpy(
        m->description, "FlipperDSTAR 0.2 CC1101 GFSK D-Star only", sizeof(m->description) - 1);
}

static void send(MmdvmModem* m, uint8_t type, const uint8_t* payload, size_t n) {
    uint8_t f[3 + 80];
    if(n > sizeof(f) - 3) return;
    f[0] = MMDVM_FRAME_START;
    f[1] = (uint8_t)(3 + n);
    f[2] = type;
    if(n) memcpy(f + 3, payload, n);
    m->p.write(m->ctx, f, 3 + n);
}

static void ack(MmdvmModem* m, uint8_t cmd) {
    send(m, MMDVM_ACK, &cmd, 1);
}

static void nak(MmdvmModem* m, uint8_t cmd, uint8_t reason) {
    uint8_t p[2] = {cmd, reason};
    m->naks++;
    send(m, MMDVM_NAK, p, 2);
}

static void reply_version(MmdvmModem* m) {
    // v2: protocol, capabilities 1 and 2, CPU type, 16-byte UDID field, description
    uint8_t p[1 + 2 + 1 + 16 + sizeof(m->description)];
    size_t n = 0;
    p[n++] = PROTOCOL_VERSION;
    p[n++] = CAP1_DSTAR;
    p[n++] = 0x00;
    p[n++] = CPU_STM32;
    memset(p + n, 0, 16);
    memcpy(p + n, m->udid, sizeof(m->udid));
    n += 16;
    size_t d = strlen(m->description);
    memcpy(p + n, m->description, d);
    n += d;
    send(m, MMDVM_GET_VERSION, p, n);
}

static void reply_status(MmdvmModem* m) {
    // v2: mode, flags, reserved, then per-mode buffer space (D-Star first)
    uint8_t p[12];
    memset(p, 0, sizeof(p));
    p[0] = m->mode;
    uint8_t flags = 0;
    if(m->tx_on) flags |= 0x01;
    if(m->lockout) flags |= 0x10;
    p[1] = flags;
    unsigned space = 0;
    // Report real space even when TX isn't armed (frames are then dropped),
    // so the host's own buffer doesn't overflow while it relays the network.
    if(m->dstar_enabled) {
        space = dstar_tx_space(m->tx);
        if(space > 255) space = 255;
    }
    p[3] = (uint8_t)space;
    send(m, MMDVM_GET_STATUS, p, sizeof(p));
}

static void set_config(MmdvmModem* m, const uint8_t* p, size_t n) {
    // p = payload (after the type byte). v2 SET_CONFIG carries 37 bytes.
    if(n < 4) {
        nak(m, MMDVM_SET_CONFIG, MMDVM_ERR_TOO_SHORT);
        return;
    }
    // Check before applying: a refused config must leave the current one alone.
    if(n > 4 && p[4] != MMDVM_MODE_IDLE && p[4] != MMDVM_MODE_DSTAR) {
        nak(m, MMDVM_SET_CONFIG, MMDVM_ERR_INVALID_VALUE);
        return;
    }
    m->rx_invert = p[0] & 0x01;
    m->tx_invert = p[0] & 0x02;
    m->ptt_invert = p[0] & 0x04;
    m->debug = p[0] & 0x10;
    m->simplex = p[0] & 0x80;
    m->dstar_enabled = p[1] & 0x01;
    m->tx_delay_10ms = p[3];
    if(n > 4) m->mode = p[4];
    if(n > 9) m->dstar_tx_level = p[9];
    m->configured = true;
    dstar_tx_set_preamble_ms(m->tx, m->tx_delay_10ms * 10u);
    // RX/TX invert are not applied: they describe how an MMDVM board is wired
    // to an analog radio (Pi-Star defaults TXInvert=1 for hats). The CC1101
    // modulates directly; TX polarity is a setting on the Flipper, and RX
    // hunts both polarities.
    ack(m, MMDVM_SET_CONFIG);
}

static void set_mode(MmdvmModem* m, const uint8_t* p, size_t n) {
    if(n < 1) {
        nak(m, MMDVM_SET_MODE, MMDVM_ERR_TOO_SHORT);
        return;
    }
    uint8_t mode = p[0];
    if(mode != MMDVM_MODE_IDLE && mode != MMDVM_MODE_DSTAR) {
        nak(m, MMDVM_SET_MODE, MMDVM_ERR_INVALID_VALUE);
        return;
    }
    if(mode == MMDVM_MODE_DSTAR && !m->dstar_enabled) {
        nak(m, MMDVM_SET_MODE, MMDVM_ERR_WRONG_MODE);
        return;
    }
    if(mode != m->mode) {
        m->mode = mode;
        if(m->p.mode_changed) m->p.mode_changed(m->ctx, mode);
    }
    ack(m, MMDVM_SET_MODE);
}

static uint32_t le32(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

static void set_freq(MmdvmModem* m, const uint8_t* p, size_t n) {
    // p[0] reserved, p[1..4] RX Hz, p[5..8] TX Hz, p[9] RF level (optional)
    if(n < 9) {
        nak(m, MMDVM_SET_FREQ, MMDVM_ERR_TOO_SHORT);
        return;
    }
    uint32_t rx = le32(p + 1), tx = le32(p + 5);
    uint8_t level = n > 9 ? p[9] : 255;
    if(m->p.set_freq && !m->p.set_freq(m->ctx, rx, tx, level)) {
        nak(m, MMDVM_SET_FREQ, MMDVM_ERR_INVALID_VALUE);
        return;
    }
    m->rx_freq = rx;
    m->tx_freq = tx;
    m->rf_level = level;
    ack(m, MMDVM_SET_FREQ);
}

static bool may_transmit(const MmdvmModem* m) {
    return m->tx_allowed && m->dstar_enabled && !m->lockout &&
           (m->mode == MMDVM_MODE_DSTAR || m->mode == MMDVM_MODE_IDLE);
}

static void handle(MmdvmModem* m, uint8_t type, const uint8_t* p, size_t n) {
    m->frames_in++;
    switch(type) {
    case MMDVM_GET_VERSION:
        reply_version(m);
        break;
    case MMDVM_GET_STATUS:
        reply_status(m);
        break;
    case MMDVM_SET_CONFIG:
        set_config(m, p, n);
        break;
    case MMDVM_SET_MODE:
        set_mode(m, p, n);
        break;
    case MMDVM_SET_FREQ:
        set_freq(m, p, n);
        break;
    case MMDVM_SEND_CWID:
        // The callsign in every D-STAR header already identifies the station; CW is extra,
        // for FM listeners. Only while TX is allowed: an unarmed modem never keys.
        if(m->p.cw_id && may_transmit(m) && n > 0) m->p.cw_id(m->ctx, p, n);
        ack(m, MMDVM_SEND_CWID);
        break;
    case MMDVM_DSTAR_HEADER:
        if(n != DSTAR_HEADER_LEN) {
            nak(m, type, MMDVM_ERR_INVALID_VALUE);
        } else if(!may_transmit(m) || !dstar_tx_push_header(m->tx, p)) {
            m->tx_refused++;
        }
        break;
    case MMDVM_DSTAR_DATA:
        if(n != DSTAR_FRAME_LEN) {
            nak(m, type, MMDVM_ERR_INVALID_VALUE);
        } else if(!may_transmit(m) || !dstar_tx_push_frame(m->tx, p)) {
            m->tx_refused++;
        }
        break;
    case MMDVM_DSTAR_EOT:
        if(may_transmit(m)) dstar_tx_push_eot(m->tx);
        break;
    case MMDVM_SERIAL_DATA:
    case MMDVM_TRANSPARENT:
    case MMDVM_QSO_INFO:
        break; // display/pass-through data: nothing to do with it
    default:
        nak(m, type, MMDVM_ERR_INVALID_REQUEST);
        break;
    }
}

void mmdvm_host_closed(MmdvmModem* m) {
    m->have = 0;
    m->want = 0;
    m->configured = false;
    m->dstar_enabled = false;
    m->mode = MMDVM_MODE_IDLE;
}

void mmdvm_input(MmdvmModem* m, const uint8_t* data, size_t len) {
    for(size_t i = 0; i < len; i++) {
        uint8_t b = data[i];
        if(m->have == 0) {
            if(b == MMDVM_FRAME_START) m->buf[m->have++] = b;
            continue;
        }
        m->buf[m->have++] = b;
        if(m->have == 2) {
            // length 0 = a long frame whose length follows (+255)
            m->want = b;
            if(b != 0 && b < 3) {
                m->bad_frames++;
                m->have = 0;
            }
            continue;
        }
        if(m->have == 3 && m->buf[1] == 0) {
            m->want = (uint16_t)(b + 255u);
            if(m->want > sizeof(m->buf)) {
                m->bad_frames++;
                m->have = 0;
            }
            continue;
        }
        if(m->have >= 3 && m->have == m->want) {
            unsigned off = m->buf[1] == 0 ? 3 : 2;
            handle(m, m->buf[off], m->buf + off + 1, m->want - off - 1);
            m->have = 0;
        } else if(m->have >= sizeof(m->buf)) {
            m->bad_frames++;
            m->have = 0;
        }
    }
}

static bool rx_wanted(const MmdvmModem* m) {
    return m->dstar_enabled && (m->mode == MMDVM_MODE_IDLE || m->mode == MMDVM_MODE_DSTAR);
}

void mmdvm_dstar_header(MmdvmModem* m, const uint8_t h[DSTAR_HEADER_LEN]) {
    if(rx_wanted(m)) send(m, MMDVM_DSTAR_HEADER, h, DSTAR_HEADER_LEN);
}

void mmdvm_dstar_data(MmdvmModem* m, const uint8_t f[DSTAR_FRAME_LEN]) {
    if(rx_wanted(m)) send(m, MMDVM_DSTAR_DATA, f, DSTAR_FRAME_LEN);
}

void mmdvm_dstar_lost(MmdvmModem* m) {
    if(rx_wanted(m)) send(m, MMDVM_DSTAR_LOST, NULL, 0);
}

void mmdvm_dstar_eot(MmdvmModem* m) {
    if(rx_wanted(m)) send(m, MMDVM_DSTAR_EOT, NULL, 0);
}
