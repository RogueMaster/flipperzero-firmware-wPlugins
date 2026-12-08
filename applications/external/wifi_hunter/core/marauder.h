/* Parsing of ESP32 Marauder serial output (checked against Marauder v1.21.1).
 * Pure C, no Flipper SDK, so it can be unit-tested on the host. */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define MR_LINE_MAX  128
#define MR_ESSID_MAX 33

/* Splits a byte stream into lines. Strips \r, drops empty lines and a leading "> " prompt, and cuts
 * lines longer than MR_LINE_MAX - 1 (the rest of an overlong line is dropped). */
typedef void (*MrLineCallback)(const char* line, void* ctx);
typedef struct {
    char buf[MR_LINE_MAX];
    size_t len;
    bool overflow;
} MrLineBuf;
void mr_linebuf_reset(MrLineBuf* lb);
void mr_linebuf_feed(MrLineBuf* lb, const uint8_t* data, size_t len, MrLineCallback cb, void* ctx);

/* foxhunt: "<name> RSSI: -44" (one line per frame from the target) */
typedef struct {
    char name[MR_ESSID_MAX];
    int rssi;
} MrFoxhunt;
bool mr_parse_foxhunt(const char* line, MrFoxhunt* out);

/* sniffbeacon: "-65 Ch: 1 44:aa:bb:cc:dd:64 ESSID: MIWIFI_Ab12"
 * (one line per beacon frame; carries BSSID, channel, RSSI and SSID at once) */
typedef struct {
    int rssi;
    int ch;
    uint8_t bssid[6];
    char essid[MR_ESSID_MAX];
} MrBeacon;
bool mr_parse_beacon(const char* line, MrBeacon* out);
/* scanall prints the same line for each new network, plus two beacon-interval
 * bytes: "-78 Ch: 9 aa:bb:cc:dd:ee:ff ESSID: Casa 11 05 ". Hidden networks
 * print their BSSID as the name. */
bool mr_parse_scan_ap(const char* line, MrBeacon* out);
/* scanall station lines: "2: sta: <sta> -> ap: <ap>" or "2: ap: <ap> -> sta: <sta>" */
bool mr_parse_scan_sta(const char* line, uint8_t sta[6], uint8_t ap[6]);

/* info -a <index>: a block of "  Key: value" lines. Feed each line to
 * mr_parse_info_line, which fills the matching field and returns true when the
 * line is a recognised field. The block starts at the ESSID line (first_field). */
typedef struct {
    char essid[MR_ESSID_MAX];
    uint8_t bssid[6];
    bool has_bssid;
    int ch;
    int rssi;
    int frames;
    int stations;
    char security[12]; /* "WPA2", "WPA3", "WPA", "WEP", "Open"/"" */
    char brand[20]; /* maker name Marauder knows, often "" */
    bool first_field; /* set when this line was the ESSID line (block start) */
} MrApInfo;
bool mr_parse_info_line(const char* line, MrApInfo* out);

/* sniffdeauth: "-61 Ch: 6 A4:9D:12:F0:1B:6C -> FF:FF:FF:FF:FF:FF" */
typedef struct {
    int rssi;
    int ch;
    uint8_t src[6];
    uint8_t dst[6];
} MrDeauth;
bool mr_parse_deauth(const char* line, MrDeauth* out);

/* list -a: "[0][CH:6] MOVISTAR_0A1B -48" with optional " (selected)" */
typedef struct {
    int index;
    int ch;
    char essid[MR_ESSID_MAX];
    int rssi;
    bool selected;
} MrAp;
bool mr_parse_ap(const char* line, MrAp* out);

/* list -c: an AP header "[3] Casa -55:" followed by "  [7] aa:bb:cc:dd:ee:ff" */
bool mr_parse_sta_header(const char* line, int* ap_index);
bool mr_parse_sta(const char* line, int* sta_index, uint8_t mac[6], bool* selected);

/* sniffpinescan: "MAC: <mac> CH: 6 RSSI: -50 DET: SUSP_OUI SSID: <name>"
 * sniffmultissid: "MAC: <mac> CH: 6 RSSI: -50 SSIDs: 5 SSID: <name>"
 * One parser for both; det is "" and ssids 0 when absent. */
typedef struct {
    uint8_t mac[6];
    int ch;
    int rssi;
    int ssids;
    char det[14];
    char ssid[MR_ESSID_MAX];
} MrSuspect;
bool mr_parse_suspect(const char* line, MrSuspect* out);

/* sniffsae: "<src> -> <dst>[ ACT: ..][ Frame Len: n]" (no signal value) */
bool mr_parse_sae(const char* line, uint8_t src[6], uint8_t dst[6]);

/* sniffpwn: "Name: <name>" then "Pwnd #: <n>". Only valid while sniffpwn runs
 * ("Name:" also shows in the settings listing). */
bool mr_parse_pwn_name(const char* line, char name[MR_ESSID_MAX]);
bool mr_parse_pwn_count(const char* line, int* count);

/* settings listing: "Name: ChanHop" is followed (two lines later) by "Value: true". */
bool mr_parse_setting_value(const char* line, bool* value);

/* "A4:9D:12:F0:1B:6C" -> bytes. Upper or lower case. */
bool mr_parse_mac(const char* s, uint8_t mac[6]);
bool mr_mac_is_broadcast(const uint8_t mac[6]);
/* Locally administered bit set: a randomised address (most modern phones). */
bool mr_mac_is_random(const uint8_t mac[6]);
