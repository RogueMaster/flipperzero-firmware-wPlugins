#include "ap_registry.h"

#include <string.h>

const char* wifiSecurityName(WifiSecurity security) {
    switch (security) {
        case WifiSecurity::Open:
            return "open";
        case WifiSecurity::Wep:
            return "wep";
        case WifiSecurity::Wpa:
            return "wpa";
        case WifiSecurity::Wpa2:
            return "wpa2";
        case WifiSecurity::Wpa3:
            return "wpa3";
        case WifiSecurity::Wpa2Wpa3:
            return "wpa2/wpa3";
        case WifiSecurity::Unknown:
        default:
            return "unknown";
    }
}

bool wifiSecurityIsWpa3(WifiSecurity security) {
    return security == WifiSecurity::Wpa3;
}

void ApRegistry::begin() {
    if (mutex_ == nullptr) {
        mutex_ = xSemaphoreCreateMutex();
    }
}

ApRegistry::ApRecord* ApRegistry::findApLocked(const uint8_t bssid[6]) {
    for (auto& ap : aps_) {
        if (ap.used && memcmp(ap.bssid, bssid, 6) == 0) {
            return &ap;
        }
    }
    return nullptr;
}

bool ApRegistry::upsert(const ApInfo& ap, uint32_t now_ms) {
    if (mutex_ == nullptr || xSemaphoreTake(mutex_, pdMS_TO_TICKS(10)) != pdTRUE) {
        return false;
    }

    ApRecord* record = findApLocked(ap.bssid);
    if (record == nullptr) {
        for (auto& candidate : aps_) {
            if (!candidate.used) {
                record = &candidate;
                break;
            }
        }
        if (record == nullptr) {
            // Evict the oldest entry.
            uint32_t oldest = UINT32_MAX;
            for (auto& candidate : aps_) {
                if (candidate.last_seen_ms < oldest) {
                    oldest = candidate.last_seen_ms;
                    record = &candidate;
                }
            }
        }
        memset(record, 0, sizeof(ApRecord));
        record->used = true;
        memcpy(record->bssid, ap.bssid, 6);
    }

    const uint8_t ssid_len =
        ap.ssid_len < (PWNA_AP_NAME_MAX - 1) ? ap.ssid_len : (PWNA_AP_NAME_MAX - 1);
    if (ssid_len > 0) {
        memcpy(record->ssid, ap.ssid, ssid_len);
        record->ssid[ssid_len] = '\0';
        record->ssid_len = ssid_len;
    }
    record->channel = ap.channel;
    record->rssi = ap.rssi;
    record->security = ap.security;
    record->last_seen_ms = now_ms;

    xSemaphoreGive(mutex_);
    return true;
}

ApRegistry::ClientRecord* ApRegistry::findClientLocked(
    const uint8_t bssid[6], const uint8_t mac[6]) {
    for (auto& client : clients_) {
        if (client.used && memcmp(client.bssid, bssid, 6) == 0 &&
            memcmp(client.mac, mac, 6) == 0) {
            return &client;
        }
    }
    return nullptr;
}

ApRegistry::ClientRecord* ApRegistry::allocClientLocked(uint32_t now_ms) {
    (void)now_ms;
    for (auto& client : clients_) {
        if (!client.used) {
            return &client;
        }
    }
    // Evict the oldest client.
    ClientRecord* oldest = &clients_[0];
    for (auto& client : clients_) {
        if (client.last_seen_ms < oldest->last_seen_ms) {
            oldest = &client;
        }
    }
    return oldest;
}

void ApRegistry::noteClient(const uint8_t bssid[6], const uint8_t client[6],
                            uint32_t now_ms) {
    if (mutex_ == nullptr || xSemaphoreTake(mutex_, pdMS_TO_TICKS(5)) != pdTRUE) {
        return;
    }

    ClientRecord* record = findClientLocked(bssid, client);
    if (record == nullptr) {
        record = allocClientLocked(now_ms);
        if (record != nullptr) {
            memset(record, 0, sizeof(ClientRecord));
            record->used = true;
            memcpy(record->bssid, bssid, 6);
            memcpy(record->mac, client, 6);
            record->last_seen_ms = now_ms;
        }
    } else if (now_ms - record->last_seen_ms >= 1000) {
        // Throttle updates from busy data streams.
        record->last_seen_ms = now_ms;
    }

    xSemaphoreGive(mutex_);
}

bool ApRegistry::markInteresting(const uint8_t bssid[6], uint8_t channel,
                                 uint32_t now_ms) {
    if (mutex_ == nullptr || xSemaphoreTake(mutex_, pdMS_TO_TICKS(10)) != pdTRUE) {
        return false;
    }

    ApRecord* record = findApLocked(bssid);
    if (record == nullptr) {
        for (auto& candidate : aps_) {
            if (!candidate.used) {
                record = &candidate;
                break;
            }
        }
        if (record == nullptr) {
            uint32_t oldest = UINT32_MAX;
            for (auto& candidate : aps_) {
                if (candidate.last_seen_ms < oldest) {
                    oldest = candidate.last_seen_ms;
                    record = &candidate;
                }
            }
        }
        memset(record, 0, sizeof(ApRecord));
        record->used = true;
        memcpy(record->bssid, bssid, 6);
        record->channel = channel;
        record->rssi = -100;
        record->security = WifiSecurity::Unknown;
        record->last_seen_ms = now_ms;
    }

    record->interesting = true;
    record->last_beacon_ms = 0;  // forward the next beacon

    xSemaphoreGive(mutex_);
    return true;
}

bool ApRegistry::shouldForwardBeacon(const uint8_t bssid[6], uint32_t now_ms) {
    if (mutex_ == nullptr || xSemaphoreTake(mutex_, pdMS_TO_TICKS(5)) != pdTRUE) {
        return false;
    }

    bool forward = false;
    ApRecord* record = findApLocked(bssid);
    if (record != nullptr && record->interesting) {
        if (record->last_beacon_ms == 0 ||
            now_ms - record->last_beacon_ms >= PWNA_BEACON_RESEND_MS) {
            record->last_beacon_ms = now_ms;
            forward = true;
        }
    }

    xSemaphoreGive(mutex_);
    return forward;
}

bool ApRegistry::isInteresting(const uint8_t bssid[6]) {
    if (mutex_ == nullptr || xSemaphoreTake(mutex_, pdMS_TO_TICKS(5)) != pdTRUE) {
        return false;
    }
    const ApRecord* record = findApLocked(bssid);
    const bool interesting = record != nullptr && record->interesting;
    xSemaphoreGive(mutex_);
    return interesting;
}

void ApRegistry::markCaptured(const uint8_t bssid[6]) {
    if (mutex_ == nullptr || xSemaphoreTake(mutex_, pdMS_TO_TICKS(5)) != pdTRUE) {
        return;
    }
    ApRecord* record = findApLocked(bssid);
    if (record != nullptr) {
        record->captured = true;
    }
    xSemaphoreGive(mutex_);
}

void ApRegistry::markAutoSkip(const uint8_t bssid[6], uint32_t until_ms) {
    if (mutex_ == nullptr || xSemaphoreTake(mutex_, pdMS_TO_TICKS(5)) != pdTRUE) {
        return;
    }
    ApRecord* record = findApLocked(bssid);
    if (record != nullptr) {
        record->auto_skip_until_ms = until_ms;
    }
    xSemaphoreGive(mutex_);
}

size_t ApRegistry::freshClientsLocked(const uint8_t bssid[6],
                                      uint32_t now_ms) {
    size_t count = 0;
    for (const auto& client : clients_) {
        if (client.used && memcmp(client.bssid, bssid, 6) == 0 &&
            now_ms - client.last_seen_ms <= PWNA_CLIENT_FRESH_MS) {
            count++;
        }
    }
    return count;
}

size_t ApRegistry::clientCount(const uint8_t bssid[6]) {
    if (mutex_ == nullptr || xSemaphoreTake(mutex_, pdMS_TO_TICKS(5)) != pdTRUE) {
        return 0;
    }
    const size_t count = freshClientsLocked(bssid, millis());
    xSemaphoreGive(mutex_);
    return count;
}

size_t ApRegistry::copyClients(const uint8_t bssid[6], uint8_t out[][6],
                               size_t max) {
    if (mutex_ == nullptr || max == 0 ||
        xSemaphoreTake(mutex_, pdMS_TO_TICKS(5)) != pdTRUE) {
        return 0;
    }

    size_t count = 0;
    const uint32_t now = millis();
    for (const auto& client : clients_) {
        if (count >= max) {
            break;
        }
        if (client.used && memcmp(client.bssid, bssid, 6) == 0 &&
            now - client.last_seen_ms <= PWNA_CLIENT_FRESH_MS) {
            memcpy(out[count], client.mac, 6);
            count++;
        }
    }

    xSemaphoreGive(mutex_);
    return count;
}

size_t ApRegistry::totalClients() {
    if (mutex_ == nullptr || xSemaphoreTake(mutex_, pdMS_TO_TICKS(5)) != pdTRUE) {
        return 0;
    }
    const uint32_t now = millis();
    size_t count = 0;
    for (const auto& client : clients_) {
        if (client.used && now - client.last_seen_ms <= PWNA_CLIENT_FRESH_MS) {
            count++;
        }
    }
    xSemaphoreGive(mutex_);
    return count;
}

size_t ApRegistry::snapshot(ApSnapshot* out, size_t max) {
    if (mutex_ == nullptr || out == nullptr || max == 0 ||
        xSemaphoreTake(mutex_, pdMS_TO_TICKS(10)) != pdTRUE) {
        return 0;
    }

    size_t count = 0;
    const uint32_t now = millis();
    for (const auto& ap : aps_) {
        if (!ap.used || count >= max) {
            continue;
        }
        ApSnapshot& snapshot = out[count++];
        memcpy(snapshot.bssid, ap.bssid, 6);
        memcpy(snapshot.ssid, ap.ssid, sizeof(ap.ssid));
        snapshot.ssid_len = ap.ssid_len;
        snapshot.channel = ap.channel;
        snapshot.rssi = ap.rssi;
        snapshot.security = ap.security;
        snapshot.clients = static_cast<uint8_t>(freshClientsLocked(ap.bssid, now));
        snapshot.interesting = ap.interesting;
        snapshot.captured = ap.captured;
        snapshot.auto_skip_until_ms = ap.auto_skip_until_ms;
        snapshot.last_seen_ms = ap.last_seen_ms;
    }

    xSemaphoreGive(mutex_);
    return count;
}

bool ApRegistry::get(const uint8_t bssid[6], ApSnapshot* out) {
    if (mutex_ == nullptr || out == nullptr ||
        xSemaphoreTake(mutex_, pdMS_TO_TICKS(10)) != pdTRUE) {
        return false;
    }

    bool found = false;
    const ApRecord* record = findApLocked(bssid);
    if (record != nullptr) {
        memcpy(out->bssid, record->bssid, 6);
        memcpy(out->ssid, record->ssid, sizeof(record->ssid));
        out->ssid_len = record->ssid_len;
        out->channel = record->channel;
        out->rssi = record->rssi;
        out->security = record->security;
        out->clients = static_cast<uint8_t>(
            freshClientsLocked(record->bssid, millis()));
        out->interesting = record->interesting;
        out->captured = record->captured;
        out->auto_skip_until_ms = record->auto_skip_until_ms;
        out->last_seen_ms = record->last_seen_ms;
        found = true;
    }

    xSemaphoreGive(mutex_);
    return found;
}

size_t ApRegistry::count() {
    if (mutex_ == nullptr || xSemaphoreTake(mutex_, pdMS_TO_TICKS(5)) != pdTRUE) {
        return 0;
    }
    size_t count = 0;
    for (const auto& ap : aps_) {
        if (ap.used) {
            count++;
        }
    }
    xSemaphoreGive(mutex_);
    return count;
}

void ApRegistry::remove(const uint8_t bssid[6]) {
    if (mutex_ == nullptr || xSemaphoreTake(mutex_, pdMS_TO_TICKS(10)) != pdTRUE) {
        return;
    }
    ApRecord* record = findApLocked(bssid);
    if (record != nullptr) {
        memset(record, 0, sizeof(ApRecord));
    }
    for (auto& client : clients_) {
        if (client.used && memcmp(client.bssid, bssid, 6) == 0) {
            memset(&client, 0, sizeof(ClientRecord));
        }
    }
    xSemaphoreGive(mutex_);
}

void ApRegistry::clear() {
    if (mutex_ == nullptr || xSemaphoreTake(mutex_, pdMS_TO_TICKS(10)) != pdTRUE) {
        return;
    }
    memset(aps_, 0, sizeof(aps_));
    memset(clients_, 0, sizeof(clients_));
    xSemaphoreGive(mutex_);
}

void ApRegistry::prune(uint32_t now_ms) {
    if (mutex_ == nullptr || xSemaphoreTake(mutex_, pdMS_TO_TICKS(10)) != pdTRUE) {
        return;
    }

    for (auto& ap : aps_) {
        if (ap.used && now_ms - ap.last_seen_ms > 120000UL) {
            memset(&ap, 0, sizeof(ApRecord));
        }
    }
    for (auto& client : clients_) {
        if (client.used &&
            now_ms - client.last_seen_ms > PWNA_CLIENT_FRESH_MS) {
            memset(&client, 0, sizeof(ClientRecord));
        }
    }

    xSemaphoreGive(mutex_);
}
