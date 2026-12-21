/** The user's list of rooms, stored on the SD card. */
#pragma once

#include "minka_protocol.h"

#define MINKA_ROOMS_MAX      16
#define MINKA_ROOM_NAME_SIZE 17 // including terminator

#define MINKA_DEFAULT_ADDRESS 0x01 // valid for both kinds of remote

typedef struct {
    char name[MINKA_ROOM_NAME_SIZE];
    MinkaRemote remote;
    uint8_t address;
} MinkaRoom;

/** There is always at least one room, and selected is always valid. */
typedef struct {
    MinkaRoom items[MINKA_ROOMS_MAX];
    uint8_t count;
    uint8_t selected;
} MinkaRooms;

/** Falls back to a single default room if there is no usable file. */
void minka_rooms_load(MinkaRooms* rooms);

bool minka_rooms_save(const MinkaRooms* rooms);

/** Append a room with a default name and address. The list must not be full. */
void minka_rooms_add(MinkaRooms* rooms);

/** Remove a room. It must not be the only one. */
void minka_rooms_remove(MinkaRooms* rooms, uint8_t index);
