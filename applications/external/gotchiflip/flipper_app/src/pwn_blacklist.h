#pragma once

#include <furi.h>
#include <stdbool.h>
#include <stdint.h>

#define PWN_BL_MAX       32
#define PWN_BL_BSSID_LEN 18 // "aa:bb:cc:dd:ee:ff"
#define PWN_BL_SSID_LEN  33

#define PWN_BLACKLIST_PATH "/ext/apps_data/gotchiflip/blacklist.txt"
#define PWN_DATA_DIR       "/ext/apps_data/gotchiflip"

typedef struct PwnBlacklist PwnBlacklist;

PwnBlacklist* pwn_blacklist_alloc(void);
void pwn_blacklist_free(PwnBlacklist* bl);

// Load from SD. Creates directory if missing.
bool pwn_blacklist_load(PwnBlacklist* bl);
// Save to SD.
bool pwn_blacklist_save(PwnBlacklist* bl);

bool pwn_blacklist_contains(PwnBlacklist* bl, const char* bssid);
// Returns true if added (false if full or duplicate). `ssid` may be NULL.
bool pwn_blacklist_add(PwnBlacklist* bl, const char* bssid, const char* ssid);
// Returns true if removed.
bool pwn_blacklist_remove(PwnBlacklist* bl, const char* bssid);
void pwn_blacklist_clear(PwnBlacklist* bl);

uint8_t pwn_blacklist_count(PwnBlacklist* bl);
const char* pwn_blacklist_at(PwnBlacklist* bl, uint8_t index);
// SSID for display; empty string if unknown.
const char* pwn_blacklist_ssid_at(PwnBlacklist* bl, uint8_t index);
