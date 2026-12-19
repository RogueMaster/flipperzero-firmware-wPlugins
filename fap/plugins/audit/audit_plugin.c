/*
 * 5Ghost WiFi Lab — Dynamic Audit / Handshake / PMKID Plugin
 * Loaded on-demand via PluginManager from APP_ASSETS_PATH("plugins/5ghost_plugin_audit.fal").
 * Owns Guided Audit (auditSelectScene, auditRunScene), Handshake (handshakeSelectScene,
 * handshakeCaptureScene), PMKID (pmkidSelectScene, pmkidCaptureScene), capture_quality,
 * pmkid_report, evidence_pack, and UART HS* / PMKID: parsing.
 * Resolves only firmware_api_interface and talks to host via G5PluginHost.
 */
#pragma GCC optimize("Os")
#include <datetime/datetime.h>
#include <flipper_application/flipper_application.h>
#include <furi.h>
#include <furi_hal.h>
#include <gui/modules/submenu.h>
#include <gui/modules/widget.h>
#include <storage/storage.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../capture_quality.h"
#include "../../evidence_pack.h"
#include "../../g5_plugin_api.h"
#include "../../pmkid_report.h"

#define AUDIT_TICK_MS       500u
#define AUDIT_CAPTURE_TICKS 30
#define GHOST_HS_BUF_MAX    9216u

enum {
    AUDIT_WAIT_NONE = 0,
    AUDIT_WAIT_LISTAP,
    AUDIT_WAIT_STASCAN,
    AUDIT_WAIT_CAPTURE,
};

typedef struct {
    const G5PluginHost* host;
    FuriTimer* timer;
    FuriMutex* hs_mutex;

    /* Guided Audit state */
    G5AuditNext audit_next;
    G5AuditPath audit_path;
    G5AuditResult audit_result;
    bool audit_done;
    char audit_ssid[36];
    char audit_bssid[18];
    int audit_channel;
    int audit_pmf;
    bool audit_is_eap;
    uint8_t audit_wifi_gen;
    uint16_t audit_bw;
    int audit_wait_ticks;
    int audit_wait_kind;
    char session_id[G5_SESSION_ID_MAX];

    /* Shared AP picker reuse flag (Handshake & PMKID Back -> picker) */
    bool ap_reuse;

    /* Handshake capture state (hs_rx_open, hs_buf, hs_decode, hs_buf_len, hs_quality,
     * hs_eapol_count, hs_reported_count, hs_buffer_complete, hs_have_beacon, hs_error
     * guarded by hs_mutex across UART worker & main thread). */
    bool hs_rx_open;
    uint8_t* hs_buf;
    uint8_t* hs_decode;
    size_t hs_buf_len;
    volatile int hs_eapol_count;
    int hs_led_eapol_seen;
    int hs_reported_count;
    bool hs_buffer_complete;
    G5CaptureQuality hs_quality;
    bool hs_have_beacon;
    bool hs_done;
    bool hs_stopping;
    bool hs_user_cancel_sent;
    bool hs_json_saved;
    char hs_path[128];
    char hs_error[24];
    char hs_ssid[36];
    char hs_bssid[18];
    int hs_channel;

    /* PMKID capture state (pmkid_rx_open, pmkid_report, pmkid_stage guarded by hs_mutex). */
    bool pmkid_rx_open;
    char pmkid_ssid[36];
    char pmkid_bssid[18];
    int pmkid_channel;
    bool pmkid_done;
    volatile uint8_t pmkid_stage;
    G5PmkidReport pmkid_report;
    G5PmkidState pmkid_state;
    bool pmkid_json_saved;
    char pmkid_path[128];
    char pmkid_seen[8][18];
    int pmkid_seen_count;
} G5AuditPluginApp;

static void audit_draw(G5AuditPluginApp* p);
static void audit_apply_decision(G5AuditPluginApp* p, G5AuditDecision d);

/* ---- Shared low-level helpers -------------------------------------------- */

static void audit_le16(uint8_t* p, uint16_t v) {
    p[0] = (uint8_t)(v & 0xffu);
    p[1] = (uint8_t)((v >> 8) & 0xffu);
}

static void audit_le32(uint8_t* p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xffu);
    p[1] = (uint8_t)((v >> 8) & 0xffu);
    p[2] = (uint8_t)((v >> 16) & 0xffu);
    p[3] = (uint8_t)((v >> 24) & 0xffu);
}

static int audit_hex_val(char c) {
    if(c >= '0' && c <= '9') return c - '0';
    if(c >= 'a' && c <= 'f') return c - 'a' + 10;
    if(c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static bool audit_parse_mac(const char* s, uint8_t out[6]) {
    if(!s) return false;
    for(int i = 0; i < 6; i++) {
        int hi = audit_hex_val(s[0]);
        int lo = (hi >= 0) ? audit_hex_val(s[1]) : -1;
        if(lo < 0) return false;
        out[i] = (uint8_t)((hi << 4) | lo);
        s += 2;
        if(i < 5) {
            if(*s != ':') return false;
            s++;
        }
    }
    return *s == '\0';
}

static __attribute__((noinline)) bool audit_lock(G5AuditPluginApp* p) {
    return p->hs_mutex && furi_mutex_acquire(p->hs_mutex, FuriWaitForever) == FuriStatusOk;
}

static __attribute__((noinline)) void audit_unlock(G5AuditPluginApp* p, bool locked) {
    if(locked) furi_mutex_release(p->hs_mutex);
}

static __attribute__((noinline)) void audit_copy_str(char* dst, size_t cap, const char* src) {
    if(!dst || cap == 0u) return;
    if(!src) {
        dst[0] = '\0';
        return;
    }
    strncpy(dst, src, cap - 1u);
    dst[cap - 1u] = '\0';
}

static __attribute__((noinline)) void audit_w_center(Widget* w, uint8_t y, Font font, const char* text) {
    widget_add_string_element(w, 64, y, AlignCenter, AlignTop, font, text);
}

static void audit_load_selected_ap(
    G5AuditPluginApp* p,
    char* ssid,
    size_t ssid_sz,
    char* bssid,
    size_t bssid_sz,
    int* ch_out) {
    const G5PluginHost* h = p->host;
    ssid[0] = '\0';
    bssid[0] = '\0';
    *ch_out = 0;
    const int sel = h->audit_wifi_get_selected(h->app_ctx);
    G5PluginApInfo ap;
    if(sel >= 0 && h->audit_wifi_get_ap(h->app_ctx, sel, &ap)) {
        audit_copy_str(ssid, ssid_sz, ap.ssid);
        audit_copy_str(bssid, bssid_sz, ap.bssid);
        *ch_out = ap.channel;
    }
}

static void audit_hs_m_str(uint8_t m, char* out, size_t sz) {
    snprintf(
        out,
        sz,
        "M:%c%c%c%c",
        (m & 1u) ? '1' : '-',
        (m & 2u) ? '2' : '-',
        (m & 4u) ? '3' : '-',
        (m & 8u) ? '4' : '-');
}

static bool audit_hs_quality_valid(G5CqResult result) {
    return result == G5CqResultValidM1M2 || result == G5CqResultValidM2M3;
}

/* ---- Atomic evidence writer (evidence_pack.c) ---------------------------- */

typedef struct {
    Storage* storage;
    File* file;
    const char* temporary_path;
    const char* final_path;
} AuditEvidenceStorage;

static size_t audit_ev_write(void* ctx, const uint8_t* data, size_t len) {
    return storage_file_write(((AuditEvidenceStorage*)ctx)->file, data, len);
}

static bool audit_ev_sync(void* ctx) {
    return storage_file_sync(((AuditEvidenceStorage*)ctx)->file);
}

static bool audit_ev_close(void* ctx) {
    return storage_file_close(((AuditEvidenceStorage*)ctx)->file);
}

static bool audit_ev_commit(void* ctx) {
    AuditEvidenceStorage* sink = ctx;
    return storage_common_rename(sink->storage, sink->temporary_path, sink->final_path) == FSE_OK;
}

static void audit_ev_discard(void* ctx) {
    AuditEvidenceStorage* sink = ctx;
    storage_common_remove(sink->storage, sink->temporary_path);
}

static bool audit_evidence_atomic_write(
    Storage* storage,
    const char* final_path,
    const uint8_t* data,
    size_t length) {
    if(!storage || !final_path || !data || length == 0u) return false;
    char temporary_path[176];
    const int n = snprintf(temporary_path, sizeof(temporary_path), "%s.tmp", final_path);
    if(n <= 0 || (size_t)n >= sizeof(temporary_path)) return false;
    storage_common_remove(storage, temporary_path);

    File* file = storage_file_alloc(storage);
    if(!storage_file_open(file, temporary_path, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        storage_file_close(file);
        storage_file_free(file);
        storage_common_remove(storage, temporary_path);
        return false;
    }

    AuditEvidenceStorage sink = {
        .storage = storage,
        .file = file,
        .temporary_path = temporary_path,
        .final_path = final_path,
    };
    G5EvidenceWriter writer = {
        .context = &sink,
        .write = audit_ev_write,
        .sync = audit_ev_sync,
        .close = audit_ev_close,
        .commit = audit_ev_commit,
        .discard = audit_ev_discard,
    };
    const G5EvidenceResult res = g5_evidence_commit_buffer(&writer, data, length);
    storage_file_free(file);
    return res == G5EvidenceOk;
}

static void audit_step_decide(
    G5AuditPluginApp* p,
    bool stascan_done,
    bool stascan_timed_out,
    int sta_count) {
    G5AuditFacts facts = {
        .listap_ok = true,
        .channel = p->audit_channel,
        .pmf = p->audit_pmf,
        .stascan_done = stascan_done,
        .stascan_timed_out = stascan_timed_out,
        .sta_count = sta_count,
        .is_eap = p->audit_is_eap,
    };
    const bool tx_ok = p->host->audit_ch_is_tx_allowed(p->host->app_ctx, facts.channel);
    audit_apply_decision(p, g5_audit_decide_ex(&facts, tx_ok));
}

static G5AuditJsonOps audit_make_json_ops(const G5PluginHost* h) {
    G5AuditJsonOps ops = {
        .session_id_valid = h->audit_json_ops.session_id_valid,
        .json_escape = g5_evidence_json_escape,
        .audit_basename = h->audit_json_ops.audit_basename,
    };
    return ops;
}

static bool audit_resolve_session_id(G5AuditPluginApp* p, char* out, size_t cap) {
    const G5PluginHost* h = p->host;
    if(!out || cap == 0u) return false;
    if(h->audit_json_ops.session_id_valid(p->session_id)) {
        size_t n = strlen(p->session_id);
        if(n + 1u > cap) return false;
        memcpy(out, p->session_id, n + 1u);
        return true;
    }
    DateTime dt;
    furi_hal_rtc_get_datetime(&dt);
    return h->audit_session_format_id(
               out,
               cap,
               (unsigned)dt.year,
               (unsigned)dt.month,
               (unsigned)dt.day,
               (unsigned)dt.hour,
               (unsigned)dt.minute,
               (unsigned)dt.second,
               (uint32_t)furi_get_tick()) > 0u;
}

static bool audit_session_path(
    G5AuditPluginApp* p,
    const char* scan_sid,
    char* out,
    size_t cap,
    G5AuditFileKind kind,
    const char* file_sid) {
    return p->host->audit_capture_path(
               G5_PLUGIN_DATA_DIR, scan_sid, kind, file_sid, out, cap) > 0u;
}

static void audit_mkdir_scan_session(G5AuditPluginApp* p, Storage* storage, const char* scan_sid) {
    char dir[80];
    if(!storage || !scan_sid || !scan_sid[0]) return;
    if(p->host->audit_join_path(G5_PLUGIN_DATA_DIR, scan_sid, dir, sizeof(dir)) == 0u) return;
    storage_simply_mkdir(storage, dir);
}

/* ---- Handshake PCAP buffer & flush (plugin-owned) ------------------------ */

static void audit_hs_abort(G5AuditPluginApp* p) {
    bool locked = audit_lock(p);
    p->hs_rx_open = false;
    uint8_t* local_buf = p->hs_buf;
    uint8_t* local_decode = p->hs_decode;
    p->hs_buf = NULL;
    p->hs_decode = NULL;
    p->hs_buf_len = 0u;
    audit_unlock(p, locked);
    free(local_buf);
    free(local_decode);
}

static void audit_hs_begin(G5AuditPluginApp* p) {
    audit_hs_abort(p);

    uint8_t* new_buf = malloc(GHOST_HS_BUF_MAX);
    uint8_t* new_decode = new_buf ? malloc(G5_CQ_MAX_FRAME_BYTES) : NULL;
    if(new_buf && new_decode) {
        audit_le32(new_buf + 0, 0xa1b2c3d4u);
        audit_le16(new_buf + 4, 2u);
        audit_le16(new_buf + 6, 4u);
        audit_le32(new_buf + 8, 0u);
        audit_le32(new_buf + 12, 0u);
        audit_le32(new_buf + 16, 65535u);
        audit_le32(new_buf + 20, 105u);
    } else {
        free(new_buf);
        free(new_decode);
        new_buf = NULL;
        new_decode = NULL;
    }

    uint8_t target_bssid[6];
    const bool have_target = audit_parse_mac(p->hs_bssid, target_bssid);
    bool locked = audit_lock(p);
    p->hs_buf = new_buf;
    p->hs_decode = new_decode;
    p->hs_buf_len = new_buf ? 24u : 0u;
    p->hs_eapol_count = 0;
    p->hs_reported_count = -1;
    p->hs_buffer_complete = true;
    p->hs_have_beacon = false;
    p->hs_done = false;
    p->hs_stopping = false;
    p->hs_user_cancel_sent = false;
    p->hs_json_saved = false;
    p->hs_path[0] = '\0';
    p->hs_error[0] = '\0';
    g5_cq_reset(&p->hs_quality, have_target ? target_bssid : NULL);
    p->hs_rx_open = (new_buf != NULL && new_decode != NULL);
    audit_unlock(p, locked);
}

static bool audit_hs_add_frame(G5AuditPluginApp* p, const uint8_t* data, size_t len) {
    if(!p->hs_buf || len == 0u || p->hs_buf_len + 16u + len > GHOST_HS_BUF_MAX) {
        return false;
    }
    uint32_t ts = furi_hal_rtc_get_timestamp();
    uint8_t* dst = p->hs_buf + p->hs_buf_len;
    audit_le32(dst + 0, ts);
    audit_le32(dst + 4, 0u);
    audit_le32(dst + 8, (uint32_t)len);
    audit_le32(dst + 12, (uint32_t)len);
    memcpy(dst + 16, data, len);
    p->hs_buf_len += 16u + len;
    return true;
}

static bool audit_hs_flush(G5AuditPluginApp* p) {
    const G5PluginHost* h = p->host;
    p->hs_path[0] = '\0';
    p->hs_json_saved = false;
    bool locked = audit_lock(p);
    p->hs_rx_open = false;
    uint8_t* local_buf = p->hs_buf;
    uint8_t* local_decode = p->hs_decode;
    size_t local_len = p->hs_buf_len;
    p->hs_buf = NULL;
    p->hs_decode = NULL;
    p->hs_buf_len = 0u;
    if(!p->hs_buffer_complete && p->hs_quality.capacity_drop_count == 0u) {
        p->hs_quality.capacity_drop_count++;
    }
    G5CqResult quality_result = g5_cq_finish(&p->hs_quality, p->hs_reported_count);
    audit_unlock(p, locked);
    free(local_decode);
    const bool quality_valid = audit_hs_quality_valid(quality_result);

    Storage* storage = furi_record_open(RECORD_STORAGE);
    h->ensure_data_dir(storage);
    char scan_sid[G5_SESSION_ID_MAX];
    char session_id[G5_SESSION_ID_MAX];
    char pcap_path[160];
    char json_path[160];
    const bool paths_ok =
        h->audit_get_scan_session_id(h->app_ctx, scan_sid, sizeof(scan_sid)) &&
        audit_resolve_session_id(p, session_id, sizeof(session_id)) &&
        audit_session_path(
            p, scan_sid, pcap_path, sizeof(pcap_path), G5AuditFileCapturePcap, session_id) &&
        audit_session_path(
            p, scan_sid, json_path, sizeof(json_path), G5AuditFileCaptureJson, session_id);
    if(paths_ok) {
        audit_mkdir_scan_session(p, storage, scan_sid);
    }

    bool pcap_ok = false;
    if(paths_ok && quality_valid && local_buf && local_len > 24u) {
        pcap_ok = audit_evidence_atomic_write(storage, pcap_path, local_buf, local_len);
    }

    char fw_ver[16] = {0};
    char fw_caps[20] = {0};
    h->fw_get_ident(h->app_ctx, fw_ver, sizeof(fw_ver), fw_caps, sizeof(fw_caps));
    char escaped_ssid[96];
    char escaped_fw[48];
    char escaped_caps[32];
    size_t escaped_len = 0u;
    const bool escaped =
        paths_ok &&
        g5_evidence_json_escape(p->hs_ssid, escaped_ssid, sizeof(escaped_ssid), &escaped_len) &&
        g5_evidence_json_escape(fw_ver, escaped_fw, sizeof(escaped_fw), &escaped_len) &&
        g5_evidence_json_escape(fw_caps, escaped_caps, sizeof(escaped_caps), &escaped_len);

    bool json_ok = false;
    char* json = escaped ? malloc(1024u) : NULL;
    if(json) {
        char sta[18] = "";
        if(g5_cq_has_pair(&p->hs_quality)) {
            snprintf(
                sta,
                sizeof(sta),
                "%02X:%02X:%02X:%02X:%02X:%02X",
                p->hs_quality.pair_sta[0],
                p->hs_quality.pair_sta[1],
                p->hs_quality.pair_sta[2],
                p->hs_quality.pair_sta[3],
                p->hs_quality.pair_sta[4],
                p->hs_quality.pair_sta[5]);
        }
        const char* pcap_name = strrchr(pcap_path, '/');
        pcap_name = pcap_name ? pcap_name + 1 : pcap_path;
        const int json_length = snprintf(
            json,
            1024u,
            "{\n"
            "  \"schema\":\"5ghost.capture.v1\",\n"
            "  \"session_id\":\"%s\",\n"
            "  \"kind\":\"wpa_handshake\",\n"
            "  \"result\":\"%s\",\n"
            "  \"target\":{\"ssid\":\"%s\",\"bssid\":\"%s\",\"channel\":%d},\n"
            "  \"firmware\":{\"version\":\"%s\",\"caps\":\"%s\"},\n"
            "  \"quality\":{\"pair\":\"%s\",\"sta\":\"%s\",\"wire_frames\":%u,"
            "\"unique_frames\":%u,\"duplicates\":%u,\"wrong_target\":%u,"
            "\"malformed\":%u,\"invalid_crypto\":%u,\"reported_frames\":%d,"
            "\"beacon\":%s,\"buffer_complete\":%s},\n"
            "  \"artifacts\":{\"pcap\":%s%s%s}\n"
            "}\n",
            session_id,
            g5_cq_result_name(quality_result),
            escaped_ssid,
            p->hs_bssid,
            p->hs_channel,
            escaped_fw,
            escaped_caps,
            g5_cq_pair_name(p->hs_quality.pair),
            sta,
            p->hs_quality.wire_count,
            p->hs_quality.record_count,
            p->hs_quality.duplicate_count,
            p->hs_quality.wrong_target_count,
            p->hs_quality.malformed_count,
            p->hs_quality.invalid_crypto_count,
            p->hs_reported_count,
            p->hs_quality.beacon_valid ? "true" : "false",
            p->hs_buffer_complete ? "true" : "false",
            pcap_ok ? "\"" : "",
            pcap_ok ? pcap_name : "null",
            pcap_ok ? "\"" : "");
        if(json_length > 0 && json_length < 1024) {
            json_ok = audit_evidence_atomic_write(
                storage, json_path, (const uint8_t*)json, (size_t)json_length);
        }
        free(json);
    }

    p->hs_json_saved = json_ok;
    bool ok = paths_ok && quality_valid && pcap_ok && json_ok;
    if(paths_ok && quality_valid && !ok) {
        storage_common_remove(storage, pcap_path);
        storage_common_remove(storage, json_path);
        p->hs_json_saved = false;
    } else if(ok) {
        audit_copy_str(p->hs_path, sizeof(p->hs_path), pcap_path);
    }
    furi_record_close(RECORD_STORAGE);

    free(local_buf);
    if(ok) {
        h->notify_hs_saved(h->app_ctx);
    } else if(quality_valid || !json_ok) {
        h->notify_saved(h->app_ctx, false);
    }
    return ok;
}

static bool audit_hs_start_internal(
    G5AuditPluginApp* p,
    const char* ssid,
    const char* bssid,
    int ch) {
    const G5PluginHost* h = p->host;
    if(!ssid || !bssid) return false;
    audit_copy_str(p->hs_ssid, sizeof(p->hs_ssid), ssid);
    audit_copy_str(p->hs_bssid, sizeof(p->hs_bssid), bssid);
    p->hs_channel = ch;
    audit_hs_begin(p);
    p->hs_led_eapol_seen = 0;
    if(!p->hs_buf) return false;
    char cmd[40];
    snprintf(cmd, sizeof(cmd), "CAPTURE %s %d\n", p->hs_bssid, p->hs_channel);
    h->uart_send(h->app_ctx, cmd, strlen(cmd));
    return true;
}

static bool audit_hs_poll_internal(
    G5AuditPluginApp* p,
    int* eapol_count_out,
    bool* ready_out) {
    bool locked = audit_lock(p);
    int eapol = p->hs_eapol_count;
    bool ready = g5_cq_ready_to_autostop(&p->hs_quality);
    audit_unlock(p, locked);
    if(eapol_count_out) *eapol_count_out = eapol;
    if(ready_out) *ready_out = ready;
    return true;
}

/* ---- PMKID helpers & flush (plugin-owned) -------------------------------- */

static const char* pmkid_state_ui(G5PmkidState s) {
    static const char* const kUi[] = {
        "Working...",
        "Valid PMKID",
        "Duplicate",
        "Wrong target",
        "AP refused",
        "No response",
        "No PMKID (unfit AP)",
        "Bad command",
    };
    return ((size_t)s < COUNT_OF(kUi)) ? kUi[s] : kUi[0];
}

static const char* pmkid_state_token(G5PmkidState s) {
    static const char* const kTok[] = {
        "pending",
        "valid",
        "duplicate",
        "wrong_target",
        "partial",
        "timeout",
        "unsupported",
        "error",
    };
    return ((size_t)s < COUNT_OF(kTok)) ? kTok[s] : kTok[0];
}

static void audit_pmkid_set_rx_open(G5AuditPluginApp* p, bool open) {
    bool locked = audit_lock(p);
    p->pmkid_rx_open = open;
    audit_unlock(p, locked);
}

static void audit_pmkid_start_internal(
    G5AuditPluginApp* p,
    const char* ssid,
    const char* bssid,
    int ch) {
    const G5PluginHost* h = p->host;
    if(!ssid || !bssid) return;
    audit_copy_str(p->pmkid_ssid, sizeof(p->pmkid_ssid), ssid);
    audit_copy_str(p->pmkid_bssid, sizeof(p->pmkid_bssid), bssid);
    p->pmkid_channel = ch;
    bool locked = audit_lock(p);
    memset(&p->pmkid_report, 0, sizeof(p->pmkid_report));
    p->pmkid_stage = 0u;
    p->pmkid_rx_open = true;
    audit_unlock(p, locked);
    p->pmkid_state = G5PmkidPending;
    p->pmkid_done = false;
    p->pmkid_json_saved = false;
    p->pmkid_path[0] = '\0';
    char cmd[40];
    snprintf(cmd, sizeof(cmd), "PMKID %s %d\n", p->pmkid_bssid, p->pmkid_channel);
    h->uart_send(h->app_ctx, cmd, strlen(cmd));
}

static void audit_pmkid_flush(G5AuditPluginApp* p, const G5PmkidReport* rep) {
    const G5PluginHost* h = p->host;
    p->pmkid_path[0] = '\0';
    p->pmkid_json_saved = false;
    Storage* storage = furi_record_open(RECORD_STORAGE);
    h->ensure_data_dir(storage);
    char scan_sid[G5_SESSION_ID_MAX];
    char session_id[G5_SESSION_ID_MAX];
    char hc_path[160];
    char json_path[160];
    if(!h->audit_get_scan_session_id(h->app_ctx, scan_sid, sizeof(scan_sid)) ||
       !audit_resolve_session_id(p, session_id, sizeof(session_id)) ||
       !audit_session_path(
           p, scan_sid, hc_path, sizeof(hc_path), G5AuditFilePmkid22000, session_id) ||
       !audit_session_path(
           p, scan_sid, json_path, sizeof(json_path), G5AuditFilePmkidJson, session_id)) {
        furi_record_close(RECORD_STORAGE);
        return;
    }
    audit_mkdir_scan_session(p, storage, scan_sid);

    if(p->pmkid_state == G5PmkidValid) {
        char* record = malloc(200u);
        if(record) {
            size_t rn = g5_pmkid_build_22000(rep, record, 200u);
            if(rn > 0u && rn + 1u < 200u) {
                record[rn] = '\n';
                if(audit_evidence_atomic_write(storage, hc_path, (const uint8_t*)record, rn + 1u)) {
                    strncpy(p->pmkid_path, hc_path, sizeof(p->pmkid_path) - 1u);
                    p->pmkid_path[sizeof(p->pmkid_path) - 1u] = '\0';
                }
            }
            free(record);
        }
    }

    char* json = malloc(1024u);
    if(json) {
        char fw_ver[16] = {0};
        char fw_caps[20] = {0};
        h->fw_get_ident(h->app_ctx, fw_ver, sizeof(fw_ver), fw_caps, sizeof(fw_caps));
        G5PmkidJsonIn in = {
            .session_id = session_id,
            .ssid = p->pmkid_ssid,
            .bssid = p->pmkid_bssid,
            .channel = p->pmkid_channel,
            .fw_version = fw_ver,
            .fw_caps = fw_caps,
            .result = pmkid_state_token(p->pmkid_state),
            .essid_hex = rep->essid_hex,
            .pmkid_hex = rep->pmkid_hex,
            .reason = rep->reason,
            .have_22000 = p->pmkid_path[0] != '\0',
        };
        const G5AuditJsonOps ops = audit_make_json_ops(h);
        const bool tx_ok = h->audit_ch_is_tx_allowed(h->app_ctx, in.channel);
        const size_t jn = g5_audit_build_pmkid_json_ex(&in, tx_ok, &ops, json, 1024u);
        if(jn > 0u) {
            p->pmkid_json_saved =
                audit_evidence_atomic_write(storage, json_path, (const uint8_t*)json, jn);
        }
        free(json);
    }
    furi_record_close(RECORD_STORAGE);
}

static void audit_pmkid_finish_internal(G5AuditPluginApp* p, G5PmkidReport* snap_out) {
    bool locked = audit_lock(p);
    p->pmkid_rx_open = false;
    G5PmkidReport rep = p->pmkid_report;
    audit_unlock(p, locked);

    if(rep.ok) {
        uint8_t target[6];
        const bool have_target = audit_parse_mac(p->pmkid_bssid, target);
        bool seen = false;
        for(int i = 0; i < p->pmkid_seen_count; i++) {
            if(strncmp(p->pmkid_seen[i], p->pmkid_bssid, sizeof(p->pmkid_seen[0])) == 0) {
                seen = true;
                break;
            }
        }
        p->pmkid_state = g5_pmkid_classify_ok(&rep, have_target ? target : NULL, seen);
        const int cap = (int)(sizeof(p->pmkid_seen) / sizeof(p->pmkid_seen[0]));
        if(p->pmkid_state == G5PmkidValid && p->pmkid_seen_count < cap) {
            strncpy(
                p->pmkid_seen[p->pmkid_seen_count],
                p->pmkid_bssid,
                sizeof(p->pmkid_seen[0]) - 1u);
            p->pmkid_seen[p->pmkid_seen_count][sizeof(p->pmkid_seen[0]) - 1u] = '\0';
            p->pmkid_seen_count++;
        }
    } else {
        p->pmkid_state = rep.state;
    }
    p->pmkid_done = true;
    audit_pmkid_flush(p, &rep);
    if(snap_out) *snap_out = rep;
}

/* ---- Guided Audit scenes (auditSelectScene + auditRunScene) -------------- */

static void audit_timer_callback(void* context) {
    G5AuditPluginApp* p = context;
    if(p && p->host && p->host->view_dispatcher) {
        view_dispatcher_send_custom_event(p->host->view_dispatcher, G5_EVT_AUDIT_TICK);
    }
}

static void audit_timer_stop(G5AuditPluginApp* p) {
    if(!p) return;
    if(p->audit_wait_kind == AUDIT_WAIT_STASCAN && p->host && p->host->audit_sta_stop) {
        p->host->audit_sta_stop(p->host->app_ctx, false);
    }
    p->audit_wait_kind = AUDIT_WAIT_NONE;
    p->audit_wait_ticks = 0;
    if(p->timer) furi_timer_stop(p->timer);
    if(p->host && p->host->led_reset) p->host->led_reset(p->host->app_ctx);
}

static void audit_timer_start(G5AuditPluginApp* p, int kind, int ticks) {
    audit_timer_stop(p);
    p->audit_wait_kind = kind;
    p->audit_wait_ticks = ticks;
    if(p->timer) furi_timer_start(p->timer, furi_ms_to_ticks(AUDIT_TICK_MS));
}

static void audit_start_listap(G5AuditPluginApp* p) {
    const G5PluginHost* h = p->host;
    view_dispatcher_switch_to_view(h->view_dispatcher, h->shared_view_ids[G5_SHARED_VIEW_LOADING]);
    int wait_ticks = h->audit_listap_start(h->app_ctx);
    audit_timer_start(p, AUDIT_WAIT_LISTAP, wait_ticks);
}

static void audit_write_sidecar(G5AuditPluginApp* p) {
    const G5PluginHost* h = p->host;
    if(!p->session_id[0] || !h->audit_json_ops.session_id_valid(p->session_id)) return;
    char scan_sid[G5_SESSION_ID_MAX];
    char json_path[160];
    if(!h->audit_get_scan_session_id(h->app_ctx, scan_sid, sizeof(scan_sid)) ||
       !audit_session_path(
           p, scan_sid, json_path, sizeof(json_path), G5AuditFileAuditJson, p->session_id)) {
        return;
    }
    char* json = malloc(1024u);
    if(!json) return;
    char fw_ver[16] = {0};
    char fw_caps[20] = {0};
    h->fw_get_ident(h->app_ctx, fw_ver, sizeof(fw_ver), fw_caps, sizeof(fw_caps));
    G5AuditJsonIn in = {
        .session_id = p->session_id,
        .ssid = p->audit_ssid,
        .bssid = p->audit_bssid,
        .channel = p->audit_channel,
        .pmf = p->audit_pmf,
        .fw_version = fw_ver,
        .fw_caps = fw_caps,
        .path = p->audit_path,
        .result = p->audit_result,
        .have_capture_pcap = p->hs_path[0] != '\0',
        .have_capture_json = (p->audit_path == G5AuditPathHs) && p->hs_json_saved,
        .have_pmkid_22000 = p->pmkid_path[0] != '\0',
        .have_pmkid_json = (p->audit_path == G5AuditPathPmkid) && p->pmkid_json_saved,
    };
    const bool tx_ok = h->audit_ch_is_tx_allowed(h->app_ctx, in.channel);
    const G5AuditJsonOps ops = audit_make_json_ops(h);
    const size_t n = g5_audit_build_audit_json_ex(&in, tx_ok, &ops, json, 1024u);
    if(n > 0u) {
        Storage* storage = furi_record_open(RECORD_STORAGE);
        h->ensure_data_dir(storage);
        audit_mkdir_scan_session(p, storage, scan_sid);
        audit_evidence_atomic_write(storage, json_path, (const uint8_t*)json, n);
        furi_record_close(RECORD_STORAGE);
    }
    free(json);
}

static void audit_finish(G5AuditPluginApp* p, G5AuditResult result) {
    const G5PluginHost* h = p->host;
    audit_timer_stop(p);
    h->led_reset(h->app_ctx);
    p->hs_done = true;
    p->pmkid_done = true;
    audit_pmkid_set_rx_open(p, false);
    p->audit_result = result;
    p->audit_done = true;
    p->audit_next = G5AuditNextStop;
    audit_write_sidecar(p);
    audit_draw(p);
}

static void audit_start_capture(G5AuditPluginApp* p) {
    const G5PluginHost* h = p->host;
    if(!h->audit_ch_is_tx_allowed(h->app_ctx, p->audit_channel)) {
        audit_finish(p, G5AuditResultUnsupported);
        return;
    }
    if(!audit_hs_start_internal(p, p->audit_ssid, p->audit_bssid, p->audit_channel)) {
        audit_finish(p, G5AuditResultTimeout);
        return;
    }
    p->audit_next = G5AuditNextCapture;
    p->audit_path = G5AuditPathHs;
    p->audit_done = false;
    audit_timer_start(p, AUDIT_WAIT_CAPTURE, AUDIT_CAPTURE_TICKS);
    h->led_set_state(h->app_ctx, (uint8_t)G5_FLED_CAPTURE_HS, 0u);
    audit_draw(p);
}

static void audit_capstop(G5AuditPluginApp* p) {
    const G5PluginHost* h = p->host;
    if(p->hs_done || p->hs_stopping) return;
    audit_timer_stop(p);
    h->uart_send(h->app_ctx, "CAPSTOP\n", 8u);
    p->hs_stopping = true;
    audit_draw(p);
}

static void audit_start_pmkid(G5AuditPluginApp* p) {
    const G5PluginHost* h = p->host;
    if(!h->audit_ch_is_tx_allowed(h->app_ctx, p->audit_channel)) {
        audit_finish(p, G5AuditResultUnsupported);
        return;
    }
    audit_pmkid_start_internal(p, p->audit_ssid, p->audit_bssid, p->audit_channel);
    p->audit_next = G5AuditNextPmkid;
    p->audit_path = G5AuditPathPmkid;
    p->audit_done = false;
    h->led_set_state(h->app_ctx, (uint8_t)G5_FLED_CAPTURE_PMKID, 0u);
    audit_draw(p);
}

static void audit_start_stascan(G5AuditPluginApp* p) {
    const G5PluginHost* h = p->host;
    int wait_ticks = h->audit_sta_start(h->app_ctx, p->audit_bssid, p->audit_channel);
    p->audit_next = G5AuditNextStascan;
    p->audit_done = false;
    audit_timer_start(p, AUDIT_WAIT_STASCAN, wait_ticks);
    audit_draw(p);
}

static void audit_apply_decision(G5AuditPluginApp* p, G5AuditDecision d) {
    p->audit_next = d.next;
    p->audit_path = d.path;
    p->audit_result = d.result;
    if(d.next == G5AuditNextStop) {
        audit_finish(p, d.result);
        return;
    }
    if(d.next == G5AuditNextCapture) {
        audit_start_capture(p);
        return;
    }
    if(d.next == G5AuditNextStascan) {
        audit_start_stascan(p);
        return;
    }
    if(d.next == G5AuditNextPmkid) {
        audit_start_pmkid(p);
        return;
    }
    audit_finish(p, d.result != G5AuditResultNone ? d.result : G5AuditResultTimeout);
}

static void audit_on_hs_done(G5AuditPluginApp* p) {
    const G5PluginHost* h = p->host;
    const bool flushed = audit_hs_flush(p);
    const bool quality_valid = audit_hs_quality_valid(p->hs_quality.result);
    const bool have_pcap = (p->hs_path[0] != '\0');
    const bool have_json = p->hs_json_saved;
    p->hs_done = true;
    p->audit_path = G5AuditPathHs;
    audit_finish(p, g5_audit_map_hs(quality_valid, have_pcap, have_json));
    if(flushed) {
        h->led_event(h->app_ctx, (uint8_t)G5_FLED_EVT_HS_COMPLETE);
    }
}

static void audit_on_pmkid_done(G5AuditPluginApp* p) {
    const G5PluginHost* h = p->host;
    G5PmkidReport rep;
    audit_pmkid_finish_internal(p, &rep);
    p->audit_path = G5AuditPathPmkid;
    audit_finish(
        p,
        g5_audit_map_pmkid(
            p->pmkid_state, rep.reason, p->pmkid_path[0] != '\0', p->pmkid_json_saved));
    if(p->pmkid_state == G5PmkidValid) {
        h->led_event(h->app_ctx, (uint8_t)G5_FLED_EVT_PMKID_WIN);
    }
}

/* ---- Shared AP picker builder (Guided Audit / Handshake / PMKID) --------- */

static void audit_picker_build(
    G5AuditPluginApp* p,
    const char* header,
    SubmenuItemCallback cb,
    bool five_g_only,
    bool show_phy_tags,
    bool select_first_ap) {
    const G5PluginHost* h = p->host;
    submenu_reset(h->submenu);
    submenu_set_header(h->submenu, header);
    submenu_add_item(h->submenu, "Rescan", G5_PLUGIN_AP_RESCAN_ID, cb, p);
    const int count = h->audit_wifi_count(h->app_ctx);
    int first_ap_id = -1;
    for(int i = 0; i < count; i++) {
        G5PluginApInfo ap;
        if(!h->audit_wifi_get_ap(h->app_ctx, i, &ap)) continue;
        if(five_g_only && ap.channel <= 14) continue;
        bool dup = false;
        for(int j = 0; j < count; j++) {
            if(j == i) continue;
            G5PluginApInfo other;
            if(!h->audit_wifi_get_ap(h->app_ctx, j, &other)) continue;
            if(five_g_only && other.channel <= 14) continue;
            if(other.ssid && ap.ssid && strcmp(other.ssid, ap.ssid) == 0) {
                dup = true;
                break;
            }
        }
        char temp[96];
        char ssid[34];
        h->ui_ssid(ap.ssid ? ap.ssid : "", ssid, sizeof(ssid));
        if(!ssid[0]) strcpy(ssid, "<hidden>");
        const char* bssid = ap.bssid ? ap.bssid : "";
        size_t bl = strlen(bssid);
        if(dup && ssid[0] && bl >= 2u) {
            snprintf(temp, sizeof(temp), "%s .%s", ssid, bssid + bl - 2u);
        } else {
            snprintf(temp, sizeof(temp), "%s", ssid);
        }
        if(show_phy_tags) {
            if(ap.eap) {
                size_t cur = strlen(temp);
                if(cur + 6u < sizeof(temp)) snprintf(temp + cur, sizeof(temp) - cur, " [EAP]");
            } else if(ap.wifi_gen == 6u || ap.wifi_gen == 5u) {
                size_t cur = strlen(temp);
                if(cur + 4u < sizeof(temp)) {
                    snprintf(temp + cur, sizeof(temp) - cur, " W%u", (unsigned)ap.wifi_gen);
                }
            }
        }
        h->audit_note_dfs_row(temp, sizeof(temp), ap.channel);
        submenu_add_item(h->submenu, temp, (uint32_t)i, cb, p);
        if(first_ap_id < 0) first_ap_id = i;
    }
    submenu_set_selected_item(
        h->submenu,
        (select_first_ap && first_ap_id >= 0) ? (uint32_t)first_ap_id : G5_PLUGIN_AP_RESCAN_ID);
    view_dispatcher_switch_to_view(
        h->view_dispatcher, h->shared_view_ids[G5_SHARED_VIEW_SCANNED_WIFIS]);
}

static void audit_ap_item_callback(void* context, uint32_t index) {
    G5AuditPluginApp* p = context;
    const G5PluginHost* h = p->host;
    if(index == G5_PLUGIN_AP_RESCAN_ID) {
        view_dispatcher_send_custom_event(h->view_dispatcher, G5_EVT_AP_RESCAN);
        return;
    }
    h->audit_wifi_set_selected(h->app_ctx, (int)index);
    h->audit_next_scene(h->app_ctx, G5_AUDIT_SCENE_RUN);
}

static void audit_build_menu(G5AuditPluginApp* p) {
    audit_picker_build(p, "Pick AP (audit)", audit_ap_item_callback, false, true, false);
}

static void audit_select_scene_on_enter(G5AuditPluginApp* p) {
    if(p->host->audit_wifi_sweep_done(p->host->app_ctx)) {
        audit_build_menu(p);
        return;
    }
    audit_start_listap(p);
}

static bool audit_select_scene_on_event(G5AuditPluginApp* p, SceneManagerEvent event) {
    const G5PluginHost* h = p->host;
    if(event.type == SceneManagerEventTypeCustom && event.event == G5_EVT_AP_RESCAN) {
        audit_start_listap(p);
        return true;
    }
    if(event.type == SceneManagerEventTypeCustom && event.event == G5_EVT_AUDIT_TICK) {
        if(p->audit_wait_kind != AUDIT_WAIT_LISTAP) return true;
        h->led_scan_pulse(h->app_ctx);
        if(h->audit_listap_is_finished(h->app_ctx)) {
            audit_timer_stop(p);
            h->audit_listap_finish(h->app_ctx, false);
            audit_build_menu(p);
            return true;
        }
        if(p->audit_wait_ticks > 0) p->audit_wait_ticks--;
        if(p->audit_wait_ticks == 0) {
            audit_timer_stop(p);
            h->audit_listap_finish(h->app_ctx, true);
            audit_build_menu(p);
        }
        return true;
    }
    return false;
}

static void audit_select_scene_on_exit(G5AuditPluginApp* p) {
    const G5PluginHost* h = p->host;
    if(p->audit_wait_kind == AUDIT_WAIT_LISTAP) {
        h->uart_send(h->app_ctx, "STOP\n", 5u);
        h->audit_listap_abort(h->app_ctx);
    }
    audit_timer_stop(p);
    h->led_reset(h->app_ctx);
    submenu_reset(h->submenu);
}

static const char* audit_ui_result(const G5AuditPluginApp* p) {
    if(p->audit_result == G5AuditResultBlocked && p->audit_is_eap) {
        return "Enterprise (No PSK)";
    }
    if(p->audit_result == G5AuditResultUnsupported) {
        const G5ChCap cap = p->host->audit_ch_cap(p->audit_channel);
        if(cap != G5ChActiveTx && cap != G5ChActiveTxUnscoped) {
            return p->host->audit_ch_block_short(cap);
        }
    }
    return g5_audit_result_label(p->audit_result);
}

static void audit_draw(G5AuditPluginApp* p) {
    const G5PluginHost* h = p->host;
    widget_reset(h->widget);
    char line[96];
    audit_w_center(h->widget, 2, FontPrimary, "Guided Audit");
    char phy[20];
    h->audit_format_phy_tag(p->audit_wifi_gen, p->audit_bw, true, phy, sizeof(phy));
    if(phy[0]) {
        snprintf(line, sizeof(line), "%.10s ch%d %s", p->audit_ssid, p->audit_channel, phy);
    } else {
        snprintf(line, sizeof(line), "%.16s ch%d", p->audit_ssid, p->audit_channel);
    }
    audit_w_center(h->widget, 16, FontSecondary, line);
    if(p->audit_done) {
        audit_w_center(h->widget, 32, FontSecondary, audit_ui_result(p));
        if(p->audit_is_eap && p->audit_result == G5AuditResultBlocked) {
            audit_w_center(h->widget, 46, FontSecondary, "802.1X: PSK audit N/A");
        } else if(p->hs_path[0] || p->pmkid_path[0]) {
            const char* raw = p->hs_path[0] ? p->hs_path : p->pmkid_path;
            const char* fn = strrchr(raw, '/');
            widget_add_text_box_element(
                h->widget, 0, 42, 128, 22, AlignLeft, AlignTop, fn ? fn + 1 : raw, false);
        } else {
            const char* path = g5_audit_path_name(p->audit_path);
            if(path[0] && strcmp(path, "none") != 0) {
                audit_w_center(h->widget, 46, FontSecondary, path);
            }
        }
    } else {
        const char* step = p->hs_stopping ? "Stopping..." : g5_audit_next_name(p->audit_next);
        audit_w_center(h->widget, 32, FontSecondary, step[0] ? step : "...");
        audit_w_center(h->widget, 46, FontSecondary, "Back=stop");
    }
    view_dispatcher_switch_to_view(
        h->view_dispatcher, h->shared_view_ids[G5_SHARED_VIEW_HANDSHAKE]);
}

static void audit_run_scene_on_enter(G5AuditPluginApp* p) {
    const G5PluginHost* h = p->host;
    p->audit_ssid[0] = '\0';
    p->audit_bssid[0] = '\0';
    p->audit_channel = 0;
    p->audit_pmf = 0;
    p->audit_is_eap = false;
    p->audit_wifi_gen = 0;
    p->audit_bw = 0;
    p->audit_done = false;
    p->audit_next = G5AuditNextStop;
    p->audit_path = G5AuditPathNone;
    p->audit_result = G5AuditResultNone;
    p->hs_path[0] = '\0';
    p->hs_error[0] = '\0';
    p->hs_done = true;
    p->hs_json_saved = false;
    p->pmkid_path[0] = '\0';
    p->pmkid_done = true;
    p->pmkid_json_saved = false;
    p->pmkid_state = G5PmkidPending;
    p->session_id[0] = '\0';

    const int sel = h->audit_wifi_get_selected(h->app_ctx);
    G5PluginApInfo ap;
    if(sel >= 0 && h->audit_wifi_get_ap(h->app_ctx, sel, &ap)) {
        if(ap.ssid) {
            strncpy(p->audit_ssid, ap.ssid, sizeof(p->audit_ssid) - 1u);
            p->audit_ssid[sizeof(p->audit_ssid) - 1u] = '\0';
        }
        if(ap.bssid) {
            strncpy(p->audit_bssid, ap.bssid, sizeof(p->audit_bssid) - 1u);
            p->audit_bssid[sizeof(p->audit_bssid) - 1u] = '\0';
        }
        p->audit_channel = ap.channel;
        p->audit_pmf = ap.pmf;
        p->audit_is_eap = ap.eap;
        p->audit_wifi_gen = ap.wifi_gen;
        p->audit_bw = ap.bw;
    }
    char minted[G5_SESSION_ID_MAX];
    audit_copy_str(p->session_id, sizeof(p->session_id), audit_resolve_session_id(p, minted, sizeof(minted)) ? minted : "");
    audit_step_decide(p, false, false, 0);
}

static bool audit_run_scene_on_event(G5AuditPluginApp* p, SceneManagerEvent event) {
    const G5PluginHost* h = p->host;
    if(event.type == SceneManagerEventTypeBack) {
        if(p->audit_next == G5AuditNextCapture && !p->hs_done) {
            if(!p->hs_user_cancel_sent) {
                p->hs_user_cancel_sent = true;
                audit_capstop(p);
                return true;
            }
            h->uart_send(h->app_ctx, "CAPSTOP\n", 8u);
            p->hs_done = true;
            audit_hs_abort(p);
            audit_timer_stop(p);
            return false;
        }
        if(p->audit_next == G5AuditNextPmkid && !p->pmkid_done) {
            h->uart_send(h->app_ctx, "STOP\n", 5u);
            p->audit_path = G5AuditPathPmkid;
            audit_finish(p, G5AuditResultTimeout);
            return true;
        }
        if(!p->audit_done && p->audit_wait_kind == AUDIT_WAIT_STASCAN) {
            h->audit_sta_stop(h->app_ctx, false);
            h->uart_send(h->app_ctx, "STOP\n", 5u);
            audit_timer_stop(p);
        }
        return false;
    }
    if(event.type != SceneManagerEventTypeCustom) return false;
    if(event.event == G5_EVT_AUDIT_TICK) {
        if(p->audit_wait_kind == AUDIT_WAIT_CAPTURE) {
            if(p->audit_wait_ticks > 0) p->audit_wait_ticks--;
            if(p->audit_wait_ticks == 0) audit_capstop(p);
            return true;
        }
        if(p->audit_wait_kind != AUDIT_WAIT_STASCAN) return true;
        h->led_pulse_state(h->app_ctx, (uint8_t)G5_FLED_SCAN_STA);
        int sta_count = 0;
        if(h->audit_sta_is_finished(h->app_ctx, &sta_count)) {
            audit_timer_stop(p);
            audit_step_decide(p, true, false, sta_count);
            return true;
        }
        if(p->audit_wait_ticks > 0) p->audit_wait_ticks--;
        if(p->audit_wait_ticks == 0) {
            audit_timer_stop(p);
            h->audit_sta_stop(h->app_ctx, true);
            audit_step_decide(p, false, true, 0);
        }
        return true;
    }
    if(event.event == G5_EVT_HS_UPDATE) {
        if(p->audit_next == G5AuditNextCapture && !p->audit_done) {
            int eapol_count = 0;
            bool ready = false;
            if(audit_hs_poll_internal(p, &eapol_count, &ready) && !p->hs_done && !p->hs_stopping) {
                if(eapol_count > p->hs_led_eapol_seen) {
                    p->hs_led_eapol_seen = eapol_count;
                    h->led_event(h->app_ctx, (uint8_t)G5_FLED_EVT_EAPOL_HIT);
                    h->led_set_state(
                        h->app_ctx, (uint8_t)G5_FLED_CAPTURE_HS, (uint8_t)eapol_count);
                }
                if(ready) {
                    audit_capstop(p);
                    return true;
                }
            }
        }
        audit_draw(p);
        return true;
    }
    if(event.event == G5_EVT_HS_DONE) {
        if(p->audit_next == G5AuditNextCapture && !p->audit_done && !p->hs_done) {
            audit_on_hs_done(p);
        }
        return true;
    }
    if(event.event == G5_EVT_HS_ERROR) {
        p->hs_done = true;
        audit_hs_abort(p);
        h->led_reset(h->app_ctx);
        audit_finish(p, G5AuditResultTimeout);
        return true;
    }
    if(event.event == G5_EVT_PMKID_UPDATE) {
        if(p->audit_next == G5AuditNextPmkid && !p->audit_done) {
            h->led_set_state(h->app_ctx, (uint8_t)G5_FLED_CAPTURE_PMKID, p->pmkid_stage);
            audit_draw(p);
        }
        return true;
    }
    if(event.event == G5_EVT_PMKID_DONE) {
        if(p->audit_next != G5AuditNextPmkid || p->audit_done) return true;
        audit_on_pmkid_done(p);
        return true;
    }
    return false;
}

static void audit_run_scene_on_exit(G5AuditPluginApp* p) {
    const G5PluginHost* h = p->host;
    if(p->audit_wait_kind == AUDIT_WAIT_STASCAN) {
        h->audit_sta_stop(h->app_ctx, false);
        h->uart_send(h->app_ctx, "STOP\n", 5u);
    }
    if(p->audit_next == G5AuditNextCapture && !p->hs_done) {
        h->uart_send(h->app_ctx, "CAPSTOP\n", 8u);
        p->hs_done = true;
        audit_hs_abort(p);
    }
    if(p->audit_next == G5AuditNextPmkid && !p->pmkid_done) {
        h->uart_send(h->app_ctx, "STOP\n", 5u);
        p->pmkid_done = true;
        audit_pmkid_set_rx_open(p, false);
    }
    audit_timer_stop(p);
    p->hs_done = true;
    p->pmkid_done = true;
    p->audit_next = G5AuditNextStop;
    p->audit_wait_kind = AUDIT_WAIT_NONE;
    h->led_reset(h->app_ctx);
    p->session_id[0] = '\0';
    widget_reset(h->widget);
}

/* ---- Shared picker async scan event handler (Handshake & PMKID) ---------- */

static bool audit_picker_select_on_event(
    G5AuditPluginApp* p,
    SceneManagerEvent event,
    uint8_t mode,
    void (*scan_fn)(G5AuditPluginApp*),
    void (*finish_fn)(G5AuditPluginApp*)) {
    const G5PluginHost* h = p->host;
    if(event.type == SceneManagerEventTypeBack && h->audit_scan_is_mode(h->app_ctx, mode)) {
        h->audit_picker_scan_stop(h->app_ctx);
        h->uart_send(h->app_ctx, "STOP\n", 5u);
        return false;
    }
    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == G5_EVT_AP_RESCAN) {
            scan_fn(p);
            return true;
        }
        if(h->audit_scan_is_mode(h->app_ctx, mode)) {
            if(event.event == G5_EVT_SCAN_PROG) {
                h->audit_scan_progress_refresh(h->app_ctx);
                return true;
            }
            if(event.event == G5_EVT_SCAN_DONE) {
                if(h->scan_done_matches_gen(h->app_ctx)) finish_fn(p);
                return true;
            }
            if(event.event == G5_EVT_SCAN_TICK) {
                if(h->audit_listap_is_finished(h->app_ctx)) {
                    finish_fn(p);
                    return true;
                }
                int elapsed = 0;
                int wait_left = 0;
                if(h->scan_tick_advance(h->app_ctx, &elapsed, &wait_left)) {
                    if((elapsed & 1) == 0) h->led_scan_pulse(h->app_ctx);
                    if(wait_left <= 0) {
                        finish_fn(p);
                        return true;
                    }
                    h->audit_scan_progress_refresh(h->app_ctx);
                }
                return true;
            }
        }
    }
    return false;
}

/* ---- Standalone Handshake scenes ----------------------------------------- */

static void handshake_ap_item_callback(void* context, uint32_t index);
static void handshake_build_menu(G5AuditPluginApp* p);

static void handshake_scan_aps(G5AuditPluginApp* p) {
    const G5PluginHost* h = p->host;
    if(h->uart_port_busy(h->app_ctx)) {
        handshake_build_menu(p);
        return;
    }
    h->audit_picker_scan_start(h->app_ctx, G5_PLUGIN_SCAN_MODE_HS_PICK);
}

static void handshake_scan_finish(G5AuditPluginApp* p) {
    p->host->audit_picker_scan_finish(p->host->app_ctx, false);
    handshake_build_menu(p);
}

static void handshake_build_menu(G5AuditPluginApp* p) {
    audit_picker_build(p, "Pick 5G AP (handshake)", handshake_ap_item_callback, true, false, true);
}

static void audit_picker_item_pick(G5AuditPluginApp* p, uint32_t index, uint8_t capture_scene) {
    const G5PluginHost* h = p->host;
    if(index == G5_PLUGIN_AP_RESCAN_ID) {
        view_dispatcher_send_custom_event(h->view_dispatcher, G5_EVT_AP_RESCAN);
        return;
    }
    h->audit_wifi_set_selected(h->app_ctx, (int)index);
    G5PluginApInfo ap;
    if(h->audit_wifi_get_ap(h->app_ctx, (int)index, &ap) &&
       !h->audit_ch_is_tx_allowed(h->app_ctx, ap.channel)) {
        p->ap_reuse = true;
        h->audit_show_ch_block(h->app_ctx, ap.channel);
        return;
    }
    h->audit_next_scene(h->app_ctx, capture_scene);
}

static void audit_picker_enter(
    G5AuditPluginApp* p,
    bool five_g_only,
    bool sort_on_cache,
    void (*build_fn)(G5AuditPluginApp*),
    void (*scan_fn)(G5AuditPluginApp*)) {
    const G5PluginHost* h = p->host;
    const int count = h->audit_wifi_count(h->app_ctx);
    if(p->ap_reuse && count > 0) {
        p->ap_reuse = false;
        build_fn(p);
        const int sel = h->audit_wifi_get_selected(h->app_ctx);
        G5PluginApInfo ap;
        if(sel >= 0 && sel < count &&
           (!five_g_only || (h->audit_wifi_get_ap(h->app_ctx, sel, &ap) && ap.channel > 14))) {
            submenu_set_selected_item(h->submenu, (uint32_t)sel);
        }
        return;
    }
    p->ap_reuse = false;
    if(h->audit_wifi_sweep_done(h->app_ctx)) {
        if(!h->uart_port_busy(h->app_ctx)) {
            h->uart_send(h->app_ctx, "STOP\n", 5u);
        }
        if(sort_on_cache) h->audit_wifi_sort(h->app_ctx);
        build_fn(p);
        return;
    }
    scan_fn(p);
}

static void handshake_ap_item_callback(void* context, uint32_t index) {
    audit_picker_item_pick((G5AuditPluginApp*)context, index, G5_AUDIT_SCENE_HS_CAPTURE);
}

static void handshake_select_scene_on_enter(G5AuditPluginApp* p) {
    audit_picker_enter(p, true, false, handshake_build_menu, handshake_scan_aps);
}

static bool handshake_select_scene_on_event(G5AuditPluginApp* p, SceneManagerEvent event) {
    return audit_picker_select_on_event(
        p, event, G5_PLUGIN_SCAN_MODE_HS_PICK, handshake_scan_aps, handshake_scan_finish);
}

static void audit_picker_select_on_exit(G5AuditPluginApp* p, uint8_t mode) {
    const G5PluginHost* h = p->host;
    if(h->audit_scan_is_mode(h->app_ctx, mode)) {
        h->audit_picker_scan_stop(h->app_ctx);
        h->uart_send(h->app_ctx, "STOP\n", 5u);
    } else {
        h->led_reset(h->app_ctx);
    }
    submenu_reset(h->submenu);
}

static void handshake_select_scene_on_exit(G5AuditPluginApp* p) {
    audit_picker_select_on_exit(p, G5_PLUGIN_SCAN_MODE_HS_PICK);
}

static const char* handshake_result_ui(const G5AuditPluginApp* p) {
    static const char* const kRes[] = {
        "Capture stopped",
        "Valid capture",
        "Valid capture",
        "No valid EAPOL",
        "No target beacon",
        "Missing client M2",
        "Missing AP nonce",
        "Mixed client frames",
        "Replay mismatch",
        "Bad nonce / MIC",
        "Wrong target",
        "Malformed EAPOL",
        "UART frame loss",
        "Capture overflow",
    };
    if(p->hs_error[0]) return p->hs_error;
    return ((size_t)p->hs_quality.result < COUNT_OF(kRes)) ? kRes[p->hs_quality.result] : kRes[0];
}

static void handshake_draw(G5AuditPluginApp* p) {
    const G5PluginHost* h = p->host;
    widget_reset(h->widget);
    char line[96];
    audit_w_center(h->widget, 2, FontPrimary, "Handshake");
    snprintf(line, sizeof(line), "%s  ch%d", p->hs_ssid, p->hs_channel);
    audit_w_center(h->widget, 16, FontSecondary, line);

    bool locked = audit_lock(p);
    uint8_t msg_mask = g5_cq_message_mask(&p->hs_quality);
    int eapol_count = p->hs_eapol_count;
    bool have_beacon = p->hs_have_beacon;
    bool has_pair = g5_cq_has_pair(&p->hs_quality);
    G5CqPair pair = p->hs_quality.pair;
    audit_unlock(p, locked);

    if(p->hs_done) {
        if(p->hs_path[0] != '\0') {
            const char* fn = strrchr(p->hs_path, '/');
            fn = fn ? fn + 1 : p->hs_path;
            audit_w_center(h->widget, 27, FontSecondary, "Valid Handshake Saved!");
            snprintf(line, sizeof(line), "%s  %.64s", g5_cq_pair_name(pair), fn);
            widget_add_text_box_element(
                h->widget, 0, 39, 128, 25, AlignLeft, AlignTop, line, false);
        } else {
            audit_w_center(h->widget, 31, FontSecondary, "Partial / rejected");
            audit_w_center(h->widget, 45, FontSecondary, handshake_result_ui(p));
        }
    } else if(p->hs_stopping) {
        char mstr[8];
        audit_hs_m_str(msg_mask, mstr, sizeof(mstr));
        snprintf(line, sizeof(line), "Stopping %d  %s", eapol_count, mstr);
        audit_w_center(h->widget, 30, FontSecondary, line);
        audit_w_center(h->widget, 46, FontSecondary, "Validating evidence...");
    } else {
        char mstr[8];
        audit_hs_m_str(msg_mask, mstr, sizeof(mstr));
        snprintf(line, sizeof(line), "EAPOL:%d%s  %s", eapol_count, have_beacon ? " B" : "", mstr);
        audit_w_center(h->widget, 28, FontSecondary, line);
        if(has_pair) {
            snprintf(line, sizeof(line), "Valid %s - Back", g5_cq_pair_name(pair));
            audit_w_center(h->widget, 41, FontSecondary, line);
        } else {
            audit_w_center(
                h->widget,
                41,
                FontSecondary,
                (p->hs_channel > 0 && p->hs_channel <= 14) ? "2.4G weak; 5G best" :
                                                             "Reconnect a client");
        }
    }
    view_dispatcher_switch_to_view(
        h->view_dispatcher, h->shared_view_ids[G5_SHARED_VIEW_HANDSHAKE]);
}

static void handshake_capture_scene_on_enter(G5AuditPluginApp* p) {
    const G5PluginHost* h = p->host;
    p->session_id[0] = '\0';
    audit_load_selected_ap(
        p, p->hs_ssid, sizeof(p->hs_ssid), p->hs_bssid, sizeof(p->hs_bssid), &p->hs_channel);

    if(!h->audit_ch_is_tx_allowed(h->app_ctx, p->hs_channel)) {
        p->ap_reuse = true;
        p->hs_done = true;
        p->hs_path[0] = '\0';
        snprintf(
            p->hs_error,
            sizeof(p->hs_error),
            "%s",
            h->audit_ch_block_short(h->audit_ch_cap(p->hs_channel)));
        h->led_reset(h->app_ctx);
        handshake_draw(p);
        return;
    }

    audit_hs_begin(p);
    p->hs_led_eapol_seen = 0;
    if(!p->hs_buf) {
        p->ap_reuse = true;
        p->hs_done = true;
        snprintf(p->hs_error, sizeof(p->hs_error), "Out of memory");
        h->led_reset(h->app_ctx);
        handshake_draw(p);
        return;
    }

    char cmd[40];
    snprintf(cmd, sizeof(cmd), "CAPTURE %s %d\n", p->hs_bssid, p->hs_channel);
    h->uart_send(h->app_ctx, cmd, strlen(cmd));
    h->led_set_state(h->app_ctx, (uint8_t)G5_FLED_CAPTURE_HS, 0u);
    handshake_draw(p);
}

static bool handshake_capture_scene_on_event(G5AuditPluginApp* p, SceneManagerEvent event) {
    const G5PluginHost* h = p->host;
    if(event.type == SceneManagerEventTypeBack) {
        if(p->hs_done) {
            p->ap_reuse = true;
            return false;
        }
        if(p->hs_user_cancel_sent) {
            h->uart_send(h->app_ctx, "CAPSTOP\n", 8u);
            p->hs_done = true;
            audit_hs_abort(p);
            h->led_reset(h->app_ctx);
            p->ap_reuse = true;
            return false;
        }
        h->uart_send(h->app_ctx, "CAPSTOP\n", 8u);
        p->hs_stopping = true;
        p->hs_user_cancel_sent = true;
        handshake_draw(p);
        return true;
    }
    if(event.type == SceneManagerEventTypeCustom) {
        switch(event.event) {
        case G5_EVT_HS_UPDATE: {
            int eapol_count = 0;
            bool ready = false;
            audit_hs_poll_internal(p, &eapol_count, &ready);
            if(!p->hs_done && !p->hs_stopping && eapol_count > p->hs_led_eapol_seen) {
                p->hs_led_eapol_seen = eapol_count;
                h->led_event(h->app_ctx, (uint8_t)G5_FLED_EVT_EAPOL_HIT);
                h->led_set_state(h->app_ctx, (uint8_t)G5_FLED_CAPTURE_HS, (uint8_t)eapol_count);
            }
            if(!p->hs_done && !p->hs_stopping && ready) {
                p->hs_stopping = true;
                h->uart_send(h->app_ctx, "CAPSTOP\n", 8u);
            }
            handshake_draw(p);
            return true;
        }
        case G5_EVT_HS_DONE: {
            const bool flushed = audit_hs_flush(p);
            p->hs_done = true;
            h->led_reset(h->app_ctx);
            if(flushed) {
                h->led_event(h->app_ctx, (uint8_t)G5_FLED_EVT_HS_COMPLETE);
            }
            handshake_draw(p);
            return true;
        }
        case G5_EVT_HS_ERROR:
            p->hs_done = true;
            audit_hs_abort(p);
            h->led_reset(h->app_ctx);
            handshake_draw(p);
            return true;
        default:
            break;
        }
    }
    return false;
}

static void handshake_capture_scene_on_exit(G5AuditPluginApp* p) {
    const G5PluginHost* h = p->host;
    if(!p->hs_done) {
        h->uart_send(h->app_ctx, "CAPSTOP\n", 8u);
        p->hs_done = true;
        audit_hs_abort(p);
    }
    h->led_reset(h->app_ctx);
    widget_reset(h->widget);
}

/* ---- Standalone PMKID scenes --------------------------------------------- */

static void pmkid_ap_item_callback(void* context, uint32_t index);
static void pmkid_build_menu(G5AuditPluginApp* p);

static void pmkid_scan_aps(G5AuditPluginApp* p) {
    const G5PluginHost* h = p->host;
    if(h->uart_port_busy(h->app_ctx)) {
        pmkid_build_menu(p);
        return;
    }
    h->audit_picker_scan_start(h->app_ctx, G5_PLUGIN_SCAN_MODE_PMKID_PICK);
}

static void pmkid_scan_finish(G5AuditPluginApp* p) {
    p->host->audit_picker_scan_finish(p->host->app_ctx, true);
    pmkid_build_menu(p);
}

static void pmkid_build_menu(G5AuditPluginApp* p) {
    audit_picker_build(p, "PMKID by signal", pmkid_ap_item_callback, false, false, true);
}

static void pmkid_ap_item_callback(void* context, uint32_t index) {
    audit_picker_item_pick((G5AuditPluginApp*)context, index, G5_AUDIT_SCENE_PMKID_CAPTURE);
}

static void pmkid_select_scene_on_enter(G5AuditPluginApp* p) {
    audit_picker_enter(p, false, true, pmkid_build_menu, pmkid_scan_aps);
}

static bool pmkid_select_scene_on_event(G5AuditPluginApp* p, SceneManagerEvent event) {
    return audit_picker_select_on_event(
        p, event, G5_PLUGIN_SCAN_MODE_PMKID_PICK, pmkid_scan_aps, pmkid_scan_finish);
}

static void pmkid_select_scene_on_exit(G5AuditPluginApp* p) {
    audit_picker_select_on_exit(p, G5_PLUGIN_SCAN_MODE_PMKID_PICK);
}

static void pmkid_draw(G5AuditPluginApp* p) {
    const G5PluginHost* h = p->host;
    widget_reset(h->widget);
    char line[96];
    audit_w_center(h->widget, 2, FontPrimary, "PMKID");
    snprintf(line, sizeof(line), "%s  ch%d", p->pmkid_ssid, p->pmkid_channel);
    audit_w_center(h->widget, 16, FontSecondary, line);

    if(p->pmkid_done) {
        char reason[24] = {0};
        bool locked = audit_lock(p);
        snprintf(reason, sizeof(reason), "%s", p->pmkid_report.reason);
        audit_unlock(p, locked);

        audit_w_center(h->widget, 30, FontSecondary, pmkid_state_ui(p->pmkid_state));
        if(p->pmkid_state == G5PmkidValid && p->pmkid_path[0]) {
            const char* fn = strrchr(p->pmkid_path, '/');
            widget_add_text_box_element(
                h->widget, 0, 42, 128, 22, AlignLeft, AlignTop, fn ? fn + 1 : p->pmkid_path, false);
        } else if(reason[0]) {
            audit_w_center(h->widget, 46, FontSecondary, reason);
        }
    } else {
        audit_w_center(h->widget, 32, FontSecondary, "Auth/Assoc -> M1...");
        audit_w_center(h->widget, 46, FontSecondary, "Back to stop");
    }
    view_dispatcher_switch_to_view(
        h->view_dispatcher, h->shared_view_ids[G5_SHARED_VIEW_HANDSHAKE]);
}

static void pmkid_capture_scene_on_enter(G5AuditPluginApp* p) {
    const G5PluginHost* h = p->host;
    p->session_id[0] = '\0';
    audit_load_selected_ap(
        p,
        p->pmkid_ssid,
        sizeof(p->pmkid_ssid),
        p->pmkid_bssid,
        sizeof(p->pmkid_bssid),
        &p->pmkid_channel);

    if(!h->audit_ch_is_tx_allowed(h->app_ctx, p->pmkid_channel)) {
        bool locked =
            p->hs_mutex && furi_mutex_acquire(p->hs_mutex, FuriWaitForever) == FuriStatusOk;
        memset(&p->pmkid_report, 0, sizeof(p->pmkid_report));
        snprintf(
            p->pmkid_report.reason,
            sizeof(p->pmkid_report.reason),
            "%s",
            h->audit_ch_block_short(h->audit_ch_cap(p->pmkid_channel)));
        p->pmkid_rx_open = false;
        if(locked) furi_mutex_release(p->hs_mutex);
        p->ap_reuse = true;
        p->pmkid_done = true;
        p->pmkid_state = G5PmkidError;
        p->pmkid_path[0] = '\0';
        h->led_reset(h->app_ctx);
        pmkid_draw(p);
        return;
    }

    audit_pmkid_start_internal(p, p->pmkid_ssid, p->pmkid_bssid, p->pmkid_channel);
    h->led_set_state(h->app_ctx, (uint8_t)G5_FLED_CAPTURE_PMKID, 0u);
    pmkid_draw(p);
}

static bool pmkid_capture_scene_on_event(G5AuditPluginApp* p, SceneManagerEvent event) {
    const G5PluginHost* h = p->host;
    if(event.type == SceneManagerEventTypeBack) {
        p->ap_reuse = true;
        return false;
    }
    if(event.type == SceneManagerEventTypeCustom) {
        switch(event.event) {
        case G5_EVT_PMKID_UPDATE:
            if(!p->pmkid_done) {
                h->led_set_state(h->app_ctx, (uint8_t)G5_FLED_CAPTURE_PMKID, p->pmkid_stage);
            }
            pmkid_draw(p);
            return true;
        case G5_EVT_PMKID_DONE:
            audit_pmkid_finish_internal(p, NULL);
            h->led_reset(h->app_ctx);
            if(p->pmkid_state == G5PmkidValid) {
                h->led_event(h->app_ctx, (uint8_t)G5_FLED_EVT_PMKID_WIN);
            }
            pmkid_draw(p);
            return true;
        default:
            break;
        }
    }
    return false;
}

static void pmkid_capture_scene_on_exit(G5AuditPluginApp* p) {
    const G5PluginHost* h = p->host;
    if(!p->pmkid_done) {
        h->uart_send(h->app_ctx, "STOP\n", 5u);
        p->pmkid_done = true;
    }
    audit_pmkid_set_rx_open(p, false);
    h->led_reset(h->app_ctx);
    widget_reset(h->widget);
}

/* ---- UART RX worker handler (called under host plugin_rx_mutex) ---------- */

static bool audit_plugin_on_uart_line(void* ctx, const char* line, uint32_t* out_custom_event) {
    G5AuditPluginApp* p = ctx;
    if(!p || !line) return false;

    const bool is_frame = (strncmp(line, "HSFRAME:", 8) == 0);
    const bool is_beacon = !is_frame && (strncmp(line, "HSBEACON:", 9) == 0);
    if(is_frame || is_beacon) {
        bool notify = false;
        if(audit_lock(p)) {
            size_t n = 0u;
            const char* hex = line + (is_frame ? 8 : 9);
            if(p->hs_rx_open && p->hs_buf && p->hs_decode &&
               g5_cq_hex_decode_exact(hex, p->hs_decode, G5_CQ_MAX_FRAME_BYTES, &n)) {
                if(is_frame) {
                    if(audit_hs_add_frame(p, p->hs_decode, n)) {
                        p->hs_eapol_count++;
                        g5_cq_ingest_frame(&p->hs_quality, p->hs_decode, n);
                    } else {
                        p->hs_buffer_complete = false;
                        g5_cq_note_wire_overflow(&p->hs_quality);
                    }
                    notify = true;
                } else {
                    const bool had_beacon = p->hs_quality.beacon_valid;
                    if(g5_cq_ingest_beacon(&p->hs_quality, p->hs_decode, n)) {
                        if(audit_hs_add_frame(p, p->hs_decode, n)) {
                            p->hs_have_beacon = true;
                        } else {
                            p->hs_quality.beacon_valid = had_beacon;
                            p->hs_buffer_complete = false;
                        }
                        notify = true;
                    }
                }
            }
            audit_unlock(p, true);
        }
        if(notify && out_custom_event) *out_custom_event = G5_EVT_HS_UPDATE;
        return true;
    }
    if(strncmp(line, "HSDONE:", 7) == 0) {
        const char* count_text = line + 7;
        char* end = NULL;
        long count = strtol(count_text, &end, 10);
        const int parsed_count =
            (end != count_text && *end == '\0' && count >= 0 && count <= 65535) ? (int)count : -1;
        bool notify = false;
        if(audit_lock(p)) {
            if(p->hs_rx_open) {
                p->hs_rx_open = false;
                p->hs_reported_count = parsed_count;
                g5_cq_finish(&p->hs_quality, p->hs_reported_count);
                notify = true;
            }
            audit_unlock(p, true);
        }
        if(notify && out_custom_event) *out_custom_event = G5_EVT_HS_DONE;
        return true;
    }
    if(strncmp(line, "HSERR:", 6) == 0) {
        bool notify = false;
        if(audit_lock(p)) {
            if(p->hs_rx_open) {
                p->hs_rx_open = false;
                audit_copy_str(p->hs_error, sizeof(p->hs_error), line + 6);
                notify = true;
            }
            audit_unlock(p, true);
        }
        if(notify && out_custom_event) *out_custom_event = G5_EVT_HS_ERROR;
        return true;
    }
    if(strncmp(line, "PMKID:", 6) == 0) {
        uint32_t ev = 0u;
        if(audit_lock(p)) {
            if(p->pmkid_rx_open) {
                if(strncmp(line + 6, "st=", 3) == 0) {
                    const char* st = line + 9;
                    static const char* const kSt[4] = {"sync", "auth", "assoc", "waitm1"};
                    for(uint8_t i = 0u; i < 4u; i++) {
                        if(strncmp(st, kSt[i], strlen(kSt[i])) == 0) {
                            p->pmkid_stage = i;
                            break;
                        }
                    }
                }
                if(g5_pmkid_parse_line(line, &p->pmkid_report)) {
                    p->pmkid_rx_open = false;
                    ev = G5_EVT_PMKID_DONE;
                } else if(p->pmkid_report.state == G5PmkidPending) {
                    ev = G5_EVT_PMKID_UPDATE;
                }
            }
            audit_unlock(p, true);
        }
        if(ev && out_custom_event) *out_custom_event = ev;
        return true;
    }
    return false;
}

/* ---- Plugin lifecycle & vtable ------------------------------------------- */

static void* audit_plugin_create(const G5PluginHost* host) {
    if(!host || host->abi_version != G5_PLUGIN_API_VER) return NULL;
    G5AuditPluginApp* p = calloc(1u, sizeof(G5AuditPluginApp));
    if(!p) return NULL;
    p->host = host;
    p->timer = furi_timer_alloc(audit_timer_callback, FuriTimerTypePeriodic, p);
    p->hs_mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    if(!p->timer || !p->hs_mutex) {
        if(p->timer) furi_timer_free(p->timer);
        if(p->hs_mutex) furi_mutex_free(p->hs_mutex);
        free(p);
        return NULL;
    }
    p->audit_next = G5AuditNextStop;
    p->audit_path = G5AuditPathNone;
    p->audit_result = G5AuditResultNone;
    p->audit_wait_kind = AUDIT_WAIT_NONE;
    p->hs_done = true;
    p->hs_reported_count = -1;
    p->hs_buffer_complete = true;
    p->pmkid_done = true;
    g5_cq_reset(&p->hs_quality, NULL);
    return p;
}

static void audit_plugin_destroy(void* ctx) {
    G5AuditPluginApp* p = ctx;
    if(!p) return;
    if(p->timer) {
        furi_timer_stop(p->timer);
        furi_timer_free(p->timer);
        p->timer = NULL;
    }
    const G5PluginHost* h = p->host;
    if(h) {
        if(p->audit_wait_kind == AUDIT_WAIT_LISTAP) {
            h->uart_send(h->app_ctx, "STOP\n", 5u);
            h->audit_listap_abort(h->app_ctx);
        }
        if(h->audit_scan_is_mode(h->app_ctx, G5_PLUGIN_SCAN_MODE_HS_PICK) ||
           h->audit_scan_is_mode(h->app_ctx, G5_PLUGIN_SCAN_MODE_PMKID_PICK)) {
            h->audit_picker_scan_stop(h->app_ctx);
            h->uart_send(h->app_ctx, "STOP\n", 5u);
        }
        if(p->audit_wait_kind == AUDIT_WAIT_STASCAN) {
            h->audit_sta_stop(h->app_ctx, false);
            h->uart_send(h->app_ctx, "STOP\n", 5u);
        }
        if(!p->hs_done || p->hs_buf || p->hs_decode) {
            if(!p->hs_done) h->uart_send(h->app_ctx, "CAPSTOP\n", 8u);
            p->hs_done = true;
            audit_hs_abort(p);
        }
        if(!p->pmkid_done || p->pmkid_rx_open) {
            if(!p->pmkid_done) h->uart_send(h->app_ctx, "STOP\n", 5u);
            p->pmkid_done = true;
            audit_pmkid_set_rx_open(p, false);
        }
        h->led_reset(h->app_ctx);
        if(h->submenu) submenu_reset(h->submenu);
        if(h->widget) widget_reset(h->widget);
    } else {
        audit_hs_abort(p);
    }
    if(p->hs_mutex) {
        furi_mutex_free(p->hs_mutex);
        p->hs_mutex = NULL;
    }
    free(p);
}

static void audit_plugin_on_scene_enter(void* ctx, uint8_t local_scene) {
    static void (*const kEnter[G5_AUDIT_SCENE_COUNT])(G5AuditPluginApp*) = {
        audit_select_scene_on_enter,
        audit_run_scene_on_enter,
        handshake_select_scene_on_enter,
        handshake_capture_scene_on_enter,
        pmkid_select_scene_on_enter,
        pmkid_capture_scene_on_enter,
    };
    if(ctx && local_scene < G5_AUDIT_SCENE_COUNT) kEnter[local_scene]((G5AuditPluginApp*)ctx);
}

static bool audit_plugin_on_scene_event(void* ctx, uint8_t local_scene, SceneManagerEvent event) {
    static bool (*const kEvent[G5_AUDIT_SCENE_COUNT])(G5AuditPluginApp*, SceneManagerEvent) = {
        audit_select_scene_on_event,
        audit_run_scene_on_event,
        handshake_select_scene_on_event,
        handshake_capture_scene_on_event,
        pmkid_select_scene_on_event,
        pmkid_capture_scene_on_event,
    };
    return (ctx && local_scene < G5_AUDIT_SCENE_COUNT) ?
               kEvent[local_scene]((G5AuditPluginApp*)ctx, event) :
               false;
}

static void audit_plugin_on_scene_exit(void* ctx, uint8_t local_scene) {
    static void (*const kExit[G5_AUDIT_SCENE_COUNT])(G5AuditPluginApp*) = {
        audit_select_scene_on_exit,
        audit_run_scene_on_exit,
        handshake_select_scene_on_exit,
        handshake_capture_scene_on_exit,
        pmkid_select_scene_on_exit,
        pmkid_capture_scene_on_exit,
    };
    if(ctx && local_scene < G5_AUDIT_SCENE_COUNT) kExit[local_scene]((G5AuditPluginApp*)ctx);
}

static const G5PluginVtable kAuditPluginVtable = {
    .abi_version = G5_PLUGIN_API_VER,
    .kind = G5_PLUGIN_AUDIT,
    .create = audit_plugin_create,
    .destroy = audit_plugin_destroy,
    .on_scene_enter = audit_plugin_on_scene_enter,
    .on_scene_event = audit_plugin_on_scene_event,
    .on_scene_exit = audit_plugin_on_scene_exit,
    .on_uart_line = audit_plugin_on_uart_line,
};

static const FlipperAppPluginDescriptor kAuditPluginDescriptor = {
    .appid = G5_PLUGIN_APP_ID,
    .ep_api_version = G5_PLUGIN_API_VER,
    .entry_point = &kAuditPluginVtable,
};

const FlipperAppPluginDescriptor* g5_audit_plugin_ep(void) {
    return &kAuditPluginDescriptor;
}
