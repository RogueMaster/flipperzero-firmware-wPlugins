// SPDX-License-Identifier: GPL-3.0-only
#include "mt_link.h"

#include <string.h>

// ---- protobuf

bool mt_pb_read_varint(MtPbReader* r, uint64_t* value) {
    uint64_t v = 0;
    for(uint8_t shift = 0; shift < 64; shift += 7) {
        if(r->p >= r->end) return false;
        uint8_t b = *r->p++;
        v |= (uint64_t)(b & 0x7F) << shift;
        if(!(b & 0x80)) {
            *value = v;
            return true;
        }
    }
    return false;
}

bool mt_pb_read_field(
    MtPbReader* r,
    uint32_t* number,
    uint8_t* wire,
    uint64_t* value,
    MtPbReader* bytes) {
    uint64_t key;
    if(!mt_pb_read_varint(r, &key)) return false;
    *number = (uint32_t)(key >> 3);
    *wire = key & 7;
    *value = 0;
    bytes->p = bytes->end = r->p;
    size_t skip;
    switch(*wire) {
    case 0:
        return mt_pb_read_varint(r, value);
    case 1:
        skip = 8;
        break;
    case 5:
        skip = 4;
        break;
    case 2: {
        uint64_t len;
        if(!mt_pb_read_varint(r, &len) || len > (size_t)(r->end - r->p)) return false;
        bytes->p = r->p;
        bytes->end = r->p + len;
        skip = (size_t)len;
        break;
    }
    default:
        return false; // groups: not in these messages
    }
    if(skip > (size_t)(r->end - r->p)) return false;
    r->p += skip;
    return true;
}

static size_t mt_pb_put_varint(uint8_t* out, uint32_t v) {
    size_t n = 0;
    while(v >= 0x80) {
        out[n++] = (uint8_t)(v | 0x80);
        v >>= 7;
    }
    out[n++] = (uint8_t)v;
    return n;
}

size_t mt_pb_put_key(uint8_t* out, uint32_t number, uint8_t wire, uint32_t length) {
    size_t n = mt_pb_put_varint(out, (number << 3) | wire);
    if(wire == 2) n += mt_pb_put_varint(out + n, length);
    return n;
}

// ---- base64url

static int mt_base64_value(char c) {
    if(c >= 'A' && c <= 'Z') return c - 'A';
    if(c >= 'a' && c <= 'z') return c - 'a' + 26;
    if(c >= '0' && c <= '9') return c - '0' + 52;
    if(c == '-' || c == '+') return 62;
    if(c == '_' || c == '/') return 63;
    return -1;
}

// base64url or plain base64, padded or not. Returns the length, or -1 when it is not
// base64 or does not fit.
static int mt_base64_decode(const char* text, size_t text_len, uint8_t* out, size_t out_size) {
    uint32_t bits = 0;
    uint8_t count = 0;
    size_t len = 0;
    size_t i = 0;
    for(; i < text_len && text[i] != '='; i++) {
        int v = mt_base64_value(text[i]);
        if(v < 0) return -1;
        bits = (bits << 6) | (uint32_t)v;
        if(++count == 4) {
            if(len + 3 > out_size) return -1;
            out[len++] = (uint8_t)(bits >> 16);
            out[len++] = (uint8_t)(bits >> 8);
            out[len++] = (uint8_t)bits;
            bits = 0;
            count = 0;
        }
    }
    for(; i < text_len; i++) {
        if(text[i] != '=') return -1;
    }
    if(count == 1) return -1;
    if(count == 2) {
        if(len + 1 > out_size) return -1;
        out[len++] = (uint8_t)(bits >> 4);
    } else if(count == 3) {
        if(len + 2 > out_size) return -1;
        out[len++] = (uint8_t)(bits >> 10);
        out[len++] = (uint8_t)(bits >> 2);
    }
    return (int)len;
}

// ---- the link

static char mt_lower(char c) {
    return (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c;
}

// Whether text[0..len) is `want` (lower case), whatever its own case.
static bool mt_is(const char* text, size_t len, const char* want) {
    if(strlen(want) != len) return false;
    for(size_t i = 0; i < len; i++) {
        if(mt_lower(text[i]) != want[i]) return false;
    }
    return true;
}

// Whether needle (lower case) is in text[0..len), whatever its case.
static bool mt_has(const char* text, size_t len, const char* needle) {
    size_t n = strlen(needle);
    for(size_t i = 0; i + n <= len; i++) {
        if(mt_is(text + i, n, needle)) return true;
    }
    return false;
}

static char mt_link_letter(MtLinkKind kind) {
    return kind == MtLinkContact ? 'v' : 'e';
}

// A link given as a prefix (an NDEF record's "https://", or "") and the rest of it.
static MtLinkResult mt_link_parse(
    const char* prefix,
    const char* rest,
    size_t rest_len,
    MtLinkKind kind,
    uint8_t* raw,
    size_t raw_size,
    size_t* raw_len,
    bool* add) {
    // What the phone apps take: https://meshtastic.org/v/ (or www.), and the apps' own
    // scheme; the data is the fragment, and a query (?add=true) may sit before it.
    static const char* const places[] = {
        "https://meshtastic.org/",
        "https://www.meshtastic.org/",
        "meshtastic://meshtastic.org/",
        "meshtastic:///",
        "meshtastic://",
    };
    while(rest_len && (*rest == ' ' || *rest == '<') && !prefix[0]) {
        rest++;
        rest_len--;
    }
    const char* hash = memchr(rest, '#', rest_len);
    size_t before = hash ? (size_t)(hash - rest) : rest_len;

    // Everything before the '#', in one piece: it is short in any link of ours.
    char head[80];
    size_t prefix_len = strlen(prefix);
    if(prefix_len + before >= sizeof(head)) return MtLinkOther;
    memcpy(head, prefix, prefix_len);
    memcpy(head + prefix_len, rest, before);
    size_t head_len = prefix_len + before;

    size_t place = head_len;
    const char* query = memchr(head, '?', head_len);
    if(query) place = (size_t)(query - head);
    if(place && head[place - 1] == '/') place--;

    bool ours = false;
    for(size_t i = 0; i < sizeof(places) / sizeof(places[0]); i++) {
        size_t n = strlen(places[i]);
        if(place == n + 1 && mt_is(head, n, places[i]) &&
           mt_lower(head[n]) == mt_link_letter(kind)) {
            ours = true;
        }
    }
    if(!ours) return MtLinkOther;
    if(add) *add = query && mt_has(query, head_len - place, "add=true");
    if(!hash) return MtLinkBad;

    const char* payload = hash + 1;
    size_t len = rest_len - before - 1;
    while(len && (payload[len - 1] == ' ' || payload[len - 1] == '>' || payload[len - 1] == '\n' ||
                  payload[len - 1] == '\r')) {
        len--;
    }
    if(!len) return MtLinkBad;
    int decoded = mt_base64_decode(payload, len, raw, raw_size);
    if(decoded <= 0) return MtLinkBad;
    *raw_len = (size_t)decoded;
    return MtLinkOk;
}

MtLinkResult mt_link_from_url(
    const char* url,
    MtLinkKind kind,
    uint8_t* raw,
    size_t raw_size,
    size_t* raw_len,
    bool* add) {
    return mt_link_parse("", url, strlen(url), kind, raw, raw_size, raw_len, add);
}

// ---- the tag

// NFC Forum URI record: what the first byte of the payload stands for.
static const char* mt_ndef_uri_prefix(uint8_t code) {
    static const char* const prefixes[] = {
        "", "http://www.", "https://www.", "http://", "https://", "tel:", "mailto:"};
    return code < sizeof(prefixes) / sizeof(prefixes[0]) ? prefixes[code] : "";
}

// One NDEF message: its URI records, until one is a link of this kind.
static MtLinkResult mt_link_from_ndef(
    const uint8_t* p,
    size_t size,
    MtLinkKind kind,
    uint8_t* raw,
    size_t raw_size,
    size_t* raw_len,
    bool* add) {
    MtLinkResult result = MtLinkNone;
    const uint8_t* end = p + size;

    while(end - p >= 3) {
        uint8_t flags = *p++;
        uint8_t type_len = *p++;
        uint32_t payload_len;
        if(flags & 0x10) { // short record
            payload_len = *p++;
        } else {
            if(end - p < 4) break;
            payload_len = ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) |
                          p[3];
            p += 4;
        }
        uint8_t id_len = 0;
        if(flags & 0x08) {
            if(p >= end) break;
            id_len = *p++;
        }
        if((size_t)(end - p) < (size_t)type_len + id_len ||
           (size_t)(end - p) - type_len - id_len < payload_len) {
            break;
        }
        const uint8_t* type = p;
        const uint8_t* payload = p + type_len + id_len;
        p = payload + payload_len;

        // Well-known type "U", in one piece (a chunked link is not a thing tags have).
        if((flags & 0x07) == 0x01 && !(flags & 0x20) && type_len == 1 && type[0] == 'U' &&
           payload_len >= 1) {
            MtLinkResult r = mt_link_parse(
                mt_ndef_uri_prefix(payload[0]),
                (const char*)payload + 1,
                payload_len - 1,
                kind,
                raw,
                raw_size,
                raw_len,
                add);
            if(r == MtLinkOk) return r;
            // The most telling failure wins: bad data of our kind over some other link.
            if(result != MtLinkBad) result = r;
        }
        if(flags & 0x40) break; // message end
    }
    return result;
}

MtLinkResult mt_link_from_tag(
    const uint8_t* data,
    size_t size,
    MtLinkKind kind,
    uint8_t* raw,
    size_t raw_size,
    size_t* raw_len,
    bool* add) {
    // Type 2 tag TLVs: 0x00 padding, 0x03 an NDEF message, 0xFE the end; others are skipped.
    MtLinkResult result = MtLinkNone;
    size_t i = 0;
    while(i < size) {
        uint8_t tag = data[i++];
        if(tag == 0x00) continue;
        if(tag == 0xFE || i >= size) break;
        size_t len = data[i++];
        if(len == 0xFF) {
            if(size - i < 2) break;
            len = ((size_t)data[i] << 8) | data[i + 1];
            i += 2;
        }
        if(len > size - i) len = size - i; // a tag read in part: what there is of it
        if(tag == 0x03) {
            MtLinkResult r = mt_link_from_ndef(data + i, len, kind, raw, raw_size, raw_len, add);
            if(r == MtLinkOk) return r;
            if(r != MtLinkNone && result != MtLinkBad) result = r;
        }
        i += len;
    }
    return result;
}

// ---- making one

size_t mt_link_make(
    MtLinkKind kind,
    bool add,
    const uint8_t* raw,
    size_t raw_len,
    char* url,
    size_t url_size) {
    static const char alphabet[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
    static const char site[] = "https://meshtastic.org/";
    static const char query[] = "?add=true";
    size_t n = sizeof(site) - 1;
    size_t need = n + 2 + (add ? sizeof(query) - 1 : 0) + 1 + (raw_len * 4 + 2) / 3 + 1;
    if(!raw_len || need > url_size) return 0;
    memcpy(url, site, n);
    url[n++] = mt_link_letter(kind);
    url[n++] = '/';
    if(add) {
        memcpy(url + n, query, sizeof(query) - 1);
        n += sizeof(query) - 1;
    }
    url[n++] = '#';
    for(size_t i = 0; i < raw_len; i += 3) {
        size_t left = raw_len - i;
        uint32_t bits = (uint32_t)raw[i] << 16;
        if(left > 1) bits |= (uint32_t)raw[i + 1] << 8;
        if(left > 2) bits |= raw[i + 2];
        url[n++] = alphabet[(bits >> 18) & 63];
        url[n++] = alphabet[(bits >> 12) & 63];
        if(left > 1) url[n++] = alphabet[(bits >> 6) & 63];
        if(left > 2) url[n++] = alphabet[bits & 63];
    }
    url[n] = '\0';
    return n;
}

size_t mt_link_tag_data(const char* url, uint8_t* data, size_t size) {
    static const char https[] = "https://";
    bool is_https = strncmp(url, https, sizeof(https) - 1) == 0;
    const char* rest = is_https ? url + sizeof(https) - 1 : url;
    size_t payload = 1 + strlen(rest); // the prefix code, then the rest of the link
    bool short_record = payload < 256;
    size_t message = (short_record ? 4 : 7) + payload;
    size_t total = 1 + (message < 255 ? 1 : 3) + message + 1;
    if(total > size || message > 0xFFFF) return 0;

    size_t n = 0;
    data[n++] = 0x03; // NDEF message TLV
    if(message < 255) {
        data[n++] = (uint8_t)message;
    } else {
        data[n++] = 0xFF;
        data[n++] = (uint8_t)(message >> 8);
        data[n++] = (uint8_t)message;
    }
    data[n++] = short_record ? 0xD1 : 0xC1; // first and last record, well-known type
    data[n++] = 1;
    if(short_record) {
        data[n++] = (uint8_t)payload;
    } else {
        data[n++] = 0;
        data[n++] = 0;
        data[n++] = (uint8_t)(payload >> 8);
        data[n++] = (uint8_t)payload;
    }
    data[n++] = 'U';
    data[n++] = is_https ? 0x04 : 0x00; // "https://", or the link as it is
    memcpy(data + n, rest, payload - 1);
    n += payload - 1;
    data[n++] = 0xFE; // terminator TLV
    return n;
}

size_t mt_link_tag_uri(const uint8_t* data, size_t size, char* url, size_t url_size) {
    size_t i = 0;
    while(i < size) {
        uint8_t tag = data[i++];
        if(tag == 0x00) continue;
        if(tag == 0xFE || i >= size) break;
        size_t len = data[i++];
        if(len == 0xFF) {
            if(size - i < 2) break;
            len = ((size_t)data[i] << 8) | data[i + 1];
            i += 2;
        }
        if(len > size - i) len = size - i;
        if(tag == 0x03) {
            const uint8_t* p = data + i;
            const uint8_t* end = p + len;
            while(end - p >= 3) {
                uint8_t flags = *p++;
                uint8_t type_len = *p++;
                uint32_t payload_len;
                if(flags & 0x10) {
                    payload_len = *p++;
                } else {
                    if(end - p < 4) return 0;
                    payload_len = ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
                                  ((uint32_t)p[2] << 8) | p[3];
                    p += 4;
                }
                uint8_t id_len = 0;
                if(flags & 0x08) {
                    if(p >= end) return 0;
                    id_len = *p++;
                }
                if((size_t)(end - p) < (size_t)type_len + id_len ||
                   (size_t)(end - p) - type_len - id_len < payload_len) {
                    return 0;
                }
                const uint8_t* type = p;
                const uint8_t* payload = p + type_len + id_len;
                p = payload + payload_len;
                if((flags & 0x07) == 0x01 && !(flags & 0x20) && type_len == 1 && type[0] == 'U' &&
                   payload_len >= 1) {
                    const char* prefix = mt_ndef_uri_prefix(payload[0]);
                    size_t prefix_len = strlen(prefix);
                    if(prefix_len + payload_len - 1 >= url_size) return 0;
                    memcpy(url, prefix, prefix_len);
                    memcpy(url + prefix_len, payload + 1, payload_len - 1);
                    url[prefix_len + payload_len - 1] = '\0';
                    return prefix_len + payload_len - 1;
                }
                if(flags & 0x40) break;
            }
        }
        i += len;
    }
    return 0;
}
