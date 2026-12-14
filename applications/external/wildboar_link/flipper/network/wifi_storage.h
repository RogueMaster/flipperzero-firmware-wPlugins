#pragma once
#include "../../protocol/shared/wblp_network.h"

bool wifi_storage_load(
    const uint8_t address[6],
    uint8_t auth,
    const uint8_t* ssid,
    uint8_t ssid_len,
    uint8_t password[WBLP_NET_PASSWORD_MAX],
    uint8_t* password_len);
bool wifi_storage_save(const uint8_t* request, size_t length);
bool wifi_storage_forget(
    const uint8_t address[6],
    uint8_t auth,
    const uint8_t* ssid,
    uint8_t ssid_len);
