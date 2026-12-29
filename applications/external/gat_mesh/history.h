#pragma once
#include "mesh_proto.h"
#include <stdlib.h>
#ifndef HISTORY_HOST_TEST
#include <storage/storage.h>
#endif

// Little-endian format, independent of enum sizes, padding and tick counters.
// MTH2 adds a mask of cleared channels after the count. Still accept MTH1.
// MCH1 is separate from both MT formats. Bind the snapshot to the entire public key.
// MTH3 / MCH2 add a local receipt timestamp to each retained message.
enum {
    HistoryMax = 49 + MSG_CAP * (47 + sizeof(((Message*)0)->text))
};
typedef struct {
    uint32_t owner, generation, last, omit;
    bool error, blocked;
} History;

static uint32_t history_hash(const uint8_t* data, size_t n) {
    uint32_t hash = 2166136261u;
    while(n--) {
        hash = (hash ^ *data++) * 16777619u;
    }
    return hash;
}
static uint32_t history_word(const uint8_t* p) {
    uint32_t v;
    memcpy(&v, p, 4);
    return v;
}
static size_t history_pack(Radio* r, uint32_t generation, uint8_t* buf, uint32_t omit) {
    bool timed = false;
    for(unsigned i = 0; i < r->total; i++) {
        if(!(omit & (UINT32_C(1) << i)) && recent(r, i)->received_at) {
            timed = true;
        }
    }
    memcpy(
        buf,
        timed                ? (r->mc_identity ? "MCH2" : "MTH3") :
        r->mc_identity       ? "MCH1" :
        r->retained_channels ? "MTH2" :
                               "MTH1",
        4);
    memcpy(buf + 4, &r->self, 4);
    memcpy(buf + 8, &generation, 4);
    buf[12] = r->total;
    size_t pos = 13;
    if(r->mc_identity) {
        memcpy(buf + pos, r->mc_identity, 32);
        pos += 32;
    } else if(r->retained_channels || timed) {
        buf[pos++] = r->retained_channels;
    }
    for(unsigned i = r->total; i; i--) {
        if(omit & (UINT32_C(1) << (i - 1))) {
            buf[12]--;
            continue;
        }
        Message* m = recent(r, i - 1);
        memcpy(buf + pos, &m->peer, 4);
        memcpy(buf + pos + 4, &m->id, 4);
        pos += 8;
        buf[pos++] = m->status;
        buf[pos++] = (m->channel & 7) | (m->direct ? 8 : 0) | (m->unseen ? 16 : 0);
        if(r->mc_identity) {
            buf[pos - 1] |= (m->channel & 24) << 2;
        }
        size_t n = strlen(m->text);
        buf[pos++] = n;
        if(timed) {
            memcpy(buf + pos, &m->received_at, 4);
            pos += 4;
        }
        if(r->mc_identity && m->direct) {
            memcpy(buf + pos, m->peer_key, 32);
            pos += 32;
        }
        memcpy(buf + pos, m->text, n);
        pos += n;
    }
    uint32_t sum = history_hash(buf, pos);
    memcpy(buf + pos, &sum, 4);
    return pos + 4;
}
static bool history_unpack(Radio* r, const uint8_t* buf, size_t size) {
    bool timed = size >= 18 && !memcmp(buf, r->mc_identity ? "MCH2" : "MTH3", 4);
    bool mask = size >= 18 && (!memcmp(buf, "MTH2", 4) || (!r->mc_identity && timed));
    if(size < 17 || size > HistoryMax ||
       (r->mc_identity ? (size < 49 || (!timed && memcmp(buf, "MCH1", 4)) ||
                          memcmp(buf + 13, r->mc_identity, 32)) :
                         (!mask && memcmp(buf, "MTH1", 4))) ||
       history_word(buf + 4) != r->self || buf[12] > MSG_CAP ||
       history_hash(buf, size - 4) != history_word(buf + size - 4)) {
        return false;
    }
    // Check all bounds before replacing even one message from the fallback snapshot.
    size_t start = r->mc_identity ? 45 : mask ? 14 : 13;
    size_t pos = start;
    for(unsigned i = 0; i < buf[12]; i++) {
        if(pos + 11 > size - 4 || buf[pos + 8] > Unknown ||
           buf[pos + 9] > (r->mc_identity ? 127 : 31) ||
           buf[pos + 10] >= sizeof(r->messages[0].text)) {
            return false;
        }
        pos += 11 + (timed ? 4 : 0) + buf[pos + 10] +
               ((r->mc_identity && (buf[pos + 9] & 8)) ? 32 : 0);
    }
    if(pos != size - 4) {
        return false;
    }
    pos = start;
    r->retained_channels = mask ? buf[13] : 0;
    r->total = r->newest = r->unread = 0;
    for(unsigned i = 0; i < buf[12]; i++) {
        uint32_t peer = history_word(buf + pos), id = history_word(buf + pos + 4);
        Status status = buf[pos + 8];
        if(status == Submitted) {
            status = Unknown;
        }
        if(status == Accepted && (!r->mc_identity || (buf[pos + 9] & 8))) {
            status = NoAck;
        }
        unsigned flags = buf[pos + 9], n = buf[pos + 10];
        pos += 11;
        uint32_t stamp = timed ? history_word(buf + pos) : 0;
        if(timed) {
            pos += 4;
        }
        bool key = r->mc_identity && (flags & 8);
        if(key) {
            pos += 32;
        }
        record_msg(r, peer, id, flags & 8, status, (Slice){buf + pos, n});
        recent(r, 0)->received_at = stamp;
        if(key) {
            memcpy(recent(r, 0)->peer_key, buf + pos - 32, 32);
        }
        recent(r, 0)->channel = (flags & 7) | ((flags >> 2) & 24);
        recent(r, 0)->unseen = flags & 16;
        pos += n;
    }
    r->history_dirty = false;
    return true;
}
static void history_io(History* h, Radio* r, bool save) {
    if(!r->self || (save && (h->blocked || h->owner != r->self || !r->history_dirty))) {
        return;
    }
    if(!save) {
        *h = (History){.owner = r->self};
        r->retained_channels = 0;
        r->total = r->newest = r->unread = 0;
        r->history_dirty = false;
    }
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    uint8_t* buf = malloc(HistoryMax);
    bool invalid = false;
    if(save) {
        storage_common_mkdir(storage, APP_DATA_PATH(""));
    }
    for(unsigned slot = 0; slot < 2; slot++) {
        uint32_t gen = h->generation + 1;
        if(save && slot != (gen & 1)) {
            continue;
        }
        char path[144];
        if(r->mc_identity) {
            char key[65];
            for(unsigned j = 0; j < 32; j++) {
                snprintf(key + j * 2, 3, "%02X", r->mc_identity[j]);
            }
            snprintf(path, sizeof(path), APP_DATA_PATH("mc-%s-%u.bin"), key, slot);
        } else {
            snprintf(
                path,
                sizeof(path),
                APP_DATA_PATH("chat-%08lX-%u.bin"),
                (unsigned long)r->self,
                slot);
        }
        bool opened = storage_file_open(
            file,
            path,
            save ? FSAM_WRITE : FSAM_READ,
            save ? FSOM_CREATE_ALWAYS : FSOM_OPEN_EXISTING);
        if(save) {
            size_t size = history_pack(r, gen, buf, h->omit);
            bool ok = opened && storage_file_write(file, buf, size) == size &&
                      storage_file_sync(file);
            ok = storage_file_close(file) && ok;
            h->error = !ok;
            if(ok) {
                h->generation = gen;
                r->history_dirty = false;
            }
            break;
        } else if(opened) {
            uint64_t size = storage_file_size(file);
            bool ok = size >= 17 && size <= HistoryMax &&
                      storage_file_read(file, buf, size) == size;
            storage_file_close(file);
            if(!ok) {
                invalid = true;
                continue;
            }
            uint32_t seq = history_word(buf + 8);
            if(!seq || (seq & 1) != slot) {
                invalid = true;
            } else if(seq > h->generation) {
                if(history_unpack(r, buf, size)) {
                    h->generation = seq;
                } else {
                    invalid = true;
                }
            }
        } else {
            if(storage_file_get_error(file) != FSE_NOT_EXIST) {
                h->blocked = true;
            }
            storage_file_close(file);
        }
    }
    if(!save) {
        h->blocked |= invalid && !h->generation;
        h->error = h->blocked;
        // Initialize an empty store once, so card errors surface before the first chat.
        if(!h->blocked && (invalid || !h->generation)) {
            r->history_dirty = true;
        }
    }
    free(buf);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
}
