#pragma once

#include <Arduino.h>
#include <esp_wifi.h>

#include <functional>
#include <string.h>

#include "ap_registry.h"

// Metadata of a captured 802.11 frame.
struct WifiPacketInfo {
    uint8_t channel;
    int8_t rssi;
};

// Minimal EAPOL observation.
struct HandshakeInfo {
    uint8_t bssid[6];
    uint8_t station[6];
    uint8_t channel;
    uint8_t message;  // 1..4, 0 = unknown
    bool pmkid;
};

// Passive 802.11 scanner.
//
// Design rules:
//  - the promiscuous callback must stay short: no SD, no Serial, no delay;
//  - frames are forwarded through FrameCallback (main enqueues them);
//  - EAPOL parsing happens inline; HandshakeCallback is for events only.
class WifiScanner {
public:
    // Final filtered frame: EAPOL or beacon/probe for AP of interest.
    using FrameCallback =
        std::function<void(const uint8_t* frame, uint16_t len,
                           const WifiPacketInfo& info)>;
    using HandshakeCallback = std::function<void(const HandshakeInfo& info)>;
    using ApCallback = std::function<void(const ApInfo& ap)>;
    using ClientCallback =
        std::function<void(const uint8_t bssid[6], const uint8_t client[6])>;

    bool begin();
    void end();

    bool start();
    void stop();
    bool isRunning() const { return running_; }

    bool setChannel(uint8_t channel);
    uint8_t channel() const { return channel_; }

    uint32_t mgmtCount() const { return mgmt_count_; }
    uint32_t dataCount() const { return data_count_; }
    uint32_t eapolCount() const { return eapol_count_; }
    uint32_t beaconCount() const { return beacon_count_; }

    void setFrameCallback(FrameCallback cb) { frame_cb_ = std::move(cb); }
    void setHandshakeCallback(HandshakeCallback cb) { handshake_cb_ = std::move(cb); }
    void setApCallback(ApCallback cb) { ap_cb_ = std::move(cb); }
    void setClientCallback(ClientCallback cb) { client_cb_ = std::move(cb); }

private:
    static void promiscuousCallback(void* buf, wifi_promiscuous_pkt_type_t type);

    void handleMgmt(const uint8_t* frame, uint16_t len, int8_t rssi,
                    uint8_t channel);
    void handleData(const uint8_t* frame, uint16_t len, int8_t rssi,
                    uint8_t channel);
    void parseBeacon(const uint8_t* frame, uint16_t len, int8_t rssi,
                     uint8_t channel);
    void inspectEapol(const uint8_t* frame, uint16_t len, uint8_t channel,
                      int8_t rssi);
    static bool findPmkid(const uint8_t* key_data, uint16_t key_data_len,
                          uint8_t out_pmkid[16]);

    static WifiScanner* instance_;

    bool initialized_ = false;
    volatile bool running_ = false;
    uint8_t channel_ = 1;

    volatile uint32_t mgmt_count_ = 0;
    volatile uint32_t data_count_ = 0;
    volatile uint32_t eapol_count_ = 0;
    volatile uint32_t beacon_count_ = 0;

    FrameCallback frame_cb_;
    HandshakeCallback handshake_cb_;
    ApCallback ap_cb_;
    ClientCallback client_cb_;
};
