#ifndef GHOST_PHANTOM_H
#define GHOST_PHANTOM_H

/*
 * Phantom Radio — Native 2.4 GHz Consumer Gadget & Micro-Drone Protocols on nRF24L01+
 *
 * Temporarily reconfigures the nRF24L01+ to talk directly to common off-the-shelf 2.4 GHz
 * non-WiFi/non-BLE gadgets (XN297 micro-drones, MiLight/MiBoxer bulbs, raw 2.4GHz sniffer),
 * and provides a clean restore helper to jump straight back to GhostPager FHSS mode.
 */

#include "ghost_nrf24.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Saved nRF24 radio state so Phantom Radio cleanly restores GhostPager when done */
typedef struct {
    uint8_t addr[5];
    uint8_t channel;
    ghost_data_rate_t rate;
    ghost_tx_power_t power;
} ghost_radio_snapshot_t;

void ghost_phantom_save(const ghost_nrf24_t* dev, ghost_radio_snapshot_t* snap);
void ghost_phantom_restore(ghost_nrf24_t* dev, const ghost_radio_snapshot_t* snap);

/* XN297 whitening + CRC-16-CCITT (used by Bayang, Syma, H8 Mini, CX-10 micro-drones) */
uint16_t ghost_xn297_crc16(const uint8_t* data, size_t len);
void ghost_xn297_build_packet(
    const uint8_t addr[5],
    const uint8_t* payload,
    size_t payload_len,
    uint8_t* out_packet,
    size_t* out_len);

/* Bayang micro-drone control packet (throttle/yaw/pitch/roll: 0..1023, center=512) */
typedef struct {
    uint8_t tx_id[4];
    uint16_t throttle; /* 0..1023 */
    uint16_t yaw; /* 0..1023 */
    uint16_t pitch; /* 0..1023 */
    uint16_t roll; /* 0..1023 */
    bool bind;
    bool flip;
    bool headless;
} ghost_bayang_ctrl_t;

bool ghost_phantom_send_bayang(
    ghost_nrf24_t* dev,
    const ghost_bayang_ctrl_t* ctrl,
    uint8_t hop_step);

/* MiLight / MiBoxer RGBW 2.4 GHz smart bulb commands */
typedef enum {
    GHOST_MILIGHT_ALL_ON = 0x01,
    GHOST_MILIGHT_ALL_OFF = 0x02,
    GHOST_MILIGHT_COLOR = 0x0F,
    GHOST_MILIGHT_BRIGHT = 0x0E,
    GHOST_MILIGHT_DISCO = 0x0D,
    GHOST_MILIGHT_WHITE_ALL = 0x11,
} ghost_milight_cmd_t;

bool ghost_phantom_send_milight(
    ghost_nrf24_t* dev,
    uint16_t remote_id,
    uint8_t hue,
    uint8_t brightness,
    ghost_milight_cmd_t cmd,
    uint8_t seq);

/* Travis Goodspeed pseudo-promiscuous 2.4 GHz raw packet sniffer (2-byte 0x00AA/0x0055 sync) */
void ghost_phantom_sniffer_enter(
    ghost_nrf24_t* dev,
    uint8_t channel,
    ghost_data_rate_t rate,
    bool sync_55);
bool ghost_phantom_sniffer_poll(ghost_nrf24_t* dev, uint8_t out_raw[32]);

#ifdef __cplusplus
}
#endif

#endif /* GHOST_PHANTOM_H */
