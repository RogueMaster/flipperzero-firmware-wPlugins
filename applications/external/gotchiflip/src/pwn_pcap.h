#pragma once

#include <furi.h>
#include <stdint.h>
#include <stdbool.h>

#define PWN_PCAP_DIR                   "/ext/apps_data/gotchiflip/pcap"
#define PWN_PCAP_QUEUE_DEPTH           16
#define PWN_PCAP_FRAME_MAX             512
#define PWN_PCAP_ROTATE_SIZE           (64 * 1024 * 1024) // 64 MB
#define PWN_PCAP_FLUSH_INTERVAL_FRAMES 16
#define PWN_PCAP_FLUSH_INTERVAL_MS     1000

typedef struct PwnPcap PwnPcap;

PwnPcap* pwn_pcap_alloc(void);
void pwn_pcap_free(PwnPcap* pcap);

// Start recording: creates a new PCAP file on SD.
// Returns false on SD error.
bool pwn_pcap_start(PwnPcap* pcap);
// Stop recording: flush and close file.
void pwn_pcap_stop(PwnPcap* pcap);
bool pwn_pcap_is_recording(PwnPcap* pcap);

// Enqueue a frame for writing. Non-blocking; returns false if queue full.
// ts_ms: ESP32 uptime in ms. channel: WiFi channel. rssi: dBm.
// raw_data: raw 802.11 frame (base64 decoded). raw_len: length.
bool pwn_pcap_enqueue(
    PwnPcap* pcap,
    uint32_t ts_ms,
    uint8_t channel,
    int8_t rssi,
    const uint8_t* raw_data,
    uint16_t raw_len);
// Set the target name (SSID) used in the filename.
// Must be called before pwn_pcap_start() to affect the new file.
void pwn_pcap_set_target(PwnPcap* pcap, const char* name);
