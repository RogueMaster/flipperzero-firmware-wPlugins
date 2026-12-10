#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define WIIM_BT_KEYS_MAGIC          (0x18U)
#define WIIM_BT_KEYS_MAX_VERSION    (1U)
#define WIIM_BT_KEYS_MIN_V1_PAYLOAD (32U)
#define WIIM_BT_KEYS_EMPTY_PAYLOAD  (36U)
#define WIIM_BT_KEYS_CCCD_PAYLOAD   (200U)

#define WIIM_PEER_STORAGE_MAGIC           (0x57U)
#define WIIM_PEER_STORAGE_VERSION_V1      (1U)
#define WIIM_PEER_STORAGE_VERSION         (2U)
#define WIIM_PEER_FLAG_TIMEOUT_EXIT       (1U << 0)
/* Bit 1 (0x02) is a deprecated legacy flag normalized away on load. */
#define WIIM_PEER_FLAG_BOND_LOST_FALLBACK (1U << 2)
#define WIIM_PEER_FLAGS_MASK              (WIIM_PEER_FLAG_TIMEOUT_EXIT | WIIM_PEER_FLAG_BOND_LOST_FALLBACK)

/* Offset 10 (ui_prefs, former reserved[0]): zero-migration v2 preferences */
#define WIIM_PEER_PREF_PRESET_BANK_HIGH (1U << 0)
#define WIIM_PEER_PREFS_MASK            (WIIM_PEER_PREF_PRESET_BANK_HIGH)

typedef enum {
    WiimAutoSleep45s = 0, /* Default (on-disk 0): 45 s Sleeping / 90 s Deep Sleep */
    WiimAutoSleep15s = 1, /* Fast:                15 s Sleeping / 45 s Deep Sleep */
    WiimAutoSleep2m = 2, /* Relaxed:            120 s Sleeping / 180 s Deep Sleep */
    WiimAutoSleep5m = 3, /* Desk:               300 s Sleeping / 300 s Deep Sleep */
    WiimAutoSleepOff = 4, /* Disabled:             0 s (manual Sleep Now still works) */
    WiimAutoSleepCount = 5,
} WiimAutoSleepPreset;

typedef struct {
    uint32_t connected_ms;
    uint32_t disconnected_ms;
} WiimAutoSleepTiming;

typedef struct {
    uint8_t addr_type; /* [0]    0x00=Public, 0x01=Random */
    uint8_t addr[6]; /* [1..6] Peer BD_ADDR (LSB-first wire order, MSB = addr[5]) */
    uint8_t has_addr; /* [7]    0 or 1 */
    uint8_t flags; /* [8]    WIIM_PEER_FLAG_TIMEOUT_EXIT | WIIM_PEER_FLAG_BOND_LOST_FALLBACK */
    uint8_t auto_sleep_preset; /* [9]    WiimAutoSleepPreset (0 = 45s default) */
    uint8_t ui_prefs; /* [10]   Former reserved[0]: bit 0 = preset_bank_high */
    uint8_t reserved; /* [11]   Former reserved[1]: zeroed on load & save */
} WiimPeerRecord;

_Static_assert(sizeof(WiimPeerRecord) == 12U, "WiimPeerRecord must be 12 bytes");
_Static_assert(
    offsetof(WiimPeerRecord, auto_sleep_preset) == 9U,
    "auto_sleep_preset must stay at offset 9");
_Static_assert(
    offsetof(WiimPeerRecord, ui_prefs) == 10U,
    "ui_prefs must occupy former reserved[0] at offset 10");
_Static_assert(offsetof(WiimPeerRecord, reserved) == 11U, "reserved must stay at offset 11");

typedef struct {
    bool valid;
    bool needs_clean_store;
    bool is_bonded;
    bool has_persisted_cccds;
    bool future_version;
} WiimKeysProbeResult;

typedef struct {
    bool bond_lost_fallback;
    bool preset_bank_high;
    bool need_persist;
    WiimAutoSleepPreset auto_sleep_preset;
} WiimPeerNormalizeResult;

typedef struct {
    bool preserve_bond;
    bool clear_persisted_cccds;
    bool need_persist;
} WiimPeerFallbackResult;

bool wiim_peer_addr_is_rpa(uint8_t addr_type, const uint8_t addr[6]);

bool wiim_peer_should_suppress_connect(
    bool timeout_exit_enabled,
    bool expected_valid,
    uint8_t expected_addr_type,
    const uint8_t expected_addr[6],
    uint8_t peer_addr_type,
    const uint8_t peer_addr[6]);

bool wiim_peer_should_arm_timeout_exit(
    bool is_bonded,
    bool has_persisted_cccds,
    bool bond_lost_fallback,
    bool numeric_compare_fallback);

WiimKeysProbeResult wiim_peer_classify_keys_metadata(
    bool meta_ok,
    uint8_t magic,
    uint8_t version,
    size_t payload_size);

WiimPeerNormalizeResult wiim_peer_normalize_v2(
    WiimPeerRecord* record,
    bool is_bonded,
    bool needs_clean_store,
    bool keys_stat_error);

WiimPeerNormalizeResult
    wiim_peer_upgrade_v1_to_v2(const WiimPeerRecord* v1_record, WiimPeerRecord* v2_out);

WiimPeerFallbackResult wiim_peer_eval_corrupt_or_unknown(
    bool meta_ok,
    uint8_t magic,
    uint8_t version,
    bool is_bonded,
    bool keys_stat_error);

void wiim_peer_init_defaults(
    WiimPeerRecord* record,
    WiimAutoSleepPreset saved_auto_sleep,
    bool saved_bank_high);

bool wiim_peer_bank_pref_differs(const WiimPeerRecord* record, bool bank_high);
void wiim_peer_set_bank_pref(WiimPeerRecord* record, bool bank_high);

WiimAutoSleepTiming wiim_peer_auto_sleep_timing(WiimAutoSleepPreset preset);
WiimAutoSleepPreset wiim_peer_step_auto_sleep(WiimAutoSleepPreset current, int8_t delta);

#ifdef __cplusplus
}
#endif
