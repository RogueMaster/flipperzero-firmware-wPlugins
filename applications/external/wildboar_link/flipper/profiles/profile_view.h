#pragma once
#include "profile_store.h"
#include <gui/canvas.h>

typedef enum {
    ProfileNoOp,
    ProfileLoad,
    ProfileSave,
    ProfileUpdate,
    ProfileDelete
} ProfileOp;
typedef enum {
    ProfileNoMessage,
    ProfileSaved,
    ProfileRemoved,
    ProfileFull,
    ProfileDamaged,
    ProfileIoError
} ProfileMessage;
typedef enum {
    ProfileRunIdle,
    ProfileRunDns,
    ProfileRunTcp,
    ProfileRunHttp
} ProfileRun;

typedef struct {
    ProfileStore store;
    ServerProfile selected;
    ProfileOp pending;
    ProfileMessage message;
    ProfileRun run;
    uint8_t index;
    bool visible, confirm_delete, return_to_list;
} ProfileView;

void profile_view_draw(Canvas* canvas, const ProfileView* view);
