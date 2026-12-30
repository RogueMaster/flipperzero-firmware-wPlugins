#include "mesh.h"
#include "crypto.h"

#include <string.h>

/* The published key of MeshCore's default Public channel. */
static const uint8_t public_key[16] =
    {0x8b, 0x33, 0x87, 0xe9, 0xc5, 0xcd, 0xea, 0x6a, 0xc9, 0xe5, 0xed, 0xba, 0xa1, 0x15, 0xcd, 0x72};

const char* mesh_type_name(uint8_t type) {
    static const char* const names[] = {
        "Request",
        "Response",
        "Direct msg",
        "Ack",
        "Advert",
        "Channel",
        "Channel data",
        "Anon req",
        "Path",
        "Trace",
        "Multipart",
        "Control"};
    return type < sizeof(names) / sizeof(names[0]) ? names[type] : "Other";
}

static void channel_hash(MeshChannel* channel) {
    uint8_t h[32];
    sha256(channel->key, sizeof(channel->key), h);
    channel->hash = h[0];
}

void mesh_channel_public(MeshChannel* out) {
    memset(out, 0, sizeof(*out));
    strcpy(out->name, "Public");
    memcpy(out->key, public_key, sizeof(out->key));
    channel_hash(out);
}

bool mesh_channel_hashtag(const char* name, MeshChannel* out) {
    memset(out, 0, sizeof(*out));
    if(*name == '#') name++;
    size_t len = strlen(name);
    if(!len || len + 2 > sizeof(out->name)) return false;
    for(size_t i = 0; i < len; i++) {
        uint8_t c = (uint8_t)name[i];
        if(c < 0x20 || c == 0x7F || c == '"' || c == ',') return false;
    }
    out->name[0] = '#';
    memcpy(out->name + 1, name, len);
    uint8_t h[32]; /* the key is the first half of the hash of the name with its '#' */
    sha256((const uint8_t*)out->name, len + 1, h);
    memcpy(out->key, h, sizeof(out->key));
    channel_hash(out);
    return true;
}

/* Copy text of unknown origin: stop at NUL, blank out control characters. */
static void copy_text(char* out, size_t size, const uint8_t* in, size_t len) {
    size_t n = 0;
    while(n < len && n + 1 < size && in[n]) {
        out[n] = in[n] < 0x20 || in[n] == 0x7F ? ' ' : (char)in[n];
        n++;
    }
    out[n] = 0;
}

static void parse_advert(const uint8_t* p, size_t len, MeshPacket* out) {
    /* public key 32, timestamp 4, signature 64, flags, optional fields, name */
    if(len < 101) return;
    out->has_key = true;
    memcpy(out->key, p, sizeof(out->key));
    uint8_t flags = p[100];
    out->node_type = flags & 15;
    size_t i = 101 + (flags & 0x10 ? 8 : 0) + (flags & 0x20 ? 2 : 0) + (flags & 0x40 ? 2 : 0);
    if((flags & 0x80) && i < len) copy_text(out->text, MESH_NAME_MAX, p + i, len - i);
}

static void parse_channel(
    const uint8_t* p,
    size_t len,
    const MeshChannel* channels,
    size_t channel_count,
    MeshPacket* out) {
    /* channel hash 1, MAC 2, AES blocks: timestamp 4, flags 1, text */
    uint8_t h[32], plain[176];
    if(len < 3 + 16 || (len - 3) % 16 || len - 3 > sizeof(plain)) return;
    for(size_t i = 0; i < channel_count; i++) {
        const MeshChannel* channel = &channels[i];
        if(p[0] != channel->hash) continue; /* two channels can share a hash: try them all */
        hmac_sha256(channel->key, sizeof(channel->key), p + 3, len - 3, h);
        if(memcmp(p + 1, h, 2)) continue;
        memcpy(plain, p + 3, len - 3);
        aes128_decrypt(channel->key, plain, len - 3);
        if(plain[4] >> 2) continue; /* not plain text */
        out->channel = channel;
        copy_text(out->text, sizeof(out->text), plain + 5, len - 3 - 5);
        return;
    }
}

bool mesh_parse(
    const uint8_t* data,
    size_t len,
    const MeshChannel* channels,
    size_t channel_count,
    MeshPacket* out) {
    memset(out, 0, sizeof(*out));
    if(len < 2 || data[0] >> 6) return false; /* only payload version 1 is defined */
    uint8_t route = data[0] & 3;
    size_t i = 1 + (route == 0 || route == 3 ? 4 : 0); /* transport codes */
    if(i >= len) return false;
    size_t path = (size_t)((data[i] >> 6) + 1) * (data[i] & 63);
    out->type = (data[0] >> 2) & 15;
    out->hops = data[i] & 63;
    if(++i + path > len) return false;
    const uint8_t* p = data + i + path;
    len -= i + path;

    out->id = 2166136261u ^ out->type;
    for(size_t k = 0; k < len; k++)
        out->id = (out->id ^ p[k]) * 16777619u;

    if(out->type == MeshAdvert) parse_advert(p, len, out);
    if(out->type == MeshGroupText) parse_channel(p, len, channels, channel_count, out);
    return true;
}

void mesh_ascii(const char* utf8, char* out, size_t size) {
    static const struct {
        uint16_t code;
        const char* text;
    } map[] = {{0xE4, "ae"},   {0xF6, "oe"},   {0xFC, "ue"},   {0xC4, "Ae"},   {0xD6, "Oe"},
               {0xDC, "Ue"},   {0xDF, "ss"},   {0xE0, "a"},    {0xE1, "a"},    {0xE8, "e"},
               {0xE9, "e"},    {0xB0, "deg"},  {0x2013, "-"},  {0x2014, "-"},  {0x2018, "'"},
               {0x2019, "'"},  {0x201C, "\""}, {0x201D, "\""}, {0x201E, "\""}, {0x2026, "..."},
               {0x20AC, "EUR"}};
    const uint8_t* s = (const uint8_t*)utf8;
    size_t n = 0;
    while(*s && n + 1 < size) {
        uint32_t code = *s++;
        if(code < 0x80) {
            out[n++] = (char)code;
            continue;
        }
        code &= code >= 0xF0 ? 7 : code >= 0xE0 ? 15 : 31;
        while((*s & 0xC0) == 0x80)
            code = code << 6 | (*s++ & 63);
        if(code == 0x200D || (code >= 0xFE00 && code <= 0xFE0F)) continue; /* emoji joiners */
        const char* text = "?";
        for(size_t i = 0; i < sizeof(map) / sizeof(map[0]); i++)
            if(map[i].code == code) text = map[i].text;
        while(*text && n + 1 < size)
            out[n++] = *text++;
    }
    out[n] = 0;
}
