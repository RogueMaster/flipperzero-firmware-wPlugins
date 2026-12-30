/* State shared by the receive loop and the screens. */
#pragma once

#include "chat.h"
#include "mesh.h"

#include <furi.h>

#define PACKETS_MAX  32
#define NODES_MAX    40
#define CHANNELS_MAX 16 /* including Public */

typedef enum {
    PagePackets,
    PageNodes,
    PageChat,
    PageChannels,
    PageRadio,
    PageCount
} Page;

typedef struct {
    uint8_t hour, minute;
    int8_t rssi;
    uint8_t hops;
    char label[24];
} PacketRow;

typedef struct {
    uint8_t key[6];
    uint8_t type;
    uint8_t hops;
    int8_t rssi;
    uint32_t tick;
    char name[MESH_NAME_MAX * 2]; /* spelled-out umlauts take more room */
} Node;

/* Lists are kept newest first. */
typedef struct {
    FuriMutex* mutex;
    PacketRow packets[PACKETS_MAX];
    Node nodes[NODES_MAX];
    size_t packet_count, node_count;
    Chat chat;
    uint32_t total_ok, total_bad, total_none, saved;
    MeshChannel channels[CHANNELS_MAX]; /* Public first; only the receive loop changes it */
    size_t channel_count;
    size_t channel_row; /* selected row on the Channels page: 0 is "add" */
    bool channels_ok; /* the last change was saved */
    bool splash; /* the start-up animation is showing */
    uint32_t splash_start; /* tick */
    Page page;
    size_t scroll[PageCount]; /* first row, on Packets and Nodes */
    bool receiving, log_ok, save_raw;
    float rssi;
    uint32_t overruns, sf7, sf8;
} App;
