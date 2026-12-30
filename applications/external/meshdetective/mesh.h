/* MeshCore packet parsing. Plain C, no Flipper code. */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define MESH_TEXT_MAX    180
#define MESH_NAME_MAX    33
#define MESH_CHANNEL_MAX 32 /* channel name with its '#' and the closing NUL */

typedef enum {
    MeshText = 2,
    MeshAdvert = 4,
    MeshGroupText = 5,
} MeshType;

typedef struct {
    char name[MESH_CHANNEL_MAX]; /* UTF-8, "Public" or "#something" */
    uint8_t key[16];
    uint8_t hash; /* sent in clear with every message, to find the key */
} MeshChannel;

typedef struct {
    uint8_t type; /* 0..15, see mesh_type_name */
    uint8_t hops;
    uint32_t id; /* same for every repeat of the same message */
    /* advert only */
    bool has_key; /* false when the advert is too short to be real */
    uint8_t key[6]; /* start of the public key */
    uint8_t node_type; /* 1 companion, 2 repeater, 3 room, 4 sensor */
    /* channel message only: the entry of the list that could read it, or NULL */
    const MeshChannel* channel;
    /* advert: node name. Readable channel message: "sender: text". Otherwise empty. UTF-8. */
    char text[MESH_TEXT_MAX];
} MeshPacket;

/* Channel messages are decrypted when their channel is in the list. */
bool mesh_parse(
    const uint8_t* data,
    size_t len,
    const MeshChannel* channels,
    size_t channel_count,
    MeshPacket* out);

/* MeshCore's default Public channel. */
void mesh_channel_public(MeshChannel* out);
/* A # channel; its key comes from the name, which must match exactly, including upper and
 * lower case. The '#' may be left out. False if the name is empty, too long or has control
 * characters, quotes or commas. */
bool mesh_channel_hashtag(const char* name, MeshChannel* out);
const char* mesh_type_name(uint8_t type);

/* UTF-8 to what the Flipper font can draw: umlauts are spelled out, the rest becomes '?'. */
void mesh_ascii(const char* utf8, char* out, size_t size);
