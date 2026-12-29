#pragma once

// Included by mesh_proto.h after the common protobuf reader.
// meshUtils clamps long names to 24 bytes despite the larger wire buffer.
#define MT_LONG_NAME_BYTES  24
#define MT_SHORT_NAME_BYTES 4

static inline bool owner_name_ok(Slice name, size_t limit) {
    if(!name.p || !name.n || name.n > limit) {
        return false;
    }
    bool visible = false;
    for(size_t i = 0; i < name.n;) {
        uint8_t c = name.p[i++];
        if(c < 32 || c == 127) {
            return false;
        }
        visible |= c != ' ';
        if(c < 128) {
            continue;
        }
        if(c < 0xc2 || c > 0xf4) {
            return false;
        }
        unsigned trailing = c < 0xe0 ? 1 : c < 0xf0 ? 2 : 3;
        if(name.n - i < trailing) {
            return false;
        }
        uint8_t first = name.p[i];
        if((c == 0xe0 && first < 0xa0) || (c == 0xed && first >= 0xa0) ||
           (c == 0xf0 && first < 0x90) || (c == 0xf4 && first >= 0x90)) {
            return false;
        }
        while(trailing--) {
            if((name.p[i++] & 0xc0) != 0x80) {
                return false;
            }
        }
    }
    return visible;
}

static inline void read_owner(Radio* r, Slice user) {
    r->owner_valid = false;
    r->long_name[0] = r->short_name[0] = 0;
    r->licensed = r->has_unmessagable = r->unmessagable = false;
    Slice lng = {0}, sh = {0};
    bool licensed = false, has_flag = false, flag = false, seen_license = false;
    while(user.n) {
        Field f;
        if(!next_field(&user, &f)) {
            return;
        }
        switch(f.key >> 3) {
        case 2:
            if(lng.p || f.key != 18 || !owner_name_ok(f.bytes, sizeof(r->long_name) - 1)) {
                return;
            }
            lng = f.bytes;
            break;
        case 3:
            if(sh.p || f.key != 26 || !owner_name_ok(f.bytes, MT_SHORT_NAME_BYTES)) {
                return;
            }
            sh = f.bytes;
            break;
        case 6:
            if(seen_license || f.key != 48 || f.num > 1) {
                return;
            }
            seen_license = true;
            licensed = f.num;
            break;
        case 9:
            if(has_flag || f.key != 72 || f.num > 1) {
                return;
            }
            has_flag = true;
            flag = f.num;
            break;
        }
    }
    if(!lng.p || !sh.p) {
        return;
    }
    memcpy(r->long_name, lng.p, lng.n);
    r->long_name[lng.n] = 0;
    memcpy(r->short_name, sh.p, sh.n);
    r->short_name[sh.n] = 0;
    r->licensed = licensed;
    r->has_unmessagable = has_flag;
    r->unmessagable = flag;
    r->owner_valid = true;
}

// A local ADMIN_APP packet with a one-byte payload length. No transmit side effects.
static inline size_t
    owner_local_frame(Radio* r, uint8_t out[256], uint32_t id, const uint8_t* admin, size_t n) {
    if(!r->ready || !r->owner_valid || r->mc_identity || !r->self || r->self == BROADCAST || !id ||
       !n || n > 111) {
        return 0;
    }
    const uint8_t prefix[] = {
        0x94, 0xc3, 0, n + 18, 10, n + 16, 21, 0, 0, 0, 0, 34, n + 4, 8, 6, 18, n};
    memcpy(out, prefix, sizeof(prefix));
    memcpy(out + 7, &r->self, 4);
    memcpy(out + sizeof(prefix), admin, n);
    out[17 + n] = 53;
    memcpy(out + 18 + n, &id, 4);
    return 22 + n;
}

static inline size_t write_owner(
    Radio* r,
    uint8_t out[256],
    uint32_t id,
    const char* long_name,
    const char* short_name) {
    if(!long_name || !short_name) {
        return 0;
    }
    Slice lng = {(const uint8_t*)long_name, strlen(long_name)};
    Slice sh = {(const uint8_t*)short_name, strlen(short_name)};
    if(!owner_name_ok(lng, MT_LONG_NAME_BYTES) || !owner_name_ok(sh, MT_SHORT_NAME_BYTES)) {
        return 0;
    }
    // AdminMessage.set_owner (32). The firmware applies both flags even on name-only edits.
    uint8_t admin[11 + MT_LONG_NAME_BYTES + MT_SHORT_NAME_BYTES] = {0x82, 2, 0, 18, lng.n};
    uint8_t* p = admin + 5;
    memcpy(p, lng.p, lng.n);
    p += lng.n;
    *p++ = 26;
    *p++ = sh.n;
    memcpy(p, sh.p, sh.n);
    p += sh.n;
    *p++ = 48;
    *p++ = r->licensed;
    if(r->has_unmessagable) {
        *p++ = 72;
        *p++ = r->unmessagable;
    }
    admin[2] = p - admin - 3;
    return owner_local_frame(r, out, id, admin, p - admin);
}

static inline size_t reset_config(Radio* r, uint8_t out[256], uint32_t id) {
    // Only AdminMessage.factory_reset_config (99), never factory_reset_device.
    const uint8_t admin[] = {0x98, 0x06, 1};
    return owner_local_frame(r, out, id, admin, sizeof(admin));
}
