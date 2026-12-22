#pragma once
#include "protocol.h"

#define FW_EAPOL_CLIENTS 32
typedef struct {
    uint8_t mac[6], mask, descriptor_type, descriptor_version;
    /* Per-MAC observations: RSN/WPA descriptor types, each with versions 1..3.
     * Multiple negotiations must not consume another client's bounded slot. */
    uint8_t masks[2][3];
} FwEapolStation;
typedef struct {
    uint8_t header[24], packet[2319], bssid[6], client[6];
    unsigned phase, used, length, count, best;
    uint32_t records;
    void* context;
    void (*observe)(void*, const uint8_t*, size_t, uint64_t, uint32_t);
    bool filtered;
    uint32_t overflow;
    FwEapolStation stations[FW_EAPOL_CLIENTS];
} FwEapol;
bool fw_eapol_init(FwEapol* e, const char* bssid, const char* client);
/* Feed only CRC/framing-validated bytes successfully saved to SD, once per DATA. */
bool fw_eapol_feed(FwEapol* e, const uint8_t* bytes, size_t size);
unsigned fw_eapol_mask(const FwEapol* e);
void fw_eapol_client(const FwEapol* e, char mac[18]);
