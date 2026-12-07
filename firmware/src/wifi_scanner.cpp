#include "wifi_scanner.h"

#include <WiFi.h>
#include <string.h>

#include "config.h"

WifiScanner* WifiScanner::instance_ = nullptr;

namespace {

constexpr uint16_t kEapolEtherType = 0x888e;
constexpr uint16_t kLlcSnapLen = 8;
constexpr uint8_t kPmkidKdeType = 0x04;
constexpr uint8_t kPmkidKdeOui[3] = {0x00, 0x0f, 0xac};
constexpr uint8_t kRsnOui[3] = {0x00, 0x0f, 0xac};
constexpr uint8_t kWpaOui[3] = {0x00, 0x50, 0xf2};

inline bool isMulticast(const uint8_t mac[6]) {
    return (mac[0] & 0x01) != 0;
}

inline uint16_t readLe16(const uint8_t* p) {
    return static_cast<uint16_t>(p[0] | (p[1] << 8));
}

// LLC/SNAP EtherType is stored in network (big-endian) byte order.
inline uint16_t readBe16(const uint8_t* p) {
    return static_cast<uint16_t>((p[0] << 8) | p[1]);
}

inline bool isDataFrame(uint16_t fc) {
    return ((fc >> 2) & 0x3) == 0x2;
}

inline bool isBeacon(uint16_t fc) {
    return (fc & 0x00fc) == 0x0080;
}

inline bool isProbeResponse(uint16_t fc) {
    return (fc & 0x00fc) == 0x0050;
}

}  // namespace

bool WifiScanner::begin() {
    if (initialized_) {
        return true;
    }

    WiFi.persistent(false);
    // AP-only mode is what Marauder uses for raw 802.11 TX on WIFI_IF_AP.
    // A real (hidden) AP must be started, otherwise raw TX returns invalid arg.
    WiFi.mode(WIFI_AP_STA);
    WiFi.softAP("pwna", nullptr, 1, 1, 4);
    esp_wifi_set_ps(WIFI_PS_NONE);

    wifi_promiscuous_filter_t filter = {};
    filter.filter_mask = WIFI_PROMIS_FILTER_MASK_MGMT | WIFI_PROMIS_FILTER_MASK_DATA;
    esp_wifi_set_promiscuous_filter(&filter);
    esp_wifi_set_promiscuous_rx_cb(&WifiScanner::promiscuousCallback);

    instance_ = this;
    initialized_ = true;
    return true;
}

void WifiScanner::end() {
    stop();
    if (instance_ == this) {
        instance_ = nullptr;
    }
    initialized_ = false;
}

bool WifiScanner::start() {
    if (!initialized_) {
        return false;
    }
    if (!setChannel(channel_)) {
        return false;
    }
    esp_wifi_set_promiscuous(true);
    running_ = true;
    return true;
}

void WifiScanner::stop() {
    if (!initialized_) {
        return;
    }
    esp_wifi_set_promiscuous(false);
    running_ = false;
}

bool WifiScanner::setChannel(uint8_t channel) {
    if (channel < PWNA_CHANNEL_MIN || channel > PWNA_CHANNEL_MAX) {
        return false;
    }
    if (esp_wifi_set_channel(channel, WIFI_SECOND_CHAN_NONE) != ESP_OK) {
        return false;
    }
    channel_ = channel;
    return true;
}

void WifiScanner::promiscuousCallback(void* buf,
                                       wifi_promiscuous_pkt_type_t type) {
    if (instance_ == nullptr || !instance_->running_) {
        return;
    }
    if (type != WIFI_PKT_MGMT && type != WIFI_PKT_DATA) {
        return;
    }

    const auto* pkt = static_cast<const wifi_promiscuous_pkt_t*>(buf);
    int16_t sig_len = pkt->rx_ctrl.sig_len;
    if (sig_len < 24) {
        return;
    }

    uint16_t len = static_cast<uint16_t>(sig_len);

#if PWNA_STRIP_FCS
    if (len > 4) {
        len -= 4;
    }
#endif

    const uint8_t* frame = pkt->payload;
    const int8_t rssi = pkt->rx_ctrl.rssi;
    const uint8_t ch = pkt->rx_ctrl.channel;

    if (type == WIFI_PKT_MGMT) {
        instance_->mgmt_count_ = instance_->mgmt_count_ + 1;
        instance_->handleMgmt(frame, len, rssi, ch);
    } else {
        instance_->data_count_ = instance_->data_count_ + 1;
        instance_->handleData(frame, len, rssi, ch);
    }
}

void WifiScanner::handleMgmt(const uint8_t* frame, uint16_t len, int8_t rssi,
                              uint8_t channel) {
    if (len < 24) {
        return;
    }

    const uint16_t fc = readLe16(frame);

    if (isBeacon(fc) || isProbeResponse(fc)) {
        beacon_count_ = beacon_count_ + 1;
        parseBeacon(frame, len, rssi, channel);

        // Forward beacon/probe to frame callback; main decides whether to enqueue.
        if (frame_cb_) {
            const WifiPacketInfo info = {channel, rssi};
            frame_cb_(frame, len, info);
        }
    }
}

void WifiScanner::parseBeacon(const uint8_t* frame, uint16_t len, int8_t rssi,
                               uint8_t channel) {
    if (len < 36) {
        return;
    }

    const uint8_t* bssid = frame + 16;

    ApInfo ap = {};
    memcpy(ap.bssid, bssid, 6);
    ap.channel = channel;
    ap.rssi = rssi;
    ap.ssid_len = 0;
    ap.ssid[0] = '\0';
    ap.security = WifiSecurity::Open;

    bool has_rsn = false;
    bool has_wpa = false;
    bool has_sae = false;
    bool has_psk = false;
    bool privacy_bit = false;

    if (len >= 36) {
        const uint16_t cap = readLe16(frame + 34);
        privacy_bit = (cap & 0x0010) != 0;
    }

    uint16_t pos = 36;
    while (pos + 2 <= len) {
        const uint8_t ie_id = frame[pos];
        const uint8_t ie_len = frame[pos + 1];
        if (pos + 2 + ie_len > len) {
            break;
        }
        const uint8_t* ie_data = frame + pos + 2;

        if (ie_id == 0) {
            const uint8_t slen = ie_len < (PWNA_AP_NAME_MAX - 1)
                                     ? ie_len
                                     : (PWNA_AP_NAME_MAX - 1);
            memcpy(ap.ssid, ie_data, slen);
            ap.ssid[slen] = '\0';
            ap.ssid_len = slen;
        } else if (ie_id == 3 && ie_len >= 1) {
            ap.channel = ie_data[0];
        } else if (ie_id == 48 && ie_len >= 2) {
            has_rsn = true;
            uint16_t off = 2 + 4;
            if (off + 2 <= ie_len) {
                const uint16_t pair_count = readLe16(ie_data + off);
                off += 2 + pair_count * 4;
                if (off + 2 <= ie_len) {
                    const uint16_t akm_count = readLe16(ie_data + off);
                    off += 2;
                    for (uint16_t i = 0; i < akm_count && off + 4 <= ie_len; ++i) {
                        if (memcmp(ie_data + off, kRsnOui, 3) == 0) {
                            const uint8_t akm_type = ie_data[off + 3];
                            if (akm_type == 0x08) {
                                has_sae = true;
                            } else if (akm_type == 0x02) {
                                has_psk = true;
                            }
                        }
                        off += 4;
                    }
                }
            }
        } else if (ie_id == 221 && ie_len >= 6) {
            if (memcmp(ie_data, kWpaOui, 3) == 0 && ie_data[3] == 1) {
                has_wpa = true;
            }
        }

        pos += 2 + ie_len;
    }

    if (has_sae && has_psk) {
        ap.security = WifiSecurity::Wpa2Wpa3;
    } else if (has_sae) {
        ap.security = WifiSecurity::Wpa3;
    } else if (has_rsn) {
        ap.security = WifiSecurity::Wpa2;
    } else if (has_wpa) {
        ap.security = WifiSecurity::Wpa;
    } else if (privacy_bit) {
        ap.security = WifiSecurity::Wep;
    } else {
        ap.security = WifiSecurity::Open;
    }

    if (ap_cb_) {
        ap_cb_(ap);
    }
}

void WifiScanner::handleData(const uint8_t* frame, uint16_t len, int8_t rssi,
                              uint8_t channel) {
    if (len < 24) {
        return;
    }

    const uint16_t fc = readLe16(frame);
    if (!isDataFrame(fc)) {
        return;
    }

    const bool to_ds = (fc & 0x0100) != 0;
    const bool from_ds = (fc & 0x0200) != 0;

    uint8_t bssid[6];
    uint8_t sta[6];

    if (to_ds && !from_ds) {
        memcpy(bssid, frame + 4, 6);
        memcpy(sta, frame + 10, 6);
    } else if (from_ds && !to_ds) {
        memcpy(sta, frame + 4, 6);
        memcpy(bssid, frame + 10, 6);
    } else if (to_ds && from_ds) {
        memcpy(bssid, frame + 16, 6);
        memcpy(sta, frame + 10, 6);
    } else {
        return;
    }

    if (isMulticast(sta) || isMulticast(bssid)) {
        return;
    }

    if (client_cb_) {
        client_cb_(bssid, sta);
    }

    inspectEapol(frame, len, channel, rssi);
}

void WifiScanner::inspectEapol(const uint8_t* frame, uint16_t len,
                                uint8_t channel, int8_t rssi) {
    // Find LLC/SNAP + EAPOL EtherType. Do not assume a fixed 802.11 header
    // length: QoS/HT-Control variants can shift the payload by a few bytes.
    uint16_t llc_off = 0;
    for (uint16_t off = 24; off + kLlcSnapLen + 7 <= len && off <= 48; ++off) {
        const uint8_t* p = frame + off;
        if (p[0] == 0xaa && p[1] == 0xaa && p[2] == 0x03 &&
            p[3] == 0x00 && p[4] == 0x00 && p[5] == 0x00 &&
            readBe16(p + 6) == kEapolEtherType) {
            llc_off = off;
            break;
        }
    }
    if (llc_off == 0) {
        return;
    }

    eapol_count_ = eapol_count_ + 1;

    const uint8_t* eapol = frame + llc_off + kLlcSnapLen;
    const uint16_t eapol_len = len - llc_off - kLlcSnapLen;
    if (eapol_len < 7 || eapol[1] != 3) {
        return;
    }

    const uint16_t key_info = readBe16(eapol + 5);
    const bool ack = (key_info & 0x0080) != 0;
    const bool mic = (key_info & 0x0100) != 0;
    const bool install = (key_info & 0x0040) != 0;
    const bool secure = (key_info & 0x0200) != 0;

    uint8_t msg = 0;
    if (ack && !mic && !install) {
        msg = 1;
    } else if (!ack && mic && !install && !secure) {
        msg = 2;
    } else if (ack && mic && install) {
        msg = 3;
    } else if (!ack && mic && secure) {
        msg = 4;
    }
    if (msg == 0) {
        return;
    }

    const uint16_t fc = readLe16(frame);
    const bool to_ds = (fc & 0x0100) != 0;
    const bool from_ds = (fc & 0x0200) != 0;

    HandshakeInfo hs = {};
    if (to_ds && !from_ds) {
        memcpy(hs.bssid, frame + 4, 6);
        memcpy(hs.station, frame + 10, 6);
    } else if (from_ds && !to_ds) {
        memcpy(hs.bssid, frame + 10, 6);
        memcpy(hs.station, frame + 4, 6);
    } else {
        memcpy(hs.bssid, frame + 16, 6);
        memcpy(hs.station, frame + 10, 6);
    }
    hs.channel = channel;
    hs.message = msg;

    if (msg == 1 && eapol_len >= 99) {
        // EAPOL-Key layout: Key MIC at 81..96, Key Data Length at 97,
        // Key Data at 99 (all relative to the EAPOL header).
        const uint16_t key_data_len = readBe16(eapol + 97);
        const uint16_t key_data_off = 99;
        if (key_data_len > 0 && eapol_len >= key_data_off + key_data_len) {
            uint8_t pmkid[16];
            if (findPmkid(eapol + key_data_off, key_data_len, pmkid)) {
                hs.pmkid = true;
            }
        }
    }

    if (handshake_cb_) {
        handshake_cb_(hs);
    }

    // EAPOL frames are always forwarded to the frame callback.
    if (frame_cb_) {
        const WifiPacketInfo info = {channel, rssi};
        frame_cb_(frame, len, info);
    }
}

bool WifiScanner::findPmkid(const uint8_t* data, uint16_t len,
                             uint8_t out[16]) {
    uint16_t i = 0;
    while (i + 2 <= len) {
        const uint8_t id = data[i];
        const uint8_t elen = data[i + 1];
        if (i + 2 + elen > len) {
            break;
        }
        if (id == 0xdd && elen >= 4 + 16 &&
            memcmp(data + i + 2, kPmkidKdeOui, 3) == 0 &&
            data[i + 5] == kPmkidKdeType) {
            memcpy(out, data + i + 6, 16);
            return true;
        }
        i += 2 + elen;
    }
    return false;
}
