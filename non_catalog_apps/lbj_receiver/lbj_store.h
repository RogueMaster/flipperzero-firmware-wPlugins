/**
 * The list of trains heard, newest on top. Plain C, no Flipper dependencies.
 * Not thread safe: only the app's own thread touches it.
 */
#pragma once

#include "protocol/lbj.h"

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define LBJ_STORE_CAPACITY         16
/** A train number heard again after this long is a new pass */
#define LBJ_STORE_PASS_TIMEOUT_MS  (10UL * 60UL * 1000UL)
/** An extended message without a train number belongs to the train heard this recently */
#define LBJ_STORE_ATTACH_WINDOW_MS 3000UL
/** A doubtful or unreadable train number is taken for the train heard this recently
 * in the same direction */
#define LBJ_STORE_SAME_TRAIN_MS    (60UL * 1000UL)

#define LBJ_TRAIN_NAME_SIZE 16

typedef struct {
    uint32_t id; /**< never reused, 0 is not a valid id */
    uint16_t flags; /**< LbjFrameFlags of everything known so far */
    uint8_t function;
    char number[7];
    bool number_unsure; /**< read once only, with repaired bits: shown with a '?' */
    char train_class[3];
    uint16_t speed;
    uint32_t km_x10;
    char loco[9];
    uint8_t loco_end;
    uint8_t route[LBJ_ROUTE_BYTES];
    char longitude[10];
    char latitude[9];
    uint32_t first_seen; /**< ms tick */
    uint32_t last_seen; /**< ms tick */
    uint16_t count; /**< transmissions received */
    int16_t rssi; /**< dBm of the last transmission */
} LbjTrain;

typedef struct {
    LbjTrain trains[LBJ_STORE_CAPACITY];
    uint8_t count;
    uint32_t next_id;

    bool have_time; /**< a time broadcast was received */
    uint8_t hour;
    uint8_t minute;
    uint32_t time_seen;
} LbjStore;

typedef enum {
    LbjStoreIgnored, /**< nothing in the frame that can be filed */
    LbjStoreTime, /**< time broadcast only */
    LbjStoreUpdated, /**< a train already in the list */
    LbjStoreNew, /**< a train that was not in the list */
} LbjStoreResult;

void lbj_store_init(LbjStore* store);

/**
 * File a received frame.
 * @param now       ms tick of reception
 * @param train_id  receives the id of the train the frame went to (may be NULL)
 */
LbjStoreResult lbj_store_add(
    LbjStore* store,
    const LbjFrame* frame,
    uint32_t now,
    int16_t rssi,
    uint32_t* train_id);

/** Position of a train in the list, -1 if it is gone. */
int lbj_store_find(const LbjStore* store, uint32_t id);

/** "K1234", "K1234?" while the number is in doubt; a train without a number is
 * shown by its locomotive. */
void lbj_train_name(const LbjTrain* train, char* text, size_t size);

#ifdef __cplusplus
}
#endif
