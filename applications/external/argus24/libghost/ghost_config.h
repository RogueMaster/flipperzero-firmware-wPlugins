#ifndef GHOST_CONFIG_H
#define GHOST_CONFIG_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Protocol constants */
#define GHOST_PROTO_VERSION      1u
#define GHOST_FRAME_SIZE         32u
#define GHOST_HEADER_SIZE        8u
#define GHOST_CIPHER_SIZE        20u
#define GHOST_TAG_SIZE           4u
#define GHOST_FRAG_DATA_MAX      19u  /* 1 byte length + 19 bytes payload = 20 */

#define GHOST_MAX_FRAGS          12u
#define GHOST_MAX_MSG_LEN        (GHOST_MAX_FRAGS * GHOST_FRAG_DATA_MAX) /* 228 bytes */

/* Pocket Fax 1-bit image constants (native Flipper Zero 128x64 resolution) */
#define GHOST_FAX_WIDTH          128u
#define GHOST_FAX_HEIGHT         64u
#define GHOST_FAX_BYTES          1024u /* 128 * 64 / 8 */
#define GHOST_FAX_CHUNK_DATA     16u   /* [fax_id(1B), chunk_idx(1B), flags(1B), data(16B)] = 19B */
#define GHOST_FAX_TOTAL_CHUNKS   64u   /* 64 * 16 = 1024 bytes exact */

/* FHSS channel bounds: strictly inside worldwide 2.400 - 2.4835 GHz ISM band */
#define GHOST_HOP_COUNT          16u
#define GHOST_ISM_MIN_CH         2u   /* 2402 MHz */
#define GHOST_ISM_MAX_CH         80u  /* 2480 MHz */
#define GHOST_DEFAULT_DWELL_MS   80u  /* RX slow-hop dwell time */

/* Node addressing */
#define GHOST_ADDR_RESERVED      0x00u
#define GHOST_ADDR_BROADCAST     0xFFu

/* Replay & reassembly cache sizing (RAM-friendly for Flipper Zero) */
#define GHOST_REPLAY_CACHE_SIZE  32u
#define GHOST_REASM_SLOTS        4u
#define GHOST_REASM_TIMEOUT_MS   3000u

/* Device types */
typedef enum {
    GHOST_DEV_UNKNOWN        = 0,
    GHOST_DEV_FLIPPER        = 1,
    GHOST_DEV_CARDPUTER_ADV  = 2,
    GHOST_DEV_CARDPUTER_ZERO = 3,
    GHOST_DEV_HOST_SIM       = 4,
} ghost_device_kind_t;

/* Capability bitmask advertised in beacons */
typedef enum {
    GHOST_CAP_TEXT_CHAT   = (1u << 0),
    GHOST_CAP_AIRBRIDGE   = (1u << 1),
    GHOST_CAP_IR_TX       = (1u << 2),
    GHOST_CAP_SUBGHZ_TX   = (1u << 3),
    GHOST_CAP_HID_BRIDGE  = (1u << 4),
    GHOST_CAP_PTT_VOICE   = (1u << 5),
    GHOST_CAP_DEADDROP    = (1u << 6),
    GHOST_CAP_CAMERA_FAX  = (1u << 7),
    GHOST_CAP_AIRSYNTH    = (1u << 8),
    GHOST_CAP_PHANTOM_RF  = (1u << 9),
} ghost_cap_flags_t;

/* Message types (4-bit field, 0..15) */
typedef enum {
    GHOST_MSG_CHAT           = 0x0u,
    GHOST_MSG_ACK            = 0x1u,
    GHOST_MSG_BEACON         = 0x2u,
    GHOST_MSG_AIRBRIDGE_CMD  = 0x3u,
    GHOST_MSG_AIRBRIDGE_RESP = 0x4u,
    GHOST_MSG_VOICE_ADPCM    = 0x5u,
    GHOST_MSG_DEADDROP_SYNC  = 0x6u,
    GHOST_MSG_FAX_CHUNK      = 0x7u,
    GHOST_MSG_SYNTH          = 0x8u,
    GHOST_MSG_STREETPASS     = 0x9u,
} ghost_msg_type_t;

/* Frame flags (4-bit field) */
typedef enum {
    GHOST_FLAG_NONE       = 0x0u,
    GHOST_FLAG_MORE_FRAGS = 0x1u,
    GHOST_FLAG_NEED_ACK   = 0x2u,
    GHOST_FLAG_BROADCAST  = 0x4u,
    GHOST_FLAG_URGENT     = 0x8u,
} ghost_frame_flags_t;

/* AirBridge remote hardware subsystems */
typedef enum {
    GHOST_AB_ALERT     = 0x00u, /* Vibro / LED / Buzzer ping */
    GHOST_AB_IR_TX     = 0x01u, /* NEC IR TX: args=[addr_lo, addr_hi, cmd_lo, cmd_hi] */
    GHOST_AB_SUBGHZ_TX = 0x02u, /* Sub-GHz ISM OOK pulse test: args=[freq_slot, duration_10ms] */
    GHOST_AB_GPIO_SET  = 0x03u, /* Toggle spare GPIO: action_id=pin(0:PC0,1:PC1), args[0]=0/1 */
    GHOST_AB_HID_KEY   = 0x04u, /* USB HID: action_id=0(mouse dx,dy,btn) | 1(ascii text) */
    GHOST_AB_SYS_INFO  = 0x05u, /* Battery / device telemetry */
} ghost_airbridge_subsys_t;

typedef enum {
    GHOST_AB_OK            = 0x00u,
    GHOST_AB_ERR_UNSUP     = 0x01u,
    GHOST_AB_ERR_ARGS      = 0x02u,
    GHOST_AB_ERR_DISABLED  = 0x03u,
    GHOST_AB_ERR_BUSY      = 0x04u,
} ghost_airbridge_status_t;

#ifdef __cplusplus
}
#endif

#endif /* GHOST_CONFIG_H */
