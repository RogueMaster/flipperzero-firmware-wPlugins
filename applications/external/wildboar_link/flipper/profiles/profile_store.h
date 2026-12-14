#ifndef WILDBOAR_PROFILE_STORE_H
#define WILDBOAR_PROFILE_STORE_H

#include "../../protocol/shared/wblp_diagnostics.h"

enum {
    ProfileLimit = 8,
    ProfileVersion = 1,
    ProfileHeader = 10,
    ProfileRecord = 80,
    ProfileFileMax = ProfileHeader + ProfileLimit * ProfileRecord + 2
};

typedef struct {
    uint8_t endpoint[WBLP_DIAG_ENDPOINT_LEN];
    uint8_t host_length, host[WBLP_DIAG_NAME_MAX];
    uint8_t kind, status;
    uint16_t elapsed_ms, http_status;
    uint32_t checked_at;
} ServerProfile;

typedef struct {
    ServerProfile entries[ProfileLimit];
    uint8_t count;
    uint32_t generation;
} ProfileStore;

bool profile_valid(const ServerProfile* profile);
bool profile_same(const ServerProfile* a, const ServerProfile* b);
bool profile_put(ProfileStore* store, const ServerProfile* profile, uint8_t* index);
bool profile_remove(ProfileStore* store, uint8_t index);
size_t profile_encode(const ProfileStore* store, uint8_t out[ProfileFileMax]);
bool profile_decode(ProfileStore* store, const uint8_t* file, size_t size);
bool profile_newer(uint32_t newer, uint32_t older);

#endif
