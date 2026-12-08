#pragma once

#include <furi.h>
#include <stdint.h>

#define PWN_LOG_LINE_LEN 64
#define PWN_LOG_DEPTH    32
#define PWN_AP_MAX       32
#define PWN_BL_MAX       32
#define PWN_SSID_MAX     33

typedef enum {
    PwnMoodUnknown = 0,
    PwnMoodBored,
    PwnMoodLonely,
    PwnMoodHappy,
    PwnMoodExcited,
    PwnMoodAngry,
    PwnMoodSleeping,
} PwnMood;

typedef enum {
    PwnModeIdle = 0,
    PwnModeAutoPassive,
    PwnModeAutoActive,
    PwnModeManualAttack,
} PwnMode;

typedef struct {
    char bssid[18]; // "aa:bb:cc:dd:ee:ff"
    char ssid[PWN_SSID_MAX];
    uint8_t channel;
    int8_t rssi;
    char security[12]; // open/wep/wpa/wpa2/wpa3/wpa2/wpa3
    uint8_t clients;
    bool captured; // HS or PMKID seen
    bool has_hs; // valid 4-way (M1+M2) captured
    bool has_pmkid; // PMKID captured
    uint32_t last_seen_tick;
} PwnApEntry;

// Shared between the UART/protocol thread, the GUI thread and the timer.
// Always access under mutex (except where noted).
typedef struct {
    FuriMutex* mutex;

    // Link
    bool link_ok;
    uint32_t last_rx_tick;

    // ESP status mirror
    uint8_t channel;
    bool scanning;
    PwnMode mode;
    bool strict_mode;
    bool armed;
    uint16_t arm_ttl;
    char attack_target[18]; // BSSID or "-"
    int16_t rssi;
    PwnMood mood;
    char face[12];

    // Counters
    uint32_t handshakes;
    uint32_t pmkids;
    uint32_t deauths;
    uint32_t dropped;
    uint32_t oversize;
    uint32_t txq;
    uint32_t bl_count_esp; // ESP-side blacklist count
    uint32_t data_frames;
    uint32_t eapol_frames;

    // AP list
    PwnApEntry aps[PWN_AP_MAX];
    uint8_t ap_count;

    // Log (ring buffer, written under mutex)
    char log[PWN_LOG_DEPTH][PWN_LOG_LINE_LEN];
    uint8_t log_head;
    uint8_t log_count;
} PwnState;

PwnState* pwn_state_alloc(void);
void pwn_state_free(PwnState* state);

void pwn_state_lock(PwnState* state);
void pwn_state_unlock(PwnState* state);

void pwn_state_add_log(PwnState* state, const char* fmt, ...);

// AP management (caller must hold mutex)
void pwn_state_update_ap(
    PwnState* state,
    const char* bssid,
    const char* ssid,
    uint8_t ch,
    int8_t rssi,
    const char* sec,
    uint8_t clients);
void pwn_state_age_aps(PwnState* state, uint32_t now_tick, uint32_t timeout_ms);
void pwn_state_clear_aps(PwnState* state);
// Sort APs by RSSI descending. Returns ap_count.
uint8_t pwn_state_sort_aps_by_rssi(PwnState* state);

// Mark AP as having captured HS/PMKID
void pwn_state_mark_captured(PwnState* state, const char* bssid);
void pwn_state_mark_hs(PwnState* state, const char* bssid);
void pwn_state_mark_pmkid(PwnState* state, const char* bssid);
// Remove AP by BSSID (for blacklist)
void pwn_state_remove_ap(PwnState* state, const char* bssid);

const char* pwn_mood_name(PwnMood mood);
const char* pwn_mood_face(PwnMood mood);
const char* pwn_mode_name(PwnMode mode);
