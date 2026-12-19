#pragma once

#include "pmkid_report.h"
#include "scan_gate.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define G5_SESSION_ID_MAX 32
#define G5_AUDIT_BASENAME_MAX 64
#define G5_CAPTURE_SCHEMA "5ghost.capture.v1"
#define G5_AUDIT_SCHEMA "5ghost.audit.v1"

typedef enum {
    G5AuditFileCapturePcap = 0,
    G5AuditFileCaptureJson,
    G5AuditFilePmkid22000,
    G5AuditFilePmkidJson,
    G5AuditFileAuditJson,
} G5AuditFileKind;

typedef enum {
    G5AuditPathNone = 0,
    G5AuditPathHs,
    G5AuditPathPmkid,
} G5AuditPath;

typedef enum {
    G5AuditResultNone = 0,
    G5AuditResultComplete,
    G5AuditResultPartial,
    G5AuditResultUnsupported,
    G5AuditResultTimeout,
    G5AuditResultBlocked,
} G5AuditResult;

typedef struct {
    const char* session_id;
    const char* ssid;
    const char* bssid;
    int channel;
    const char* fw_version;
    const char* fw_caps;
    const char* result;
    const char* essid_hex;
    const char* pmkid_hex;
    const char* reason;
    bool have_22000;
} G5PmkidJsonIn;

typedef struct {
    const char* session_id;
    const char* ssid;
    const char* bssid;
    int channel;
    int pmf;
    const char* fw_version;
    const char* fw_caps;
    G5AuditPath path;
    G5AuditResult result;
    bool have_capture_pcap;
    bool have_capture_json;
    bool have_pmkid_22000;
    bool have_pmkid_json;
} G5AuditJsonIn;

bool g5_session_id_valid(const char* session_id);

size_t g5_session_format_id(
    char* out,
    size_t cap,
    unsigned year,
    unsigned month,
    unsigned day,
    unsigned hour,
    unsigned minute,
    unsigned second,
    uint32_t tick);

size_t g5_audit_basename(
    G5AuditFileKind kind,
    const char* session_id,
    char* out,
    size_t cap);

size_t g5_audit_join_path(
    const char* dir,
    const char* basename,
    char* out,
    size_t cap);

/* Pass file: <data_dir>/<scan_session_id>/<kind>_<file_session_id>.ext
 * scan_session_id and file_session_id are different. An invalid scan id
 * returns 0 so the caller cannot treat the capture as Complete. */
size_t g5_audit_capture_path(
    const char* data_dir,
    const char* scan_session_id,
    G5AuditFileKind kind,
    const char* file_session_id,
    char* out,
    size_t cap);

const char* g5_audit_path_name(G5AuditPath path);
const char* g5_audit_result_name(G5AuditResult result);

typedef struct {
    bool (*session_id_valid)(const char* session_id);
    bool (*json_escape)(const char* in, char* out, size_t cap, size_t* out_len);
    size_t (*audit_basename)(G5AuditFileKind kind, const char* session_id, char* out, size_t cap);
} G5AuditJsonOps;

size_t g5_audit_build_pmkid_json(const G5PmkidJsonIn* in, char* out, size_t cap);
size_t g5_audit_build_pmkid_json_ex(
    const G5PmkidJsonIn* in,
    bool tx_ch_ok,
    const G5AuditJsonOps* ops,
    char* out,
    size_t cap);
size_t g5_audit_build_audit_json(const G5AuditJsonIn* in, char* out, size_t cap);
size_t g5_audit_build_audit_json_ex(
    const G5AuditJsonIn* in,
    bool tx_ch_ok,
    const G5AuditJsonOps* ops,
    char* out,
    size_t cap);

typedef enum {
    G5AuditNextStop = 0,
    G5AuditNextStascan,
    G5AuditNextCapture,
    G5AuditNextPmkid,
} G5AuditNext;

typedef struct {
    bool listap_ok;
    int channel;
    int pmf;
    bool stascan_done;
    bool stascan_timed_out;
    int sta_count;
    bool is_eap;
} G5AuditFacts;

typedef struct {
    G5AuditNext next;
    G5AuditPath path;
    G5AuditResult result;
} G5AuditDecision;

/* Channel capability against the fixed 22-channel base. 12/13 and 149–165 stay
 * in that base. DFS stays receive-only. A region may delete base channels;
 * g5_ch_cap does not apply that filter. */
typedef enum {
    G5ChUnknown = 0,
    G5ChDriverUnsupported,
    G5ChDfsRestricted,
    G5ChActiveTx,
    G5ChActiveTxUnscoped,
} G5ChCap;

/* Match firmware g5_region_t in channels.h. A negative region means LAB. */
typedef enum {
    G5AuditRegionLab = 0,
    G5AuditRegionUs = 1,
    G5AuditRegionEu = 2,
    G5AuditRegionJp = 3,
} G5AuditRegion;

G5ChCap g5_ch_cap(int ch);
/* No region: LAB, same result as the base table. */
bool g5_audit_valid_tx_ch(int ch);
/* region < 0 is LAB. Unknown ids grant nothing. Never adds a channel. */
bool g5_audit_valid_tx_ch_for(int ch, int region);
/* Center-button label, or NULL when transmit is allowed. Max 7 characters. */
const char* g5_ch_block_button(G5ChCap cap);
const char* g5_ch_block_header(G5ChCap cap);
/* Fits hs_error[24] / pmkid reason[24]. */
const char* g5_ch_block_short(G5ChCap cap);
void g5_ch_block_message(G5ChCap cap, int ch, char* out, size_t n);
G5AuditDecision g5_audit_decide(const G5AuditFacts* facts);
G5AuditDecision g5_audit_decide_ex(const G5AuditFacts* facts, bool tx_ch_ok);
const char* g5_audit_next_name(G5AuditNext next);
const char* g5_audit_result_label(G5AuditResult result);
const char* g5_audit_tx_verb(G5AuditNext next);
G5AuditResult g5_audit_map_hs(bool quality_valid, bool have_pcap, bool have_json);
G5AuditResult g5_audit_map_pmkid(
    G5PmkidState state,
    const char* reason,
    bool have_22000,
    bool have_json);

typedef struct {
    uint16_t step;
    uint16_t total;
    uint8_t ch;
    uint16_t aps;
} G5ScanProg;

typedef struct {
    uint8_t ht;
    int8_t off;
    char cc[4];
    uint8_t wifi_gen; /* 0 unk, 4 WiFi 4, 5 WiFi 5, 6 WiFi 6 */
    uint16_t bw;      /* 0, 20, 40, 80, or 160 MHz */
    bool eap;         /* 802.1X Enterprise (No PSK) */
    bool wps;         /* Vendor WPS IE present */
} G5ApxInfo;

/* Parse "SCANPROG:<step>/<total>|ch=<ch>|aps=<n>". Strict, host-callable. */
bool g5_parse_scanprog(const char* line, G5ScanProg* out);

/* Parse legacy (4-field) or V3 (9-field) "APX:<idx>|ht=...|off=...|cc=...|gen=...|bw=...|eap=...|wps=...". */
bool g5_parse_apx(const char* line, int* idx_out, G5ApxInfo* out);

/* Format AP PHY/generation tag for 128x64 UI (e.g., "WiFi 6 80MHz", "WiFi 5", "HT40+"). */
size_t g5_format_ap_phy_tag(
    uint8_t wifi_gen,
    uint16_t bw,
    uint8_t ht,
    int8_t off,
    bool compact,
    char* out,
    size_t cap);
