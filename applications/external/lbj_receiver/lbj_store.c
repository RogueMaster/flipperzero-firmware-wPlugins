#include "lbj_store.h"

#include "protocol/loco_types.h"

#include <stdio.h>
#include <string.h>

void lbj_store_init(LbjStore* store) {
    memset(store, 0, sizeof(*store));
    store->next_id = 1;
}

static bool lbj_store_recent(const LbjTrain* train, uint32_t now, uint32_t window) {
    return (uint32_t)(now - train->last_seen) < window;
}

static int lbj_store_find_number(const LbjStore* store, const char* number, uint32_t now) {
    for(uint8_t i = 0; i < store->count; i++) {
        const LbjTrain* train = &store->trains[i];
        if((train->flags & LbjHasTrain) && strcmp(train->number, number) == 0 &&
           lbj_store_recent(train, now, LBJ_STORE_PASS_TIMEOUT_MS))
            return i;
    }
    return -1;
}

static int lbj_store_find_loco(
    const LbjStore* store,
    const char* loco,
    uint32_t now,
    bool unnumbered_only) {
    for(uint8_t i = 0; i < store->count; i++) {
        const LbjTrain* train = &store->trains[i];
        if(unnumbered_only && (train->flags & LbjHasTrain)) continue;
        if((train->flags & LbjHasLoco) && strcmp(train->loco, loco) == 0 &&
           lbj_store_recent(train, now, LBJ_STORE_PASS_TIMEOUT_MS))
            return i;
    }
    return -1;
}

/* The train last heard in the frame's direction, if that was a moment ago and
 * the locomotives do not say otherwise */
static int
    lbj_store_find_same_direction(const LbjStore* store, const LbjFrame* frame, uint32_t now) {
    if(!(frame->flags & LbjHasDirection)) return -1;
    for(uint8_t i = 0; i < store->count; i++) {
        const LbjTrain* train = &store->trains[i];
        if(!lbj_store_recent(train, now, LBJ_STORE_SAME_TRAIN_MS)) continue;
        if(!(train->flags & LbjHasDirection) || train->function != frame->function) continue;
        if((train->flags & frame->flags & LbjHasLoco) && strcmp(train->loco, frame->loco) != 0)
            continue;
        return i;
    }
    return -1;
}

static void lbj_store_merge(LbjTrain* train, const LbjFrame* frame, bool keep_number) {
    if((frame->flags & LbjHasTrain) && !keep_number) {
        bool unsure = frame->train_fixed >= LBJ_TRAIN_UNSURE_BITS;
        /* The same number read twice is right */
        if((train->flags & LbjHasTrain) && strcmp(train->number, frame->train) == 0)
            unsure = false;
        memcpy(train->number, frame->train, sizeof(train->number));
        train->number_unsure = unsure;
    }
    if(frame->flags & LbjHasDirection) {
        /* Keep a proper up/down over the odd function code of a later message */
        bool proper = frame->function == LBJ_FUNC_DOWN || frame->function == LBJ_FUNC_UP;
        if(proper || !(train->flags & LbjHasDirection)) train->function = frame->function;
    }
    if(frame->flags & LbjHasSpeed) train->speed = frame->speed;
    if(frame->flags & LbjHasKm) train->km_x10 = frame->km_x10;
    if(frame->flags & LbjHasClass) {
        memcpy(train->train_class, frame->train_class, sizeof(train->train_class));
    }
    if(frame->flags & LbjHasLoco) {
        memcpy(train->loco, frame->loco, sizeof(train->loco));
        train->loco_end = frame->loco_end;
    }
    if(frame->flags & LbjHasRoute) memcpy(train->route, frame->route, sizeof(train->route));
    if(frame->flags & LbjHasPosition) {
        memcpy(train->longitude, frame->longitude, sizeof(train->longitude));
        memcpy(train->latitude, frame->latitude, sizeof(train->latitude));
    }
    train->flags |= frame->flags & (uint16_t)~LbjHasTime;
}

LbjStoreResult lbj_store_add(
    LbjStore* store,
    const LbjFrame* frame,
    uint32_t now,
    int16_t rssi,
    uint32_t* train_id) {
    if(train_id) *train_id = 0;

    if(frame->flags & LbjHasTime) {
        store->have_time = true;
        store->hour = frame->hour;
        store->minute = frame->minute;
        store->time_seen = now;
    }

    bool has_train = (frame->flags & LbjHasTrain) != 0;
    bool has_loco = (frame->flags & LbjHasLoco) != 0;

    int index = -1;
    bool keep_number = false; /* the train's number stands, the frame's is dropped */
    if(has_train) {
        bool unsure = frame->train_fixed >= LBJ_TRAIN_UNSURE_BITS;
        index = lbj_store_find_number(store, frame->train, now);
        if(index < 0 && has_loco) {
            /* A locomotive first heard without a train number now has one, or a
             * new one. A doubtful reading does not replace a good one. */
            index = lbj_store_find_loco(store, frame->loco, now, false);
            if(index >= 0) {
                const LbjTrain* train = &store->trains[index];
                keep_number = unsure && (train->flags & LbjHasTrain) && !train->number_unsure;
            }
        }
        if(index < 0) {
            /* Two numbers in the same direction within a moment, one of them
             * doubtful: one train, and the better reading is its number */
            int same = lbj_store_find_same_direction(store, frame, now);
            if(same >= 0 && (store->trains[same].flags & LbjHasTrain)) {
                if(unsure) {
                    index = same;
                    keep_number = !store->trains[same].number_unsure;
                } else if(store->trains[same].number_unsure) {
                    index = same;
                }
            }
        }
    } else if(has_loco) {
        /* Extended message on its own: it follows the info message of the same train */
        if(store->count && lbj_store_recent(&store->trains[0], now, LBJ_STORE_ATTACH_WINDOW_MS)) {
            const LbjTrain* last = &store->trains[0];
            if(!(last->flags & LbjHasLoco) || strcmp(last->loco, frame->loco) == 0) index = 0;
        }
        if(index < 0) index = lbj_store_find_loco(store, frame->loco, now, false);
    }
    /* The number was sent but not readable: the train heard a moment ago */
    if(index < 0 && !has_train && frame->train_lost) {
        index = lbj_store_find_same_direction(store, frame, now);
    }
    /* What is left without a number and a locomotive belongs to no train */
    if(index < 0 && !has_train && !has_loco) {
        return (frame->flags & LbjHasTime) ? LbjStoreTime : LbjStoreIgnored;
    }

    LbjTrain train;
    LbjStoreResult result;
    if(index >= 0) {
        train = store->trains[index];
        result = LbjStoreUpdated;
    } else {
        memset(&train, 0, sizeof(train));
        train.id = store->next_id++;
        if(!store->next_id) store->next_id = 1;
        train.first_seen = now;
        result = LbjStoreNew;
        /* The oldest entry falls off the end */
        index = (store->count < LBJ_STORE_CAPACITY) ? store->count++ : LBJ_STORE_CAPACITY - 1;
    }

    lbj_store_merge(&train, frame, keep_number);
    train.last_seen = now;
    train.rssi = rssi;
    if(train.count < UINT16_MAX) train.count++;

    /* Move to the top */
    memmove(&store->trains[1], &store->trains[0], sizeof(LbjTrain) * (size_t)index);
    store->trains[0] = train;

    if(train_id) *train_id = train.id;
    return result;
}

int lbj_store_find(const LbjStore* store, uint32_t id) {
    for(uint8_t i = 0; i < store->count; i++) {
        if(store->trains[i].id == id) return i;
    }
    return -1;
}

void lbj_train_name(const LbjTrain* train, char* text, size_t size) {
    if(train->flags & LbjHasTrain) {
        snprintf(
            text,
            size,
            "%s%s%s",
            (train->flags & LbjHasClass) ? train->train_class : "",
            train->number,
            train->number_unsure ? "?" : "");
    } else if(train->flags & LbjHasLoco) {
        lbj_loco_format(train->loco, text, size);
    } else {
        snprintf(text, size, "?");
    }
}
