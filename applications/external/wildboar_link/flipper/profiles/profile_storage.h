#pragma once
#include "profile_store.h"

typedef enum {
    ProfilesLoaded,
    ProfilesEmpty,
    ProfilesBroken,
    ProfilesUnavailable
} ProfileRead;

ProfileRead profile_storage_load(ProfileStore* store, uint8_t* slot);
bool profile_storage_save(ProfileStore* store, uint8_t* slot);
