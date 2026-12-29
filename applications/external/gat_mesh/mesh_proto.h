#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define NODE_CAP  96
#define MSG_CAP   24
#define BROADCAST UINT32_MAX
#define DRAFT_MAX 100

typedef struct {
    uint32_t id;
    char name[23];
    char short_name[8];
    uint8_t channel;
    bool favorite;
    uint8_t kind, path;
    uint32_t heard, advert_rx;
} Contact;
typedef enum {
    Incoming,
    Submitted,
    Accepted,
    Rejected,
    Ack,
    Relayed,
    NoAck,
    Unknown
} Status;
typedef struct {
    uint32_t id, peer, sent_at, received_at;
    Status status;
    bool direct, unseen;
    uint8_t channel;
    char text[238];
    uint8_t peer_key[32];
} Message;
typedef struct {
    uint32_t pin;
    uint8_t mode;
    bool enabled, valid;
} PairConfig;
typedef struct {
    PairConfig ble;
    Contact nodes[NODE_CAP];
    Message messages[MSG_CAP];
    uint32_t self, frames, received, errors, wall_clock;
    unsigned count, total, newest, unread;
    uint8_t retained_channels;
    const uint8_t* mc_identity;
    uint32_t configured_channels;
    char mt_names[8][17];
    bool ready, full, refresh, rebooted, history_dirty;
    uint8_t ext[88], ext_len, ext_flags;
    uint8_t ext_tone;
    uint32_t tone_query;
    bool ext_valid;
    bool lora_valid, preset;
    char long_name[40], short_name[8];
    uint8_t local_mac[6];
    bool owner_valid, licensed, has_unmessagable, unmessagable;
    uint32_t freq_khz, bw_hz;
    uint8_t sf, cr, region, lora_len;
    uint8_t lora[192]; // Firmware's LoRaConfig maximum is 94 bytes. Allow future fields.
    uint8_t buf[512];
    unsigned state, len, used;
} Radio;

typedef struct {
    const uint8_t* p;
    size_t n;
} Slice;
typedef struct {
    unsigned key;
    uint32_t num;
    Slice bytes;
} Field;
static bool varint(Slice* s, uint32_t* out) {
    *out = 0;
    for(unsigned i = 0; i < 10 && s->n; i++) {
        uint8_t b = *s->p++;
        s->n--;
        if(i < 5) {
            *out |= (uint32_t)(b & 127) << (7 * i);
        }
        if(!(b & 128)) {
            return true;
        }
    }
    return false;
}
static bool next_field(Slice* s, Field* f) {
    *f = (Field){0};
    uint32_t key, n;
    if(!varint(s, &key) || key < 8) {
        return false;
    }
    f->key = key;
    switch(key & 7) {
    case 0:
        return varint(s, &f->num);
    case 1:
        n = 8;
        break;
    case 2:
        if(!varint(s, &n)) {
            return false;
        }
        break;
    case 5:
        n = 4;
        break;
    default:
        return false;
    }
    if(n > s->n) {
        return false;
    }
    if((key & 7) == 5) {
        memcpy(&f->num, s->p, 4);
    }
    if((key & 7) == 2) {
        f->bytes = (Slice){s->p, n};
    }
    s->p += n;
    s->n -= n;
    return true;
}
static Field field(Slice s, unsigned key) {
    Field f;
    while(next_field(&s, &f)) {
        if(f.key == key) {
            return f;
        }
    }
    return (Field){0};
}
#include "owner.h"
// Sub-GHz modemPresetToParams and bwCodeToKHz from the target firmware's MeshRadio.h.
static const struct {
    uint16_t code;
    uint32_t hz;
} mt_bandwidths[] = {
    {8, 7800},
    {10, 10400},
    {16, 15600},
    {21, 20800},
    {31, 31250},
    {42, 41700},
    {62, 62500},
    {125, 125000},
    {250, 250000},
    {500, 500000},
};
static inline bool mt_modem_values(uint32_t mode, uint32_t* bw_hz, uint8_t* sf, uint8_t* cr) {
    static const struct {
        uint8_t bw, sf, cr;
    } modes[] = {
        {8, 11, 5},
        {7, 12, 8},
        {8, 11, 5}, // deprecated VERY_LONG_SLOW falls back to LONG_FAST
        {8, 10, 5},
        {8, 9, 5},
        {8, 8, 5},
        {8, 7, 5},
        {7, 11, 8},
        {9, 7, 5},
        {9, 11, 8},
        {7, 9, 5},
        {7, 10, 5},
        {6, 7, 6},
        {6, 8, 6},
        {2, 7, 5},
        {2, 8, 6},
        {9, 9, 5},
    };
    if(mode >= sizeof(modes) / sizeof(modes[0])) {
        return false;
    }
    *bw_hz = mt_bandwidths[modes[mode].bw].hz;
    *sf = modes[mode].sf;
    *cr = modes[mode].cr;
    return true;
}
static inline bool lora_preset_values(const Radio* r, uint32_t* bw_hz, uint8_t* sf, uint8_t* cr) {
    if(!r->lora_valid || r->region == 13 || r->lora_len > sizeof(r->lora)) {
        return false;
    }
    return mt_modem_values(field((Slice){r->lora, r->lora_len}, 16).num, bw_hz, sf, cr);
}
static void read_lora(Radio* r, Slice cfg) {
    r->lora_valid = false;
    if(!cfg.n || cfg.n > sizeof(r->lora)) {
        return;
    }
    Slice s = cfg;
    unsigned seen = 0;
    while(s.n) {
        Field f;
        if(!next_field(&s, &f)) {
            return;
        }
        unsigned tag = f.key >> 3;
        if(tag <= 5 || tag == 7 || tag == 14) {
            if((seen & (1u << tag)) || (f.key & 7) != (tag == 14 ? 5u : 0u)) {
                return;
            }
            seen |= 1u << tag;
        }
    }
    uint32_t bits = field(cfg, 117).num, region = field(cfg, 56).num;
    float mhz;
    memcpy(&mhz, &bits, 4);
    if(!(mhz == 0 || (mhz >= 150 && mhz <= 960)) || region > 255 || region == 13) {
        return;
    }
    r->freq_khz = (uint32_t)(mhz * 1000.0f + 0.5f);
    r->region = region;
    r->preset = field(cfg, 8).num != 0;
    memcpy(r->lora, cfg.p, cfg.n);
    r->lora_len = cfg.n;
    uint32_t cr = field(cfg, 40).num;
    if(r->preset) {
        r->lora_valid = true;
        r->lora_valid = lora_preset_values(r, &r->bw_hz, &r->sf, &r->cr);
        if(cr > r->cr && cr <= 8) {
            r->cr = cr;
        }
    } else {
        uint32_t code = field(cfg, 24).num, sf = field(cfg, 32).num;
        if(sf < 5 || sf > 12 || cr < 5 || cr > 8) {
            return;
        }
        if(!code) {
            code = 250;
        }
        for(unsigned i = 0; i < sizeof(mt_bandwidths) / sizeof(mt_bandwidths[0]); i++) {
            if(code != mt_bandwidths[i].code) {
                continue;
            }
            r->bw_hz = mt_bandwidths[i].hz;
            r->sf = sf;
            r->cr = cr;
            r->lora_valid = true;
            break;
        }
    }
}
static uint8_t* mt_put_uint(uint8_t* p, unsigned n) {
    while(n >= 128) {
        *p++ = (n & 127) | 128;
        n >>= 7;
    }
    *p++ = n;
    return p;
}
static inline size_t mt_wrap_lora(Radio* r, uint8_t out[256], uint32_t id, unsigned n);
static inline size_t mt_set_lora(
    Radio* r,
    uint8_t out[256],
    uint32_t id,
    uint32_t freq_khz,
    uint32_t bw_hz,
    uint8_t sf,
    uint8_t cr,
    bool restore) {
    if(!r->ready || !r->lora_valid || !r->self || r->self == BROADCAST || !id || !r->lora_len ||
       r->lora_len > sizeof(r->lora) || r->region == 13 ||
       (freq_khz && (freq_khz < 150000 || freq_khz > 960000))) {
        return 0;
    }
    bool modem = restore || bw_hz != r->bw_hz || sf != r->sf || cr != r->cr;
    unsigned code = 0;
    if(restore) {
        if(!lora_preset_values(r, &bw_hz, &sf, &cr)) {
            return 0;
        }
    } else if(modem) {
        for(unsigned i = 0; i < sizeof(mt_bandwidths) / sizeof(mt_bandwidths[0]); i++) {
            if(mt_bandwidths[i].hz == bw_hz) {
                code = mt_bandwidths[i].code;
            }
        }
        if(!code || sf < 5 || sf > 12 || cr < 5 || cr > 8) {
            return 0;
        }
    }
    // Keep original float bits on modem-only edits, including sub-kHz precision.
    Slice s = {r->lora, r->lora_len};
    uint8_t* p = out + 32;
    while(s.n) {
        Field f;
        const uint8_t* start = s.p;
        if(!next_field(&s, &f)) {
            return 0;
        }
        if((modem && (f.key == 8 || f.key == 24 || f.key == 32 || f.key == 40)) ||
           (f.key == 117 && freq_khz != r->freq_khz)) {
            continue;
        }
        memcpy(p, start, s.p - start);
        p += s.p - start;
    }
    if(modem) {
        if(restore) {
            *p++ = 8;
            *p++ = 1;
        } else {
            *p++ = 24;
            p = mt_put_uint(p, code);
            *p++ = 32;
            *p++ = sf;
            *p++ = 40;
            *p++ = cr;
        }
    }
    if(freq_khz && freq_khz != r->freq_khz) {
        float mhz = freq_khz / 1000.0f;
        *p++ = 117;
        memcpy(p, &mhz, 4);
        p += 4;
    }
    return mt_wrap_lora(r, out, id, p - (out + 32));
}
static inline size_t
    mt_wrap_config(Radio* r, uint8_t out[256], uint32_t id, unsigned n, uint8_t key) {
    if(!r->ready || !r->self || r->self == BROADCAST || !id || !n || n > 224) {
        return 0;
    }
    // Local ADMIN_APP set_config. Both nested config keys fit in one byte.
    unsigned config = n + 2 + (n >= 128), admin = config + 3 + (config >= 128);
    unsigned data = admin + 4 + (admin >= 128), packet_len = data + 12 + (data >= 128);
    uint8_t* p = out + 4;
    *p++ = 10;
    p = mt_put_uint(p, packet_len);
    *p++ = 21;
    memcpy(p, &r->self, 4);
    p += 4;
    *p++ = 53;
    memcpy(p, &id, 4);
    p += 4;
    *p++ = 34;
    p = mt_put_uint(p, data);
    *p++ = 8;
    *p++ = 6;
    *p++ = 18;
    p = mt_put_uint(p, admin);
    p = mt_put_uint(p, 274);
    p = mt_put_uint(p, config);
    *p++ = key;
    p = mt_put_uint(p, n);
    memmove(p, out + 32, n);
    unsigned len = p - out + n;
    out[0] = 0x94;
    out[1] = 0xc3;
    out[2] = 0;
    out[3] = len - 4;
    return len;
}
static inline size_t mt_wrap_lora(Radio* r, uint8_t out[256], uint32_t id, unsigned n) {
    return mt_wrap_config(r, out, id, n, 50);
}
static inline size_t mt_pair_write(Radio* r, uint8_t out[256], uint32_t id, PairConfig cfg) {
    if(!r->ble.valid || !cfg.valid || cfg.pin > 999999 || cfg.mode > 2) {
        return 0;
    }
    uint8_t* p = out + 32;
    *p++ = 8;
    *p++ = cfg.enabled;
    *p++ = 16;
    *p++ = cfg.mode;
    *p++ = 24;
    p = mt_put_uint(p, cfg.pin);
    return mt_wrap_config(r, out, id, p - (out + 32), 58);
}
static inline size_t write_lora(
    Radio* r,
    uint8_t out[256],
    uint32_t id,
    uint32_t freq_khz,
    uint32_t bw_hz,
    uint8_t sf,
    uint8_t cr) {
    return mt_set_lora(r, out, id, freq_khz, bw_hz, sf, cr, false);
}
static inline size_t
    write_lora_preset(Radio* r, uint8_t out[256], uint32_t id, uint32_t freq_khz) {
    return mt_set_lora(r, out, id, freq_khz, 0, 0, 0, true);
}
#include "regions.h"
// Retain the complete local ExternalNotificationConfig, including unknown fields.
static void read_external(Radio* r, Slice cfg) {
    r->ext_valid = false;
    if(cfg.n > sizeof(r->ext)) {
        return;
    }
    Slice s = cfg;
    Field f;
    while(s.n) {
        if(!next_field(&s, &f)) {
            return;
        }
    }
    memcpy(r->ext, cfg.p, cfg.n);
    r->ext_len = cfg.n;
    r->ext_flags = (!!field(cfg, 8).num) | (!!field(cfg, 40).num << 1) |
                   (!!field(cfg, 88).num << 2);
    r->ext_valid = true;
}
// Local ADMIN_APP set_module_config. Never address another node or broadcast.
static inline size_t write_external(Radio* r, uint8_t out[132], uint32_t id, uint8_t bits) {
    if(!r->ready || !r->ext_valid || !r->self || r->self == BROADCAST || !id || bits > 7) {
        return 0;
    }
    Slice s = {r->ext, r->ext_len};
    uint8_t* p = out + 22;
    while(s.n) {
        const uint8_t* start = s.p;
        Field f;
        if(!next_field(&s, &f)) {
            return 0;
        }
        if(f.key == 8 || f.key == 40 || f.key == 88) {
            continue;
        }
        memcpy(p, start, s.p - start);
        p += s.p - start;
    }
    const uint8_t keys[] = {8, 40, 88};
    for(unsigned i = 0; i < 3; i++) {
        if(bits & (1u << i)) {
            *p++ = keys[i];
            *p++ = 1;
        }
    }
    unsigned n = p - (out + 22);
    const uint8_t hdr[] = {0x94, 0xc3,  0, n + 23, 10, n + 21, 21,   0, 0,     0,  0,
                           34,   n + 9, 8, 6,      18, n + 5,  0x9a, 2, n + 2, 26, n};
    memcpy(out, hdr, sizeof(hdr));
    memcpy(out + 7, &r->self, 4);
    *p++ = 53;
    memcpy(p, &id, 4);
    p += 4;
    return p - out;
}
static void display_text(char* dst, size_t size, Slice s) {
    size_t n = 0;
    for(size_t i = 0; i < s.n && n + 1 < size; i++) {
        unsigned c = s.p[i];
        if((c & 0xc0) == 0x80) {
            continue;
        }
        dst[n++] = c >= 32 && c < 127 ? c : c >= 128 ? '?' : ' ';
    }
    dst[n] = 0;
}
static Contact* contact(Radio* r, uint32_t id) {
    for(unsigned i = 0; i < r->count; i++) {
        if(r->nodes[i].id == id) {
            return r->nodes + i;
        }
    }
    return NULL;
}
typedef enum {
    RemoveNode = 38,
    FavoriteNode = 39,
    UnfavoriteNode = 40
} NodeAction;
static inline size_t
    manage_node(Radio* r, uint8_t out[40], uint32_t id, uint32_t peer, NodeAction action) {
    if(!r->ready || !r->self || r->self == BROADCAST || !id || !peer || peer == r->self ||
       peer == BROADCAST || !contact(r, peer) || action < RemoveNode || action > UnfavoriteNode) {
        return 0;
    }
    uint8_t hdr[] = {0x94, 0xc3, 0, 0, 10, 0, 21, 0, 0, 0, 0, 34, 0, 8, 6, 18, 0};
    memcpy(out, hdr, sizeof(hdr));
    memcpy(out + 7, &r->self, 4);
    uint8_t* p = out + sizeof(hdr);
    *p++ = 0x80 | ((action << 3) & 127);
    *p++ = action >> 4;
    do {
        *p++ = (peer & 127) | (peer > 127 ? 128 : 0);
        peer >>= 7;
    } while(peer);
    out[16] = p - out - 17;
    out[12] = p - out - 13;
    *p++ = 53;
    memcpy(p, &id, 4);
    p += 4;
    out[5] = p - out - 6;
    out[3] = p - out - 4;
    return p - out;
}
static void learn(Radio* r, uint32_t id, Slice user, unsigned channel) {
    if(!id || id == r->self || id == BROADCAST) {
        return;
    }
    Contact* c = contact(r, id);
    if(!c) {
        if(r->count == NODE_CAP) {
            r->full = true;
            return;
        }
        c = &r->nodes[r->count++];
        *c = (Contact){.id = id};
    }
    if(channel < 8 && (user.n || !c->name[0])) {
        c->channel = channel;
    }
    Slice name = field(user, 18).bytes, sh = field(user, 26).bytes;
    if(user.n) {
        display_text(c->short_name, sizeof(c->short_name), sh);
    }
    if(!name.n) {
        name = sh;
    }
    if(name.n) {
        display_text(c->name, sizeof(c->name), name);
    }
}
static Message* recent(Radio* r, unsigned index) {
    return &r->messages[(r->newest + MSG_CAP - index) % MSG_CAP];
}
static void
    record_msg(Radio* r, uint32_t peer, uint32_t id, bool direct, Status status, Slice text) {
    r->history_dirty = true;
    r->newest = (r->newest + 1) % MSG_CAP;
    if(r->total < MSG_CAP) {
        r->total++;
    }
    Message* m = recent(r, 0);
    *m = (Message){.id = id, .peer = peer, .direct = direct, .status = status};
    display_text(m->text, sizeof(m->text), text);
    if(status == Incoming && r->unread < MSG_CAP) {
        r->unread++;
    }
}
static inline bool
    expire_messages(Radio* r, uint32_t now, uint32_t submit_limit, uint32_t ack_limit) {
    bool changed = false;
    for(unsigned i = 0; i < r->total; i++) {
        Message* m = recent(r, i);
        uint32_t age = now - m->sent_at;
        if(m->status == Submitted && age >= submit_limit) {
            m->status = Unknown;
            changed = true;
        } else if(m->status == Accepted && age >= ack_limit) {
            m->status = NoAck;
            changed = true;
        }
    }
    r->history_dirty |= changed;
    return changed;
}
static void update_msg(Radio* r, uint32_t id, Status status, uint32_t source) {
    for(unsigned i = 0; id && i < r->total; i++) {
        Message* m = recent(r, i);
        if(m->id == id && m->status != Incoming) {
            if(m->status == Ack) {
                return;
            }
            if(status == Ack) {
                if(!source || source == r->self) {
                    status = Relayed;
                } else if(!m->direct || source != m->peer) {
                    return;
                }
            }
            if(m->status == Relayed && status != Ack) {
                return;
            }
            if(status == Accepted && m->status != Submitted && m->status != Unknown) {
                return;
            }
            r->history_dirty |= m->status != status;
            m->status = status;
            return;
        }
    }
}
static const char* const radio_tunes[] = {
    "Short:d=16,o=6,b=160:c",
    "Double:d=16,o=6,b=160:c,p,c",
    "Chime:d=8,o=6,b=180:c,e,g"};
// Local ADMIN_APP only. Tone 3 reads the current RTTTL without changing it.
static inline size_t mt_ringtone(Radio* r, uint8_t out[80], uint32_t id, unsigned tone) {
    if(!r->ready || !r->self || r->self == BROADCAST || !id || tone > 3) {
        return 0;
    }
    unsigned len = tone == 3 ? 0 : strlen(radio_tunes[tone]);
    unsigned n = len ? len + 3 : 2, data = n + (len ? 4 : 6);
    const uint8_t hdr[] = {
        0x94, 0xc3, 0, data + 14, 10, data + 12, 21, 0, 0, 0, 0, 34, data, 8, 6, 18, n};
    memcpy(out, hdr, sizeof(hdr));
    memcpy(out + 7, &r->self, 4);
    uint8_t* p = out + sizeof(hdr);
    if(len) {
        *p++ = 0xaa;
        *p++ = 2;
        *p++ = len;
        memcpy(p, radio_tunes[tone], len);
        p += len;
    } else {
        *p++ = 112;
        *p++ = 1;
        *p++ = 24;
        *p++ = 1;
        r->tone_query = id;
    }
    *p++ = 53;
    memcpy(p, &id, 4);
    return p + 4 - out;
}
static void packet(Radio* r, Slice p) {
    uint32_t from = field(p, 13).num, to = field(p, 21).num, id = field(p, 53).num;
    Slice data = field(p, 34).bytes, payload = field(data, 18).bytes;
    unsigned port = field(data, 8).num;
    if(port == 6 && r->tone_query && from == r->self && to == r->self &&
       field(data, 53).num == r->tone_query && field(payload, 122).key) {
        Slice tune = field(payload, 122).bytes;
        r->ext_tone = 3;
        for(unsigned i = 0; i < 3; i++) {
            if(tune.n == strlen(radio_tunes[i]) && !memcmp(tune.p, radio_tunes[i], tune.n)) {
                r->ext_tone = i;
            }
        }
        r->tone_query = 0;
        return;
    }
    if(port == 5) {
        Field error = field(payload, 24);
        if(!error.key || !r->self || to != r->self) {
            return;
        }
        uint32_t code = error.num;
        Status result = !code ? Ack : (code == 3 || code == 5 || code == 8) ? NoAck : Rejected;
        update_msg(r, field(data, 53).num, result, from);
        return;
    }
    if(!from || from == r->self || (to != BROADCAST && to != r->self)) {
        return;
    }
    learn(r, from, port == 4 ? payload : (Slice){0}, field(p, 24).num);
    Contact* source = contact(r, from);
    uint32_t rx = field(p, 61).num;
    if(source && rx > source->heard) {
        source->heard = rx;
    }
    if(port != 1 || !payload.n) {
        return;
    }
    for(unsigned i = 0; id && i < r->total; i++) {
        Message* m = recent(r, i);
        if(m->status == Incoming && m->peer == from && m->id == id) {
            return;
        }
    }
    record_msg(r, from, id, to != BROADCAST, Incoming, payload);
    recent(r, 0)->received_at = r->wall_clock;
    recent(r, 0)->unseen = true;
    recent(r, 0)->channel = field(p, 24).num;
}
static void decode(Radio* r, Slice s) {
    Field f;
    r->frames++;
    while(next_field(&s, &f)) {
        Slice b = f.bytes;
        switch(f.key) {
        case 18:
            packet(r, b);
            break;
        case 26: {
            uint32_t self = field(b, 8).num;
            if(self && (self != r->self || r->refresh)) {
                r->lora_valid = false;
                r->owner_valid = false;
                r->refresh = false;
                r->configured_channels = 0;
                memset(r->mt_names, 0, sizeof(r->mt_names));
                r->count = 0;
                r->full = false;
                r->self = self;
            }
            break;
        }
        case 34: {
            uint32_t peer = field(b, 8).num;
            if(peer && peer == r->self && field(b, 18).key) {
                Slice user = field(b, 18).bytes, mac = field(user, 34).bytes;
                memset(r->local_mac, 0, sizeof(r->local_mac));
                if(mac.n == 6) {
                    memcpy(r->local_mac, mac.p, 6);
                }
                read_owner(r, user);
            }
            learn(r, peer, field(b, 18).bytes, field(b, 56).num);
            Contact* c = contact(r, peer);
            if(c) {
                c->favorite = field(b, 80).num != 0;
                uint32_t heard = field(b, 45).num;
                if(heard > c->heard) {
                    c->heard = heard;
                }
                Field hops = field(b, 72);
                c->path = hops.key && hops.num < 255 ? hops.num + 1 : 0;
            }
            break;
        }
        case 42: {
            Field bt = field(b, 58);
            if(bt.key) {
                uint32_t mode = field(bt.bytes, 16).num, pin = field(bt.bytes, 24).num;
                uint32_t enabled = field(bt.bytes, 8).num;
                r->ble = (PairConfig){
                    pin,
                    mode,
                    enabled,
                    mode <= 2 && enabled <= 1 && pin <= 999999 && (mode != 1 || pin)};
            }
            Field lora = field(b, 50);
            if(lora.key) {
                read_lora(r, lora.bytes);
            }
            break;
        }
        case 56:
            r->ready = f.num == 1 && r->self && !r->rebooted;
            break;
        case 64:
            if(f.num) {
                r->ready = false;
                r->rebooted = true;
                r->ble = (PairConfig){0};
                r->owner_valid = false;
                r->ext_valid = false;
                r->lora_valid = false;
                r->refresh = true;
                expire_messages(r, 0, 0, 0);
            }
            break;
        case 74: {
            Field ext = field(b, 26);
            if(ext.key) {
                read_external(r, ext.bytes);
            }
            break;
        }
        case 82: { // FromRadio.channel
            uint32_t index = field(b, 8).num, role = field(b, 24).num;
            if(index >= 8) {
                break;
            }
            r->configured_channels &= ~(1u << index);
            r->mt_names[index][0] = 0;
            if(role == 1 || role == 2) {
                r->configured_channels |= 1u << index;
                display_text(
                    r->mt_names[index],
                    sizeof(r->mt_names[index]),
                    field(field(b, 18).bytes, 26).bytes);
            }
            break;
        }
        case 90:
            update_msg(r, field(b, 32).num, field(b, 8).num ? Rejected : Accepted, 0);
            break;
        }
    }
}
static bool feed(Radio* r, uint8_t c) {
    r->received++;
    switch(r->state) {
    case 0:
        r->state = c == 0x94;
        break;
    case 1:
        r->state = c == 0xc3 ? 2 : c == 0x94;
        break;
    case 2:
        r->len = (unsigned)c << 8;
        r->state = 3;
        break;
    case 3:
        r->len |= c;
        r->used = 0;
        if(!r->len || r->len > sizeof(r->buf)) {
            r->state = 0;
            r->errors++;
        } else {
            r->state = 4;
        }
        break;
    default:
        r->buf[r->used++] = c;
        if(r->used == r->len) {
            r->state = 0;
            decode(r, (Slice){r->buf, r->len});
            return true;
        }
    }
    return false;
}
// ToRadio.packet > MeshPacket.decoded > Data. All lengths fit one varint byte.
static size_t
    encode(uint8_t out[132], uint32_t to, uint32_t id, uint8_t channel, const char* text) {
    size_t n = strlen(text);
    if(!to || !id || !n || n > DRAFT_MAX || channel > 7) {
        return 0;
    }
    uint8_t* p = out + 6;
    *p++ = 21;
    memcpy(p, &to, 4);
    p += 4;
    *p++ = 24;
    *p++ = channel;
    *p++ = 34;
    *p++ = n + 4;
    *p++ = 8;
    *p++ = 1;
    *p++ = 18;
    *p++ = n;
    memcpy(p, text, n);
    p += n;
    *p++ = 53;
    memcpy(p, &id, 4);
    p += 4;
    // Broadcasts can receive an implicit ACK when the radio hears a relay.
    *p++ = 80;
    *p++ = 1;
    out[0] = 0x94;
    out[1] = 0xc3;
    out[2] = 0;
    out[3] = p - out - 4;
    out[4] = 10;
    out[5] = p - out - 6;
    return p - out;
}
