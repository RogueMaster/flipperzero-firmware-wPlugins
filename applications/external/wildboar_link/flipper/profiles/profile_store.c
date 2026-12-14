#include "profile_store.h"

static bool valid_fields(const ServerProfile* p) {
    if(!wblp_diag_valid_endpoint(p->endpoint, sizeof(p->endpoint)) ||
       (p->host_length && !wblp_diag_valid_name(p->host, p->host_length)))
        return false;
    if(p->kind != WBLP_DIAG_TCP && p->kind != WBLP_DIAG_HTTP && p->kind != WBLP_DIAG_HTTPS)
        return false;
    if(p->kind == WBLP_DIAG_HTTPS && !p->host_length) return false;
    if(p->status < WBLP_DIAG_OK || p->status == WBLP_DIAG_NO_ADDRESS ||
       p->status > (p->kind == WBLP_DIAG_HTTPS ? WBLP_DIAG_CLOCK : WBLP_DIAG_UNREACHABLE))
        return false;
    if(p->status == WBLP_DIAG_OK && p->kind != WBLP_DIAG_TCP)
        return p->http_status >= 101 && p->http_status <= 599;
    return p->http_status == 0;
}

bool profile_valid(const ServerProfile* p) {
    return valid_fields(p);
}

static uint8_t fold(uint8_t c) {
    return c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c;
}

bool profile_same(const ServerProfile* a, const ServerProfile* b) {
    if(a->kind != b->kind || wblp_u16(a->endpoint + 4) != wblp_u16(b->endpoint + 4) ||
       a->host_length != b->host_length)
        return false;
    if(!a->host_length) return !memcmp(a->endpoint, b->endpoint, 4);
    for(uint8_t i = 0; i < a->host_length; ++i)
        if(fold(a->host[i]) != fold(b->host[i])) return false;
    return true;
}

bool profile_put(ProfileStore* store, const ServerProfile* profile, uint8_t* index) {
    if(store->count > ProfileLimit || !profile_valid(profile)) return false;
    for(uint8_t i = 0; i < store->count; ++i) {
        if(profile_same(&store->entries[i], profile)) {
            store->entries[i] = *profile;
            *index = i;
            return true;
        }
    }
    if(store->count == ProfileLimit) return false;
    *index = store->count;
    store->entries[store->count++] = *profile;
    return true;
}

bool profile_remove(ProfileStore* store, uint8_t index) {
    if(store->count > ProfileLimit || index >= store->count) return false;
    --store->count;
    memmove(
        store->entries + index,
        store->entries + index + 1,
        (store->count - index) * sizeof(store->entries[0]));
    return true;
}

static void encode_record(uint8_t* out, const ServerProfile* p) {
    memset(out, 0, ProfileRecord);
    memcpy(out, p->endpoint, 6);
    out[6] = p->host_length;
    memcpy(out + 7, p->host, p->host_length);
    out[70] = p->kind;
    out[71] = p->status;
    out[72] = p->elapsed_ms;
    out[73] = p->elapsed_ms >> 8;
    out[74] = p->http_status;
    out[75] = p->http_status >> 8;
    wblp_put32(out + 76, p->checked_at);
}

static bool decode_record(ServerProfile* p, const uint8_t* file) {
    if(file[6] > WBLP_DIAG_NAME_MAX) return false;
    memset(p, 0, sizeof(*p));
    memcpy(p->endpoint, file, 6);
    p->host_length = file[6];
    memcpy(p->host, file + 7, p->host_length);
    p->kind = file[70];
    p->status = file[71];
    p->elapsed_ms = wblp_u16(file + 72);
    p->http_status = wblp_u16(file + 74);
    p->checked_at = wblp_u32(file + 76);
    return profile_valid(p);
}

size_t profile_encode(const ProfileStore* store, uint8_t out[ProfileFileMax]) {
    if(store->count > ProfileLimit) return 0;
    memcpy(out, "WBSP", 4);
    out[4] = ProfileVersion;
    out[5] = store->count;
    wblp_put32(out + 6, store->generation);
    for(uint8_t i = 0; i < store->count; ++i) {
        if(!profile_valid(&store->entries[i])) return 0;
        encode_record(out + ProfileHeader + i * ProfileRecord, &store->entries[i]);
    }
    const size_t end = ProfileHeader + store->count * ProfileRecord;
    const uint16_t crc = wblp_crc(out, end);
    out[end] = crc;
    out[end + 1] = crc >> 8;
    return end + 2;
}

bool profile_decode(ProfileStore* store, const uint8_t* file, size_t size) {
    if(size < ProfileHeader + 2 || memcmp(file, "WBSP", 4) || file[4] != ProfileVersion ||
       file[5] > ProfileLimit || size != (size_t)ProfileHeader + file[5] * ProfileRecord + 2 ||
       wblp_crc(file, size - 2) != wblp_u16(file + size - 2))
        return false;
    const uint8_t count = file[5];
    ServerProfile entry;
    for(uint8_t i = 0; i < count; ++i) {
        if(!decode_record(&entry, file + ProfileHeader + i * ProfileRecord)) return false;
    }
    memset(store, 0, sizeof(*store));
    store->generation = wblp_u32(file + 6);
    store->count = count;
    for(uint8_t i = 0; i < count; ++i)
        decode_record(&store->entries[i], file + ProfileHeader + i * ProfileRecord);
    return true;
}

bool profile_newer(uint32_t newer, uint32_t older) {
    const uint32_t difference = newer - older;
    return difference && difference < UINT32_C(0x80000000);
}
