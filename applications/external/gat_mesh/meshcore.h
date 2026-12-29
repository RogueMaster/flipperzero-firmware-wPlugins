#pragma once
#include "mesh_proto.h"
#include "telemetry.h"

// MeshCore 0ec908371c9e3e6c9244edff323990cfcf794a88, companion_radio/MyMesh.cpp.
// One UART command outstanding at a time. All times except wire timestamps are ms.
#define MC_CHANNEL_CAP 32
#define MC_TX_CAP      160

typedef enum {
    McIdle,
    McQuery,
    McStart,
    McReadTime,
    McSetTime,
    McVerifyTime,
    McList,
    McChannel,
    McSync,
    McLookup,
    McDirect,
    McGroup,
    McReadFavorite,
    McWriteFavorite,
    McVerifyFlags,
    McSetPermissions,
    McVerifyPermissions,
    McDelete,
    McAdvert,
    McTelemetry,
    McAlerts,
    McPair,
    McSetRadio,
    McVerifyRadio
} MCCommand;

typedef struct {
    uint8_t self[32], keys[NODE_CAP][32];
    char names[MC_CHANNEL_CAP][17];
    uint32_t channels;
    bool detected, failed;
    bool paused, resume;
    uint32_t frequency_khz, bandwidth_hz;
    uint8_t sf, cr, version;
    bool repeat, repeat_known;
    int8_t power, max_power, requested_power;
    bool verify_power, verify_name;
    char node_name[32];
    int8_t result;
    MCCommand wait, next;
    uint32_t clock_target;
    uint32_t clock_local, clock_radio;
    bool clock_sample, clock_read_only;
    // 0 disables writes. 1..105 encode UTC-12 through UTC+14 in quarter hours.
    uint8_t zone;
    const char* clock_status;
    bool listing, queued;
    uint8_t grants[NODE_CAP], flag_mask, flag_value;
    uint8_t telemetry_modes, advert_location, manual_contacts;
    uint8_t limit, index, misses, receipt_index;
    uint32_t since, last_byte, polled, message, peer, last_stamp;
    // Single outstanding edit: contact record or expected 10-byte radio parameters.
    uint8_t edit[144], lookup[32];
    uint8_t refresh[4][32], pending;
    uint32_t refresh_time[4], lookup_time;
    Telemetry telemetry;
    bool ambiguous[NODE_CAP];
    struct {
        uint32_t id, sent_at, ack, timeout;
    } receipts[MSG_CAP];
} MC;

static uint32_t mc_word(const uint8_t* p) {
    return p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static void mc_put(uint8_t* p, uint32_t word) {
    for(unsigned i = 0; i < 4; i++) {
        p[i] = (uint8_t)(word >> (8 * i));
    }
}
static bool mc_nonzero(const uint8_t* p, unsigned n) {
    while(n--) {
        if(*p++) {
            return true;
        }
    }
    return false;
}
// Compact handle for Radio and history. Always address management by full public key.
static uint32_t mc_id(const uint8_t* key, unsigned n) {
    uint32_t h = 2166136261u;
    while(n--) {
        h = (h ^ *key++) * 16777619u;
    }
    return (!h || h == BROADCAST) ? 1 : h;
}
static Slice mc_name(const uint8_t* p, size_t max) {
    size_t n = 0;
    while(n < max && p[n]) {
        n++;
    }
    return (Slice){p, n};
}
static void mc_contact(MC* m, Radio* r, const uint8_t* p) {
    const uint8_t* key = p + 1;
    if(!mc_nonzero(key, 32) || !memcmp(key, m->self, 32)) {
        return;
    }
    uint32_t peer = mc_id(key, 6);
    if(peer == r->self) {
        r->errors++;
        return;
    }
    Contact* c = contact(r, peer);
    if(c) {
        unsigned i = c - r->nodes;
        if(memcmp(m->keys[i], key, 32)) {
            // Companion addresses DMs by six-byte prefix. Never guess a recipient.
            m->ambiguous[i] = true;
            r->errors++;
            return;
        }
    } else {
        if(r->count >= NODE_CAP) {
            r->full = true;
            return;
        }
        memcpy(m->keys[r->count], key, 32);
        m->ambiguous[r->count] = false;
        c = &r->nodes[r->count++];
        *c = (Contact){.id = peer};
    }
    c->favorite = (p[34] & 1) != 0;
    m->grants[c - r->nodes] = (p[34] >> 1) & 7;
    c->kind = p[33];
    c->path = p[35];
    c->heard = mc_word(p + 132);
    if(m->wait == McLookup) {
        c->advert_rx = m->lookup_time;
    }
    display_text(c->name, sizeof(c->name), mc_name(p + 100, 32));
}
static void mc_remove(MC* m, Radio* r, const uint8_t* key) {
    Contact* c = contact(r, mc_id(key, 6));
    if(!c) {
        return;
    }
    unsigned i = c - r->nodes;
    if(memcmp(m->keys[i], key, 32)) {
        return;
    }
    unsigned tail = --r->count - i;
    memmove(c, c + 1, tail * sizeof(*c));
    memmove(m->keys + i, m->keys + i + 1, tail * 32);
    memmove(m->grants + i, m->grants + i + 1, tail);
    memmove(m->ambiguous + i, m->ambiguous + i + 1, tail * sizeof(bool));
    memset(m->keys[r->count], 0, 32);
}
static void mc_status(Radio* r, Message* msg, Status status) {
    msg->status = status;
    r->history_dirty = true;
}
static void mc_submit_result(MC* m, Radio* r, Status status, const uint8_t* sent) {
    for(unsigned i = 0; i < r->total; i++) {
        Message* msg = recent(r, i);
        if(msg->id != m->message || msg->sent_at != m->since || msg->status != Submitted) {
            continue;
        }
        mc_status(r, msg, status);
        if(sent) {
            unsigned j = m->receipt_index;
            m->receipt_index = (j + 1) % MSG_CAP;
            m->receipts[j].id = msg->id;
            m->receipts[j].sent_at = msg->sent_at;
            m->receipts[j].ack = mc_word(sent + 2);
            uint32_t limit = mc_word(sent + 6);
            m->receipts[j].timeout = (limit >= 1000 && limit <= 300000) ? limit : 90000;
        }
        break;
    }
}
// Clearing a conversation can move every remaining message to a different slot.
static unsigned mc_find_receipt(const MC* m, const Message* msg) {
    for(unsigned j = 0; j < MSG_CAP; j++) {
        if(m->receipts[j].id && m->receipts[j].id == msg->id &&
           m->receipts[j].sent_at == msg->sent_at) {
            return j;
        }
    }
    return MSG_CAP;
}
static void mc_receipt(MC* m, Radio* r, uint32_t ack) {
    if(!ack) {
        return;
    }
    Message* match = NULL;
    for(unsigned i = 0; i < r->total; i++) {
        Message* msg = recent(r, i);
        unsigned j = mc_find_receipt(m, msg);
        if(!msg->direct || (msg->status != Accepted && msg->status != NoAck) || j == MSG_CAP ||
           m->receipts[j].ack != ack) {
            continue;
        }
        if(match) {
            return;
        }
        match = msg;
    }
    if(match) {
        mc_status(r, match, Ack);
    }
}
static void mc_incoming(MC* m, Radio* r, const uint8_t* p, size_t n) {
    bool direct = p[0] == 7 || p[0] == 16;
    size_t addr = p[0] >= 16 ? 4 : 1;
    size_t type = addr + (direct ? 7 : 2), body = type + 5;
    if(n <= body) {
        r->errors++;
        return;
    }
    uint32_t peer = BROADCAST;
    uint8_t channel = 0;
    const uint8_t* key = NULL;
    if(direct) {
        peer = mc_id(p + addr, 6);
        Contact* c = contact(r, peer);
        if(!c || peer == r->self || m->ambiguous[c - r->nodes] ||
           memcmp(m->keys[c - r->nodes], p + addr, 6)) {
            r->errors++;
            return;
        }
        key = m->keys[c - r->nodes];
        if(p[type] == 2) {
            body += 4; // Signed room text includes a 4-byte sender prefix.
        } else if(p[type] != 0 && p[type] != 1) {
            return;
        }
    } else {
        channel = p[addr];
        if(channel >= MC_CHANNEL_CAP || p[type] != 0) {
            r->errors++;
            return;
        }
    }
    if(n <= body) {
        r->errors++;
        return;
    }
    // SNR and route can differ on duplicate deliveries. Include address, timestamp and text.
    uint32_t id = mc_id(p + type, (unsigned)(n - type));
    for(unsigned i = 0; i < r->total; i++) {
        Message* old = recent(r, i);
        if(old->status == Incoming && old->direct == direct && old->channel == channel &&
           old->peer == peer && old->id == id && (!key || !memcmp(old->peer_key, key, 32))) {
            return;
        }
    }
    record_msg(r, peer, id, direct, Incoming, mc_name(p + body, n - body));
    recent(r, 0)->received_at = r->wall_clock;
    recent(r, 0)->channel = channel;
    recent(r, 0)->unseen = true;
    if(key) {
        memcpy(recent(r, 0)->peer_key, key, 32);
    }
}
static size_t mc_request(MC* m, uint8_t* out, uint32_t now, MCCommand cmd, size_t n) {
    out[0] = '<';
    out[1] = (uint8_t)n;
    out[2] = (uint8_t)(n >> 8);
    m->wait = cmd;
    m->since = now;
    return n + 3;
}
static inline size_t mc_start(MC* m, Radio* r, uint8_t* out, uint32_t now) {
    memset(m, 0, sizeof(*m));
    memset(r, 0, sizeof(*r));
    out[3] = 22;
    out[4] = 14;
    return mc_request(m, out, now, McQuery, 2);
}
static void mc_next_channel(MC* m, Radio* r) {
    if(m->index < m->limit) {
        m->next = McChannel;
    } else {
        r->ready = true;
        m->queued = true;
    }
}
static void mc_error(MC* m, Radio* r, bool timeout) {
    MCCommand cmd = m->wait;
    m->wait = McIdle;
    r->errors++;
    if(cmd == McReadTime || cmd == McSetTime || cmd == McVerifyTime) {
        m->clock_status = "Check RTC";
        m->clock_sample = false;
        m->next = r->ready ? McIdle : McList;
    } else if(cmd == McTelemetry) {
        m->telemetry.state = timeout ? TelemTimeout : TelemRejected;
    } else if(cmd == McQuery || cmd == McStart || cmd == McList) {
        m->failed = true;
    } else if(cmd == McChannel) {
        if(timeout) {
            m->failed = true;
        } else {
            m->index++;
            mc_next_channel(m, r);
        }
    } else if(cmd == McDirect || cmd == McGroup) {
        mc_submit_result(m, r, timeout ? Unknown : Rejected, NULL);
    } else if(cmd == McSync) {
        if(++m->misses >= 3) {
            m->failed = true;
        } else {
            m->queued = true;
        }
    } else if(cmd != McLookup) {
        m->result = -1;
    }
    if(m->failed) {
        r->ready = false;
    }
    // A dropped reply cannot be attributed to a subsequent command. First request
    // a queue response with a distinct code. Never retransmit user operations.
    if(timeout && r->ready) {
        m->queued = true;
    }
}
static void mc_frame(MC* m, Radio* r, const uint8_t* p, size_t n, uint32_t now) {
    unsigned code = p[0];
    // Local extension of gat562_flipper_zero_companion. After a BLE session,
    // contacts, keys and channel assignments may have changed. Never replay writes.
    if(n == 1 && (code == 0xf0 || code == 0xf1)) {
        if(m->wait == McDirect || m->wait == McGroup) {
            mc_submit_result(m, r, Unknown, NULL);
        }
        m->wait = m->next = McIdle;
        m->telemetry.state = TelemNone;
        m->result = -1;
        m->paused = code == 0xf1;
        m->resume = !m->paused;
        m->since = now;
        r->ready = false;
        return;
    }
    if(m->paused || m->resume) {
        return;
    }
    if(code == 13 && m->wait == McQuery && n >= 80 && p[1] >= 3 && p[3]) {
        m->detected = true;
        m->version = p[1];
        m->repeat_known = n >= 81 && p[1] >= 9 && p[80] <= 1;
        m->repeat = m->repeat_known && p[80];
        m->limit = p[3] > MC_CHANNEL_CAP ? MC_CHANNEL_CAP : p[3];
        m->next = McStart;
    } else if(!m->detected) {
        return;
    } else if(code == 0xf3 && m->wait == McPair && n == 8 && p[1] == 0x41 && p[2] == 1 && p[3] <= 1) {
        uint32_t pin;
        memcpy(&pin, p + 4, 4);
        if(pin < 100000 || pin > 999999) {
            return;
        }
        r->ble = (PairConfig){pin, 1, p[3], true};
        m->result = 1;
    } else if(
        code == 0xf2 && m->wait == McAlerts && n == 5 && p[1] == 0x41 && p[2] == 1 && p[3] <= 7 &&
        p[4] < 3) {
        r->ext_flags = p[3];
        r->ext_tone = p[4];
        r->ext_valid = true;
        m->result = 1;
    } else if(code == 9 && n == 5 && (m->wait == McReadTime || m->wait == McVerifyTime)) {
        uint32_t radio = mc_word(p + 1);
        m->clock_local = r->wall_clock;
        m->clock_radio = radio;
        m->clock_sample = true;
        m->next = r->ready ? McIdle : McList;
        if(m->wait == McVerifyTime) {
            if(radio >= m->clock_target && radio - m->clock_target <= 6) {
                m->clock_status = "RTC synced";
            }
        } else {
            uint32_t utc = r->wall_clock - (m->zone - 49) * 900;
            if(!m->zone || m->zone > 105) {
                m->clock_status = "RTC off";
            } else if(utc >= 1767225600u && utc < 2145916800u) { // 2026 through 2037
                uint32_t gap = utc > radio ? utc - radio : radio - utc;
                if(gap <= 3) {
                    m->clock_status = "RTC OK";
                } else if(utc > radio && !m->clock_read_only) {
                    m->clock_target = utc;
                    m->next = McSetTime;
                }
            }
        }
    } else if(code == 0 && n == 1 && m->wait == McSetTime) {
        m->next = McVerifyTime;
    } else if(code == 0 && n == 1 && m->wait == McSetRadio) {
        m->next = McVerifyRadio;
    } else if(code == 0 && n == 1 && m->wait == McSetPermissions) {
        m->next = McVerifyPermissions;
    } else if(
        code == 5 &&
        (m->wait == McStart || m->wait == McVerifyRadio || m->wait == McVerifyPermissions) &&
        n >= 58 && mc_nonzero(p + 4, 32)) {
        if(m->wait != McStart && memcmp(m->self, p + 4, 32)) {
            m->failed = true;
            mc_error(m, r, false);
            return;
        }
        memcpy(m->self, p + 4, 32);
        m->power = (int8_t)p[2];
        m->max_power = (int8_t)p[3];
        m->advert_location = p[45];
        m->telemetry_modes = p[46];
        m->manual_contacts = p[47];
        m->frequency_khz = mc_word(p + 48);
        m->bandwidth_hz = mc_word(p + 52);
        m->sf = p[56];
        m->cr = p[57];
        size_t len = n - 58;
        while(len && !p[58 + len - 1]) {
            len--;
        }
        if(!owner_name_ok((Slice){p + 58, len}, sizeof(m->node_name) - 1)) {
            len = 0;
        }
        memcpy(m->node_name, p + 58, len);
        m->node_name[len] = 0;
        r->self = mc_id(m->self, 32);
        if(m->wait == McVerifyPermissions) {
            m->result = !memcmp(m->edit, p + 45, 3) ? 1 : -1;
        } else if(m->wait == McVerifyRadio && m->verify_name) {
            m->result = !strcmp(m->node_name, (const char*)m->edit) ? 1 : -1;
        } else if(m->wait == McVerifyRadio) {
            m->result = !memcmp(m->edit, p + 48, 10) &&
                                (!m->verify_power || m->power == m->requested_power) ?
                            1 :
                            -1;
        } else {
            m->clock_status = "Check RTC";
            m->clock_read_only = false;
            m->next = McReadTime;
        }
    } else if(((code == 1 && n == 2) || (code == 15 && n == 1)) && m->wait != McIdle) {
        mc_error(m, r, false);
        return;
    } else if(code == 2 && n == 5 && m->wait == McList) {
        m->listing = true;
        m->since = now;
        return;
    } else if(code == 3 && n == 148 && m->wait == McList && m->listing) {
        mc_contact(m, r, p);
        m->since = now;
        return;
    } else if(code == 4 && n == 5 && m->wait == McList && m->listing) {
        m->listing = false;
        mc_next_channel(m, r);
    } else if(code == 18 && n == 50 && m->wait == McChannel && p[1] == m->index) {
        if(p[2]) {
            m->channels |= UINT32_C(1) << m->index;
            display_text(m->names[m->index], sizeof(m->names[0]), mc_name(p + 2, 32));
        }
        m->index++;
        mc_next_channel(m, r);
    } else if(code == 6 && n == 10 && m->wait == McTelemetry) {
        Telemetry* t = &m->telemetry;
        t->tag = mc_word(p + 2);
        uint32_t est = mc_word(p + 6);
        t->timeout = est >= 1000 && est <= 300000 ? est + 5000 : 30000;
        t->start = now;
        t->state = TelemWaiting;
    } else if(code == 0x8c && n >= 6) {
        Telemetry* t = &m->telemetry;
        if(t->state == TelemWaiting && mc_word(p + 2) == t->tag && now - t->start < t->timeout) {
            telemetry_decode(t, p + 6, n - 6);
            t->received = r->wall_clock;
        }
        return; // asynchronous response, keep any current UART transaction
    } else if(code == 0x83) {
        m->queued = true;
        return;
    } else if(code == 0x82 && n == 9) {
        mc_receipt(m, r, mc_word(p + 1));
        return;
    } else if(code == 0x90) {
        r->full = true;
        return;
    } else if(code == 0x8f && n == 33) {
        mc_remove(m, r, p + 1);
        return;
    } else if((code == 0x8a && n == 148) || (code == 0x80 && n == 33)) {
        // A discovered advert may be outside the radio's auto-add policy. Verify
        // it exists before making it selectable or sending any direct messages.
        Contact* c = contact(r, mc_id(p + 1, 6));
        if(c && !memcmp(m->keys[c - r->nodes], p + 1, 32)) {
            c->advert_rx = r->wall_clock;
        }
        for(unsigned i = 0; i < m->pending; i++) {
            if(!memcmp(m->refresh[i], p + 1, 32)) {
                m->refresh_time[i] = r->wall_clock;
                return;
            }
        }
        if(m->pending < 4) {
            m->refresh_time[m->pending] = r->wall_clock;
            memcpy(m->refresh[m->pending++], p + 1, 32);
        }
        return;
    } else if(code == 3 && n == 148 && m->wait == McLookup && !memcmp(p + 1, m->lookup, 32)) {
        mc_contact(m, r, p);
    } else if(code == 3 && n == 148 && m->wait == McReadFavorite && !memcmp(p + 1, m->edit + 1, 32)) {
        // Omit lastmod so the radio sets its own modification time.
        memcpy(m->edit, p, sizeof(m->edit));
        m->edit[0] = 9;
        m->edit[34] = (m->edit[34] & ~m->flag_mask) | m->flag_value;
        m->next = McWriteFavorite;
    } else if(code == 3 && n == 148 && m->wait == McVerifyFlags && !memcmp(p + 1, m->edit + 1, 32)) {
        mc_contact(m, r, p);
        m->result = p[34] == m->edit[34] ? 1 : -1;
    } else if(
        code == 0 && n == 1 &&
        (m->wait == McWriteFavorite || m->wait == McDelete || m->wait == McAdvert)) {
        if(m->wait == McDelete) {
            mc_remove(m, r, m->edit + 1);
        }
        if(m->wait == McWriteFavorite) {
            if(m->flag_mask != 1) {
                m->next = McVerifyFlags;
                m->wait = McIdle;
                return;
            }
            mc_contact(m, r, m->edit);
        }
        m->result = 1;
    } else if(code == 6 && n == 10 && m->wait == McDirect) {
        mc_submit_result(m, r, Accepted, p);
    } else if(code == 0 && n == 1 && m->wait == McGroup) {
        mc_submit_result(m, r, Accepted, NULL);
    } else if(
        m->wait == McSync && (code == 7 || code == 8 || code == 16 || code == 17 || code == 27 ||
                              (code == 10 && n == 1))) {
        if(code != 10) {
            if(code != 27) {
                mc_incoming(m, r, p, n);
            }
            m->queued = true;
        }
        m->misses = 0;
        m->polled = now;
    } else {
        return;
    }
    m->wait = McIdle;
}
static inline void mc_feed(MC* m, Radio* r, uint8_t byte, uint32_t now) {
    if(m->failed) {
        return;
    }
    if(r->state && now - m->last_byte > 500) {
        r->state = 0;
        r->errors++;
    }
    m->last_byte = now;
    if(!r->state) {
        if(byte == '>') {
            r->state = 1;
        }
    } else if(r->state == 1) {
        r->len = byte;
        r->state = 2;
    } else if(r->state == 2) {
        r->len |= (unsigned)byte << 8;
        if(!r->len || r->len > 176 || r->len > sizeof(r->buf)) {
            r->state = byte == '>';
            r->errors++;
        } else {
            r->used = 0;
            r->state = 3;
        }
    } else {
        r->buf[r->used++] = byte;
        if(r->used == r->len) {
            r->frames++;
            mc_frame(m, r, r->buf, r->len, now);
            // Device info and channel replies contain credentials. Do not retain them.
            memset(r->buf, 0, r->len);
            r->state = 0;
        }
    }
}
static inline size_t mc_poll(MC* m, Radio* r, uint8_t* out, uint32_t now) {
    Telemetry* t = &m->telemetry;
    if(t->state == TelemWaiting && now - t->start >= t->timeout) {
        t->state = TelemTimeout;
    }
    if(m->failed || m->paused || m->resume) {
        return 0;
    }
    for(unsigned i = 0; i < r->total; i++) {
        Message* msg = recent(r, i);
        if(!msg->direct || msg->status != Accepted) {
            continue;
        }
        unsigned j = mc_find_receipt(m, msg);
        if(j != MSG_CAP && now - msg->sent_at >= m->receipts[j].timeout) {
            mc_status(r, msg, NoAck);
        }
    }
    if(m->wait != McIdle) {
        uint32_t timeout = (m->wait == McQuery ? 1800 : m->wait == McList ? 5000 : 3000);
        if(now - m->since < timeout) {
            return 0;
        }
        r->state = 0;
        mc_error(m, r, true);
        if(m->failed) {
            return 0;
        }
    }
    MCCommand cmd = m->next;
    m->next = McIdle;
    if(cmd == McStart || cmd == McVerifyRadio || cmd == McVerifyPermissions) {
        const uint8_t app[] = {1, 0, 0, 0, 0, 0, 0, 0, 'M', 'e', 's', 'h', 'T', 'a', 'l', 'k'};
        memcpy(out + 3, app, sizeof(app));
        return mc_request(m, out, now, cmd, sizeof(app));
    }
    if(cmd == McReadTime || cmd == McVerifyTime) {
        out[3] = 5;
        return mc_request(m, out, now, cmd, 1);
    }
    if(cmd == McSetTime) {
        // Never apply a stale sample after the worker stalls.
        if(now - m->since < 2000) {
            out[3] = 6;
            mc_put(out + 4, m->clock_target);
            return mc_request(m, out, now, cmd, 5);
        }
        cmd = r->ready ? McIdle : McList;
    }
    if(cmd == McList) {
        out[3] = 4;
        return mc_request(m, out, now, cmd, 1);
    }
    if(cmd == McChannel) {
        out[3] = 31;
        out[4] = m->index;
        return mc_request(m, out, now, cmd, 2);
    }
    if(!r->ready) {
        return 0;
    }
    if(cmd == McVerifyFlags) {
        out[3] = 30;
        memcpy(out + 4, m->edit + 1, 32);
        return mc_request(m, out, now, cmd, 33);
    }
    if(cmd == McWriteFavorite) {
        Contact* c = contact(r, m->peer);
        if(!c || m->ambiguous[c - r->nodes] || memcmp(m->keys[c - r->nodes], m->edit + 1, 32)) {
            m->result = -1;
            return 0;
        }
        memcpy(out + 3, m->edit, sizeof(m->edit));
        return mc_request(m, out, now, cmd, sizeof(m->edit));
    }
    if(m->pending && !m->misses && now - m->polled < 15000) {
        memcpy(m->lookup, m->refresh[--m->pending], 32);
        m->lookup_time = m->refresh_time[m->pending];
        out[3] = 30;
        memcpy(out + 4, m->lookup, 32);
        return mc_request(m, out, now, McLookup, 33);
    }
    if(m->queued || now - m->polled >= 15000) {
        m->queued = false;
        out[3] = 10;
        return mc_request(m, out, now, McSync, 1);
    }
    return 0;
}
static bool mc_idle(MC* m, Radio* r) {
    return m->detected && !m->failed && r->ready && r->self && m->wait == McIdle &&
           m->next == McIdle;
}
static inline bool mc_check_clock(MC* m, Radio* r, bool read_only) {
    if(!mc_idle(m, r) || m->paused || m->resume) {
        return false;
    }
    m->clock_read_only = read_only;
    m->clock_sample = false;
    m->clock_status = "Check RTC";
    m->next = McReadTime;
    return true;
}
static inline size_t mc_telemetry(MC* m, Radio* r, uint8_t* out, uint32_t now, Contact* c) {
    Telemetry* t = &m->telemetry;
    if(!mc_idle(m, r) || m->paused || m->resume || !c || m->ambiguous[c - r->nodes] ||
       t->state == TelemWaiting || t->state == TelemSending) {
        return 0;
    }
    *t = (Telemetry){.state = TelemSending};
    memcpy(t->key, m->keys[c - r->nodes], 32);
    out[3] = 50; // SEND_BINARY_REQ, with a tag echoed in PUSH_BINARY_RESPONSE
    memcpy(out + 4, t->key, 32);
    out[36] = 3; // GET_TELEMETRY_DATA with no additional permission exclusions
    memset(out + 37, 0, 4);
    return mc_request(m, out, now, McTelemetry, 38);
}
static inline size_t mc_set_name(MC* m, Radio* r, uint8_t* out, uint32_t now, const char* name) {
    size_t len = name ? strlen(name) : 0;
    if(!mc_idle(m, r) || !owner_name_ok((Slice){(const uint8_t*)name, len}, 31)) {
        return 0;
    }
    m->verify_name = true;
    m->verify_power = false;
    m->result = 0;
    memcpy(m->edit, name, len + 1);
    out[3] = 8;
    memcpy(out + 4, name, len);
    return mc_request(m, out, now, McSetRadio, len + 1);
}
static inline size_t mc_set_power(MC* m, Radio* r, uint8_t* out, uint32_t now, int power) {
    if(!mc_idle(m, r) || power < -9 || power > 22 || power > m->max_power || m->max_power <= 0) {
        return 0;
    }
    m->verify_name = false;
    m->verify_power = true;
    m->requested_power = power;
    m->result = 0;
    mc_put(m->edit, m->frequency_khz);
    mc_put(m->edit + 4, m->bandwidth_hz);
    m->edit[8] = m->sf;
    m->edit[9] = m->cr;
    out[3] = 12;
    out[4] = (uint8_t)power;
    return mc_request(m, out, now, McSetRadio, 2);
}
static inline size_t mc_set_radio(
    MC* m,
    Radio* r,
    uint8_t out[MC_TX_CAP],
    uint32_t now,
    uint32_t freq_khz,
    uint32_t bw_hz,
    uint8_t sf,
    uint8_t cr) {
    if(!mc_idle(m, r)) {
        return 0;
    }
    // v9+ defaults an omitted repeat flag to off. Never guess after a short device reply.
    if((m->version >= 9 && !m->repeat_known) || freq_khz < 150000 || freq_khz > 2500000 ||
       bw_hz < 7000 || bw_hz > 500000 || sf < 5 || sf > 12 || cr < 5 || cr > 8) {
        m->result = -1;
        return 0;
    }
    m->result = 0;
    m->verify_name = false;
    m->verify_power = false;
    out[3] = 11;
    mc_put(out + 4, freq_khz);
    mc_put(out + 8, bw_hz);
    out[12] = sf;
    out[13] = cr;
    memcpy(m->edit, out + 4, 10);
    if(m->version >= 9) {
        out[14] = m->repeat;
    }
    return mc_request(m, out, now, McSetRadio, m->version >= 9 ? 12 : 11);
}
static inline size_t mc_send(
    MC* m,
    Radio* r,
    uint8_t* out,
    uint32_t now,
    uint32_t stamp,
    uint32_t id,
    uint32_t peer,
    uint8_t channel,
    const char* text) {
    if(!mc_idle(m, r) || !id || !stamp || !text || !*text) {
        return 0;
    }
    size_t len = strlen(text);
    if(len > DRAFT_MAX) {
        return 0;
    }
    bool direct = peer != BROADCAST;
    size_t header = direct ? 13 : 7;
    if(direct) {
        Contact* c = contact(r, peer);
        if(!c || m->ambiguous[c - r->nodes]) {
            return 0;
        }
        memcpy(out + 10, m->keys[c - r->nodes], 6);
    } else if(channel >= MC_CHANNEL_CAP || !(m->channels & (UINT32_C(1) << channel))) {
        return 0;
    }
    if(stamp <= m->last_stamp) {
        stamp = m->last_stamp + 1;
    }
    if(!stamp) {
        return 0;
    }
    m->last_stamp = stamp;
    out[3] = direct ? 2 : 3;
    out[4] = 0;
    out[5] = direct ? 0 : channel;
    mc_put(out + 6, stamp);
    memcpy(out + 3 + header, text, len);
    record_msg(r, peer, id, direct, Submitted, (Slice){(const uint8_t*)text, len});
    recent(r, 0)->sent_at = now;
    if(direct) {
        memcpy(recent(r, 0)->peer_key, m->keys[contact(r, peer) - r->nodes], 32);
    }
    recent(r, 0)->channel = direct ? 0 : channel;
    m->message = id;
    return mc_request(m, out, now, direct ? McDirect : McGroup, header + len);
}
static inline size_t
    mc_manage(MC* m, Radio* r, uint8_t* out, uint32_t now, uint32_t peer, NodeAction action) {
    Contact* c = contact(r, peer);
    if(!mc_idle(m, r) || action < RemoveNode || action > UnfavoriteNode || !c ||
       m->ambiguous[c - r->nodes]) {
        return 0;
    }
    m->result = 0;
    m->peer = peer;
    m->flag_mask = 1;
    m->flag_value = action == FavoriteNode;
    memcpy(m->edit + 1, m->keys[c - r->nodes], 32);
    out[3] = action == RemoveNode ? 15 : 30;
    memcpy(out + 4, m->edit + 1, 32);
    return mc_request(m, out, now, action == RemoveNode ? McDelete : McReadFavorite, 33);
}
static inline bool mc_modes_valid(uint8_t modes) {
    return modes < 64 && (modes & 3) != 3 && (modes & 12) != 12 && (modes & 48) != 48;
}
static inline size_t mc_permissions(
    MC* m,
    Radio* r,
    uint8_t* out,
    uint32_t now,
    uint32_t peer,
    uint8_t value,
    uint8_t location) {
    if(!mc_idle(m, r) || m->paused || m->resume || m->version < 7) {
        return 0;
    }
    if(peer) {
        Contact* c = contact(r, peer);
        if(value > 7 || !c || m->ambiguous[c - r->nodes]) return 0;
        // Apply only changed grants to the freshly fetched record.
        m->peer = peer;
        m->flag_mask = (m->grants[c - r->nodes] ^ value) << 1;
        m->flag_value = (value << 1) & m->flag_mask;
        memcpy(m->edit + 1, m->keys[c - r->nodes], 32);
        out[3] = 30;
        memcpy(out + 4, m->edit + 1, 32);
        m->result = 0;
        return mc_request(m, out, now, McReadFavorite, 33);
    }
    if(!mc_modes_valid(value) || location > 1 || !mc_modes_valid(m->telemetry_modes) ||
       m->advert_location > 1)
        return 0;
    // CMD_SET_OTHER_PARAMS. Preserve manual contacts and omit optional multi-ACK.
    out[3] = 38;
    out[4] = m->edit[2] = m->manual_contacts;
    out[5] = m->edit[1] = value;
    out[6] = m->edit[0] = location;
    m->result = 0;
    return mc_request(m, out, now, McSetPermissions, 4);
}
static inline size_t
    mc_pair_config(MC* m, Radio* r, uint8_t* out, uint32_t now, const PairConfig* cfg) {
    if(!mc_idle(m, r) || m->paused || m->resume) {
        return 0;
    }
    if(cfg && (!r->ble.valid || !cfg->valid || cfg->mode != 1 || cfg->pin < 100000 ||
               cfg->pin > 999999)) {
        return 0;
    }
    out[3] = 0xf3;
    out[4] = 0x41;
    out[5] = 1;
    if(cfg) {
        out[6] = cfg->enabled;
        memcpy(out + 7, &cfg->pin, 4);
    }
    m->result = 0;
    return mc_request(m, out, now, McPair, cfg ? 8 : 3);
}
static inline size_t
    mc_alerts(MC* m, Radio* r, uint8_t* out, uint32_t now, bool write, uint8_t flags, uint8_t tone) {
    if(!mc_idle(m, r) || m->paused || m->resume ||
       (write && (!r->ext_valid || flags > 7 || tone > 2))) {
        return 0;
    }
    const uint8_t cmd[] = {0xf2, 0x41, 1, flags, tone};
    memcpy(out + 3, cmd, sizeof(cmd));
    m->result = 0;
    return mc_request(m, out, now, McAlerts, write ? 5 : 3);
}
static inline size_t mc_advert(MC* m, Radio* r, uint8_t* out, uint32_t now) {
    if(!mc_idle(m, r)) {
        return 0;
    }
    m->result = 0;
    out[3] = 7;
    out[4] = 0;
    return mc_request(m, out, now, McAdvert, 2);
}
