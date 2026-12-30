// SPDX-License-Identifier: AGPL-3.0-only
// Copyright © 2026 Jmaxxz

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define RADIORA_DEFAULT_FREQ_HZ  418026000u
#define RADIORA_MAX_TIMINGS      1024u
#define RADIORA_SUB_DIR          "/ext/subghz/radiosol418"
#define RADIORA_SUB_GEN_DIR      "/ext/subghz/radiosol418/gen"
#define RADIORA_DATA_DIR         "/ext/apps_data/radiosol418"
#define RADIORA_SETTINGS_PATH    "/ext/apps_data/radiosol418/settings.cfg"
#define RADIORA_DEVICES_PATH     "/ext/apps_data/radiosol418/devices.cfg"
#define RADIORA_MAX_DEVICES      32u
#define RADIORA_MAX_HOUSES       8u
#define RADIORA_DEVICE_NAME_MAX  24u

typedef struct {
    uint8_t header[3];
    uint8_t payload[5];
    uint8_t freq_idx;
    bool observed_sequence;
} RadioRaSettings;

// High-rate CC1101 OOK Async preset for TX and .sub export.
// Format: (reg, val) pairs terminated by (0x00, 0x00), followed by 8-byte PATABLE.
extern const uint8_t radiora_cc1101_preset[];
extern const uint8_t radiora_cc1101_rx_preset[];
extern const char* const radiora_cc1101_preset_hex;

#define RADIORA_MAX_PKT_BYTES    20u

typedef struct {
    uint8_t bytes[RADIORA_MAX_PKT_BYTES];
    uint8_t len; // 3, 10, or 12 (decoded repeater status bitmap)
    uint8_t pkt_type;
    bool checksum_ok;
} RadioRaPacket;

typedef struct {
    char name[RADIORA_DEVICE_NAME_MAX];
    uint8_t house;
    uint8_t addr;
    bool is_btn;
    bool is_switch;     // True = relay switch (no dim scrubber), False = dimmer
    bool is_master;     // True = Master Control keypad (addr = master_id, e.g. 0x26)
    bool is_repeater;   // True = Repeater (addr = 0x07 Main, 0x17 Aux1, ...)
    uint8_t btn_pay[4]; // Pay[1..4] when is_btn == true
    uint8_t last_level; // Last known/sent linear level (0..255)
    bool state_known;   // True only after RX or TX in this session
} RadioRaDevice;

typedef struct {
    uint8_t house;
    char name[RADIORA_DEVICE_NAME_MAX];
} RadioRaHouse;

typedef struct {
    RadioRaDevice items[RADIORA_MAX_DEVICES];
    uint8_t count;
    RadioRaHouse houses[RADIORA_MAX_HOUSES];
    uint8_t house_count;
} RadioRaDeviceList;

// Streaming pulse-level decoder state machine
typedef enum {
    RadioRaDecIdle = 0,
    RadioRaDecPreOff1,
    RadioRaDecPreOn1,
    RadioRaDecPreOff8,
    RadioRaDecData,
} RadioRaDecState;

typedef struct {
    RadioRaDecState state;
    uint8_t chips[420];
    uint16_t chip_count;
} RadioRaDecoder;

typedef struct {
    int32_t timings[RADIORA_MAX_TIMINGS];
    size_t count;
} RadioRaTimingBuf;

// Checksum & packet builders
void radiora_compute_checksum(const uint8_t body[8], uint8_t* out_s2, uint8_t* out_s1);
bool radiora_verify_checksum(const uint8_t pkt[10]);

void radiora_build_packet(uint8_t out[10], const uint8_t header[3], const uint8_t payload[5]);

// Encoding to alternating +ON / -OFF microsecond timings
bool radiora_encode_packet(RadioRaTimingBuf* buf, const RadioRaPacket* pkt);
// Reproduce only the 09/19/29/39 sequence observed in the original captures.
bool radiora_encode_observed_sequence(
    RadioRaTimingBuf* buf,
    const uint8_t header[3],
    const uint8_t payload[5]);

// Streaming RX decoder
void radiora_decoder_reset(RadioRaDecoder* dec);
bool radiora_decoder_feed(RadioRaDecoder* dec, bool level, uint32_t duration_us, RadioRaPacket* out_pkt);

// Flipper .sub file export
bool radiora_save_sub_file(
    const char* filepath,
    const RadioRaTimingBuf* buf,
    uint32_t freq_hz);

// Persistent settings (/ext/apps_data/radiosol418/settings.cfg)
void radiora_settings_defaults(RadioRaSettings* s);
bool radiora_settings_load(RadioRaSettings* s);
bool radiora_settings_save(const RadioRaSettings* s);

// Map logical device index 0..31 to wire address (00..F0 for 0..15, 01..F1 for 16..31)
static inline uint8_t radiora_addr_from_id(uint8_t id) {
    return (uint8_t)(((id & 0x0Fu) << 4) | ((id >> 4) & 0x01u));
}

// Extract 32-bit ON and OFF bitmasks from a decoded repeater status-bitmap packet (pkt_type==7, len==12)
static inline bool radiora_packet_is_status_map(const RadioRaPacket* pkt) {
    return pkt && pkt->len == 12u && pkt->pkt_type == 7u && pkt->bytes[3] == 0x12u && pkt->checksum_ok;
}

static inline uint32_t radiora_status_map_on_mask(const RadioRaPacket* pkt) {
    return ((uint32_t)pkt->bytes[4]) | ((uint32_t)pkt->bytes[5] << 8) |
           ((uint32_t)pkt->bytes[6] << 16) | ((uint32_t)pkt->bytes[7] << 24);
}

static inline uint32_t radiora_status_map_off_mask(const RadioRaPacket* pkt) {
    return ((uint32_t)pkt->bytes[8]) | ((uint32_t)pkt->bytes[9] << 8) |
           ((uint32_t)pkt->bytes[10] << 16) | ((uint32_t)pkt->bytes[11] << 24);
}

// Persistent saved switches/dimmers (/ext/apps_data/radiora/devices.cfg)
bool radiora_devices_load(RadioRaDeviceList* list);
bool radiora_devices_save(const RadioRaDeviceList* list);
bool radiora_devices_upsert(RadioRaDeviceList* list, const RadioRaDevice* dev);
bool radiora_devices_remove(RadioRaDeviceList* list, uint8_t index);
void radiora_house_get_name(
    const RadioRaDeviceList* list,
    uint8_t house,
    char* out,
    size_t out_sz);
bool radiora_house_set_name(RadioRaDeviceList* list, uint8_t house, const char* name);
bool radiora_device_from_packet(const RadioRaPacket* pkt, const char* name, RadioRaDevice* out_dev);
bool radiora_device_build_command(
    const RadioRaDevice* dev,
    uint8_t linear_level,
    uint8_t out_header[3],
    uint8_t out_payload[5]);
bool radiora_device_build_timed_command(
    const RadioRaDevice* dev,
    bool is_delay,
    uint8_t seconds,
    uint8_t linear_level,
    uint8_t out_header[3],
    uint8_t out_payload[5]);
bool radiora_device_build_status_spoof(
    const RadioRaDevice* dev,
    uint8_t linear_level,
    uint8_t out_header[3],
    uint8_t out_payload[5]);
bool radiora_build_all_command(
    uint8_t house,
    bool turn_on,
    uint8_t out_header[3],
    uint8_t out_payload[5]);
bool radiora_build_lockout_command(
    uint8_t house,
    bool lock,
    uint8_t out_header[3],
    uint8_t out_payload[5]);
bool radiora_build_flash_command(
    uint8_t house,
    bool enable,
    uint8_t out_header[3],
    uint8_t out_payload[5]);
bool radiora_build_security_command(
    uint8_t house,
    bool flash_mode,
    bool enable,
    uint8_t out_header[3],
    uint8_t out_payload[5]);
bool radiora_build_master_button_command(
    uint8_t house,
    uint8_t master_id,
    uint8_t btn_zero_idx,
    bool turn_on,
    uint8_t out_header[3],
    uint8_t out_payload[5]);
bool radiora_build_master_raise_lower(
    uint8_t house,
    uint8_t master_id,
    uint8_t btn_zero_idx,
    bool raise,
    bool repeat,
    uint8_t out_header[3],
    uint8_t out_payload[5]);
bool radiora_build_master_led_command(
    uint8_t house,
    uint8_t target_master_id,
    uint8_t btn_zero_idx,
    bool led_on,
    uint8_t out_header[3],
    uint8_t out_payload[5]);
const RadioRaDevice* radiora_devices_find_for_packet(
    const RadioRaDeviceList* list,
    const RadioRaPacket* pkt);
bool radiora_devices_update_from_packet(
    RadioRaDeviceList* list,
    const RadioRaPacket* pkt);

typedef enum {
    RadioRaExportMastersOff = 0,
    RadioRaExportMastersOnOff,
    RadioRaExportMastersLeds,
    RadioRaExportMastersFull,
} RadioRaExportMastersMode;

typedef void (*RadioRaExportProgressCb)(uint32_t done, uint32_t total, void* context);

void radiora_sanitize_device_name(const char* src, char out[RADIORA_DEVICE_NAME_MAX]);
void radiora_sanitize_filename(const char* name, char* out, size_t out_size);
uint8_t radiora_devices_list_houses(
    const RadioRaDeviceList* list,
    uint8_t* out_houses,
    uint8_t max_houses);
uint32_t radiora_export_sub_tree_count(
    const RadioRaDeviceList* devices,
    size_t dim_pct_count,
    RadioRaExportMastersMode masters_mode);
bool radiora_export_sub_tree(
    const RadioRaDeviceList* devices,
    const uint8_t* dim_pcts,
    size_t dim_pct_count,
    RadioRaExportMastersMode masters_mode,
    uint32_t freq_hz,
    RadioRaTimingBuf* scratch_buf,
    uint32_t* files_written,
    RadioRaExportProgressCb progress_cb,
    void* progress_ctx);
