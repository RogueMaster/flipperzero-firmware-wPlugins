#include "validation.h"
#include <string.h>

static unsigned le16(const uint8_t* p) { return p[0] | (unsigned)p[1] << 8; }
static unsigned be16(const uint8_t* p) { return (unsigned)p[0] << 8 | p[1]; }
static bool nonzero(const uint8_t* p, size_t n) {
    uint8_t b = 0;
    for(size_t i = 0; i < n; ++i)
        b |= p[i];
    return b != 0;
}
/* Exactly one requested IE, with the entire enclosing chain checked first. */
static const uint8_t* element(const uint8_t* p, size_t n, unsigned id, size_t* size) {
    const uint8_t* found = NULL;
    while(n) {
        if(n < 2 || p[1] > n - 2)
            return NULL;
        if(p[0] == id) {
            if(found)
                return NULL;
            found = p + 2;
            *size = p[1];
        }
        size_t used = 2u + p[1];
        p += used;
        n -= used;
    }
    return found;
}
static bool suite(const uint8_t* p) {
    return p[0] == 0 && p[1] == 15 && p[2] == 172 && (p[3] == 2 || p[3] == 4 || p[3] == 8);
}
static bool psk_profile(const uint8_t* data, size_t size, FwSecurityProfile* profile) {
    size_t n = 0;
    const uint8_t* p = element(data, size, 48, &n);
    static const uint8_t psk[] = {0, 15, 172, 2};
    if(!p || n < 18 || le16(p) != 1 || !suite(p + 2) || le16(p + 6) != 1 || !suite(p + 8) ||
       le16(p + 12) != 1 || memcmp(p + 14, psk, 4))
        return false;
    profile->group = p[5];
    profile->pairwise = p[11];
    profile->akm = 2;
    if(profile->descriptor_version != (profile->pairwise == 2 ? 1 : 2) ||
       (profile->pairwise == 2 && profile->group != 2) ||
       (profile->pairwise == 4 && profile->group == 8))
        return false;
    if(n == 18)
        return true;
    if(n < 20)
        return false;
    unsigned caps = le16(p + 18);
    if((caps & 0xc0) == 0x40)
        return false;
    profile->pmf = (uint8_t)((caps >> 6) & 3);
    if(n == 20)
        return true;
    if(n < 22)
        return false;
    unsigned pmkids = le16(p + 20);
    if(pmkids > (n - 22) / 16)
        return false;
    size_t end = 22 + pmkids * 16;
    if(end == n)
        return true;
    if(n - end != 4)
        return false;
    memcpy(profile->management, p + end, 4);
    profile->management_present = true;
    return true;
}
void fw_validation_init(FwValidation* v, const uint8_t bssid[6]) {
    memset(v, 0, sizeof(*v));
    memcpy(v->bssid, bssid, 6);
}
void fw_validation_packet(FwValidation* v, const uint8_t* p, size_t n, uint64_t time_us,
                          uint32_t record, unsigned attempt) {
    if(n < 24 || !attempt || attempt > 3)
        return;
    unsigned fc = le16(p), kind = (fc >> 2) & 3, subtype = (fc >> 4) & 15;
    unsigned direction = (fc >> 8) & 3;
    if((fc & 0x4403) || (p[22] & 15))
        return;
    if(kind == 0) {
        if(direction || memcmp(p + 16, v->bssid, 6))
            return;
        size_t offset;
        if(subtype == 8 || subtype == 5) {
            if(memcmp(p + 10, p + 16, 6))
                return;
            offset = 36;
        } else if(subtype == 0 || subtype == 2) {
            if(memcmp(p + 4, p + 16, 6))
                return;
            offset = subtype == 0 ? 28 : 34;
        } else
            return;
        if(n < offset)
            return;
        size_t size = 0;
        const uint8_t* name = element(p + offset, n - offset, 0, &size);
        if(!name || !size || size > 32 || !nonzero(name, size))
            return;
        if(v->ssid_size && (size != v->ssid_size || memcmp(name, v->ssid, size)))
            v->ambiguous_ssid = true;
        else {
            memcpy(v->ssid, name, size);
            v->ssid_size = (uint8_t)size;
        }
        return;
    }
    if(kind != 2 || (subtype & 4) || (direction != 1 && direction != 2))
        return;
    const uint8_t* ap = p + (direction == 1 ? 4 : 10);
    const uint8_t* client = p + (direction == 1 ? 10 : 4);
    if(memcmp(ap, v->bssid, 6) || !memcmp(ap, client, 6) || (client[0] & 1) || !nonzero(client, 6))
        return;
    size_t header = 24;
    if(subtype & 8) {
        if(n < 26 || (p[24] & 0x80))
            return;
        header += 2 + ((fc & 0x8000) ? 4 : 0);
    }
    static const uint8_t llc[] = {170, 170, 3, 0, 0, 0, 136, 142};
    if(n < header + 8 + 99 || memcmp(p + header, llc, 8))
        return;
    const uint8_t* e = p + header + 8;
    size_t body = be16(e + 2);
    if(e[0] < 1 || e[0] > 3 || e[1] != 3 || e[4] != 2 || body < 95 || body > n - header - 12 ||
       be16(e + 97) != body - 95)
        return;
    unsigned info = be16(e + 5);
    unsigned version = info & 7, key_length = be16(e + 7);
    if((version != 1 && version != 2) || !(info & 8) || (info & 0xec30) ||
       (key_length && key_length != (version == 1 ? 32u : 16u)))
        return;
    bool ack = (info & 0x80) != 0, mic = (info & 0x100) != 0, secure = (info & 0x200) != 0;
    unsigned msg = ack && !mic && !secure   ? 1
                   : !ack && mic && !secure ? 2
                   : ack && mic && secure   ? 3
                                            : 0;
    if(!msg || ack != (direction == 2) || !nonzero(e + 17, 32) || (mic && !nonzero(e + 81, 16)))
        return;
    FwSecurityProfile profile = {.descriptor_type = e[4], .descriptor_version = (uint8_t)version};
    if(msg == 2 && ((info & 0x1040) || body + 4 > 256 || !psk_profile(e + 99, body - 95, &profile)))
        return;
    if(v->count == FW_VALIDATION_KEYS) {
        v->overflow = true;
        return;
    }
    FwKey* key = &v->keys[v->count++];
    key->profile = profile;
    key->time_us = time_us;
    key->record = record;
    key->attempt = (uint8_t)attempt;
    key->message = (uint8_t)msg;
    memcpy(key->client, client, 6);
    memcpy(key->nonce, e + 17, 32);
    for(unsigned i = 9; i < 17; ++i)
        key->replay = (key->replay << 8) | e[i];
}
FwValidationResult fw_validation_find_for(const FwValidation* v, const uint8_t client[6],
                                          uint8_t descriptor, uint8_t version) {
    FwValidationResult result = {0};
    result.state = v->overflow         ? FwValidationKeyLimit
                   : v->ambiguous_ssid ? FwValidationAmbiguousSsid
                   : !v->ssid_size     ? FwValidationMissingSsid
                                       : FwValidationNoPair;
    if(result.state != FwValidationNoPair)
        return result;
    for(unsigned i = 0; i < v->count; ++i) {
        const FwKey* m2 = &v->keys[i];
        if(m2->message != 2 || memcmp(m2->client, client, 6) ||
           (descriptor && m2->profile.descriptor_type != descriptor) ||
           (version && m2->profile.descriptor_version != version))
            continue;
        bool conflicting_profile = false;
        for(unsigned j = 0; j < v->count; ++j) {
            const FwKey* k = &v->keys[j];
            uint64_t delta =
                k->time_us > m2->time_us ? k->time_us - m2->time_us : m2->time_us - k->time_us;
            if(k->message == 2 && k->attempt == m2->attempt && k->replay == m2->replay &&
               !memcmp(k->client, m2->client, 6) && delta <= 5000000 &&
               k->profile.descriptor_type == m2->profile.descriptor_type &&
               k->profile.descriptor_version == m2->profile.descriptor_version &&
               memcmp(&k->profile, &m2->profile, sizeof(k->profile)))
                conflicting_profile = true;
        }
        if(conflicting_profile) {
            result.state = FwValidationAmbiguousProfile;
            continue;
        }
        const FwKey* peer = NULL;
        bool ambiguous = false;
        for(unsigned j = 0; j < v->count; ++j) {
            const FwKey* k = &v->keys[j];
            if(k->attempt != m2->attempt || memcmp(k->client, m2->client, 6) ||
               k->profile.descriptor_type != m2->profile.descriptor_type ||
               k->profile.descriptor_version != m2->profile.descriptor_version)
                continue;
            bool match =
                (k->message == 1 && k->replay == m2->replay && k->time_us <= m2->time_us &&
                 m2->time_us - k->time_us <= 5000000) ||
                (k->message == 3 && m2->replay != UINT64_MAX && k->replay == m2->replay + 1 &&
                 k->time_us >= m2->time_us && k->time_us - m2->time_us <= 5000000);
            if(!match)
                continue;
            if(peer && memcmp(peer->nonce, k->nonce, 32))
                ambiguous = true;
            if(!peer || k->message == 3 || (peer->message == 1 && k->time_us >= peer->time_us))
                peer = k;
        }
        if(ambiguous) {
            result.state = FwValidationAmbiguousNonce;
            continue;
        }
        if(!peer)
            continue;
        result.state = FwValidationPair;
        result.profile = m2->profile;
        result.m2_record = m2->record;
        result.peer_record = peer->record;
        result.peer_message = peer->message;
        result.attempt = m2->attempt;
        return result;
    }
    return result;
}
FwValidationResult fw_validation_find(const FwValidation* v, const uint8_t client[6]) {
    return fw_validation_find_for(v, client, 0, 0);
}
const char* fw_cipher_name(uint8_t suite) {
    switch(suite) {
    case 2:
        return "TKIP";
    case 4:
        return "CCMP-128";
    case 8:
        return "GCMP-128";
    default:
        return "unknown";
    }
}
const char* fw_validation_name(FwValidationState state) {
    switch(state) {
    case FwValidationMissingSsid:
        return "missing_ssid";
    case FwValidationAmbiguousSsid:
        return "ambiguous_ssid";
    case FwValidationKeyLimit:
        return "key_limit";
    case FwValidationNoPair:
        return "no_usable_pair";
    case FwValidationAmbiguousNonce:
        return "ambiguous_anonce";
    case FwValidationAmbiguousProfile:
        return "ambiguous_security_profile";
    case FwValidationPair:
        return "structural_only";
    default:
        return "unvalidated";
    }
}
