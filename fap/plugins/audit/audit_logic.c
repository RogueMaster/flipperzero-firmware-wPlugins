/*
 * 5Ghost WiFi Lab — Guided Audit decision tree, result mapping, labels, and
 * audit sidecar JSON builder (compiled into 5ghost_plugin_audit.fal and linked
 * into host C11 unit tests with zero code duplication).
 */
#include "../../guided_audit.h"
#include "../../evidence_pack.h"

#include <stdio.h>
#include <string.h>

static bool audit_json_field_safe(const char* s) {
    if(!s) return false;
    for(const unsigned char* p = (const unsigned char*)s; *p; p++) {
        if(*p < 0x20 || *p == 0x7f || *p == '"' || *p == '\\') return false;
    }
    return true;
}

const char* g5_audit_path_name(G5AuditPath path) {
    switch(path) {
    case G5AuditPathHs:
        return "hs";
    case G5AuditPathPmkid:
        return "pmkid";
    case G5AuditPathNone:
        return "none";
    }
    return "none";
}

const char* g5_audit_result_name(G5AuditResult result) {
    switch(result) {
    case G5AuditResultComplete:
        return "complete";
    case G5AuditResultPartial:
        return "partial";
    case G5AuditResultUnsupported:
        return "unsupported";
    case G5AuditResultTimeout:
        return "timeout";
    case G5AuditResultBlocked:
        return "blocked";
    case G5AuditResultNone:
        return "none";
    }
    return "none";
}

const char* g5_audit_next_name(G5AuditNext next) {
    switch(next) {
    case G5AuditNextStascan:
        return "STA";
    case G5AuditNextCapture:
        return "HS";
    case G5AuditNextPmkid:
        return "PMKID";
    case G5AuditNextStop:
        return "";
    }
    return "";
}

const char* g5_audit_result_label(G5AuditResult result) {
    switch(result) {
    case G5AuditResultComplete:
        return "Complete";
    case G5AuditResultPartial:
        return "Partial";
    case G5AuditResultUnsupported:
        return "Unsupported";
    case G5AuditResultTimeout:
        return "Timeout";
    case G5AuditResultBlocked:
        return "Blocked";
    case G5AuditResultNone:
        return "";
    }
    return "";
}

const char* g5_audit_tx_verb(G5AuditNext next) {
    switch(next) {
    case G5AuditNextStascan:
        return "STASCAN";
    case G5AuditNextCapture:
        return "CAPTURE";
    case G5AuditNextPmkid:
        return "PMKID";
    case G5AuditNextStop:
        return "";
    }
    return "";
}

G5AuditDecision g5_audit_decide_ex(const G5AuditFacts* facts, bool tx_ch_ok) {
    G5AuditDecision d = {
        .next = G5AuditNextStop,
        .path = G5AuditPathNone,
        .result = G5AuditResultNone,
    };
    if(!facts || !facts->listap_ok) {
        d.result = G5AuditResultTimeout;
        return d;
    }
    if(!tx_ch_ok) {
        d.result = G5AuditResultUnsupported;
        return d;
    }
    if(facts->is_eap) {
        d.result = G5AuditResultBlocked;
        return d;
    }
    if(facts->pmf >= 2) {
        d.next = G5AuditNextPmkid;
        d.path = G5AuditPathPmkid;
        return d;
    }
    if(facts->stascan_timed_out) {
        d.result = G5AuditResultTimeout;
        return d;
    }
    if(!facts->stascan_done) {
        d.next = G5AuditNextStascan;
        return d;
    }
    if(facts->sta_count > 0) {
        d.next = G5AuditNextCapture;
        d.path = G5AuditPathHs;
        return d;
    }
    d.next = G5AuditNextPmkid;
    d.path = G5AuditPathPmkid;
    return d;
}

G5AuditResult g5_audit_map_hs(bool quality_valid, bool have_pcap, bool have_json) {
    if(quality_valid && have_pcap && have_json) return G5AuditResultComplete;
    if(have_json) return G5AuditResultPartial;
    return G5AuditResultTimeout;
}

G5AuditResult g5_audit_map_pmkid(
    G5PmkidState state,
    const char* reason,
    bool have_22000,
    bool have_json) {
    if(state == G5PmkidValid) {
        if(have_22000 && have_json) return G5AuditResultComplete;
        if(have_json) return G5AuditResultPartial;
        return G5AuditResultTimeout;
    }
    if(state == G5PmkidPartial || state == G5PmkidDuplicate) return G5AuditResultPartial;
    if(state == G5PmkidUnsupported) {
        if(reason && strcmp(reason, "pmf-required") == 0) return G5AuditResultBlocked;
        return G5AuditResultUnsupported;
    }
    return G5AuditResultTimeout;
}

size_t g5_audit_build_audit_json_ex(
    const G5AuditJsonIn* in,
    bool tx_ch_ok,
    const G5AuditJsonOps* ops,
    char* out,
    size_t cap) {
    if(!in || !ops || !ops->session_id_valid || !ops->json_escape || !ops->audit_basename ||
       !out || cap == 0) {
        return 0;
    }
    out[0] = '\0';
    if(!ops->session_id_valid(in->session_id)) return 0;
    if(!in->bssid || !audit_json_field_safe(in->bssid)) return 0;

    char escaped_ssid[96];
    char escaped_fw[48];
    char escaped_caps[32];
    size_t escaped_length = 0;
    if(!ops->json_escape(in->ssid ? in->ssid : "", escaped_ssid, sizeof(escaped_ssid), &escaped_length))
        return 0;
    if(!ops->json_escape(
           in->fw_version ? in->fw_version : "", escaped_fw, sizeof(escaped_fw), &escaped_length))
        return 0;
    if(!ops->json_escape(
           in->fw_caps ? in->fw_caps : "", escaped_caps, sizeof(escaped_caps), &escaped_length))
        return 0;

    const G5AuditPath path = tx_ch_ok ? in->path : G5AuditPathNone;
    G5AuditResult result = in->result;
    if(!tx_ch_ok &&
       (result == G5AuditResultComplete || result == G5AuditResultPartial ||
        (in->path != G5AuditPathNone && result == G5AuditResultNone))) {
        result = G5AuditResultUnsupported;
    }
    const bool have_capture_pcap = tx_ch_ok && in->have_capture_pcap;
    const bool have_capture_json = tx_ch_ok && in->have_capture_json;
    const bool have_pmkid_22000 = tx_ch_ok && in->have_pmkid_22000;
    const bool have_pmkid_json = tx_ch_ok && in->have_pmkid_json;

    char capture_pcap[G5_AUDIT_BASENAME_MAX];
    char capture_json[G5_AUDIT_BASENAME_MAX];
    char pmkid_22000[G5_AUDIT_BASENAME_MAX];
    char pmkid_json[G5_AUDIT_BASENAME_MAX];
    char audit_name[G5_AUDIT_BASENAME_MAX];
    if(ops->audit_basename(G5AuditFileAuditJson, in->session_id, audit_name, sizeof(audit_name)) ==
       0)
        return 0;
    if(have_capture_pcap &&
       ops->audit_basename(
           G5AuditFileCapturePcap, in->session_id, capture_pcap, sizeof(capture_pcap)) == 0)
        return 0;
    if(have_capture_json &&
       ops->audit_basename(
           G5AuditFileCaptureJson, in->session_id, capture_json, sizeof(capture_json)) == 0)
        return 0;
    if(have_pmkid_22000 &&
       ops->audit_basename(
           G5AuditFilePmkid22000, in->session_id, pmkid_22000, sizeof(pmkid_22000)) == 0)
        return 0;
    if(have_pmkid_json &&
       ops->audit_basename(
           G5AuditFilePmkidJson, in->session_id, pmkid_json, sizeof(pmkid_json)) == 0)
        return 0;

    const int n = snprintf(
        out,
        cap,
        "{\n"
        "  \"schema\":\"%s\",\n"
        "  \"session_id\":\"%s\",\n"
        "  \"kind\":\"guided_audit\",\n"
        "  \"path\":\"%s\",\n"
        "  \"result\":\"%s\",\n"
        "  \"target\":{\"ssid\":\"%s\",\"bssid\":\"%s\",\"channel\":%d,\"pmf\":%d},\n"
        "  \"firmware\":{\"version\":\"%s\",\"caps\":\"%s\"},\n"
        "  \"artifacts\":{\"audit\":\"%s\",\"pcap\":%s%s%s,\"capture_json\":%s%s%s,"
        "\"hc22000\":%s%s%s,\"pmkid_json\":%s%s%s}\n"
        "}\n",
        G5_AUDIT_SCHEMA,
        in->session_id,
        g5_audit_path_name(path),
        g5_audit_result_name(result),
        escaped_ssid,
        in->bssid,
        in->channel,
        in->pmf,
        escaped_fw,
        escaped_caps,
        audit_name,
        have_capture_pcap ? "\"" : "",
        have_capture_pcap ? capture_pcap : "null",
        have_capture_pcap ? "\"" : "",
        have_capture_json ? "\"" : "",
        have_capture_json ? capture_json : "null",
        have_capture_json ? "\"" : "",
        have_pmkid_22000 ? "\"" : "",
        have_pmkid_22000 ? pmkid_22000 : "null",
        have_pmkid_22000 ? "\"" : "",
        have_pmkid_json ? "\"" : "",
        have_pmkid_json ? pmkid_json : "null",
        have_pmkid_json ? "\"" : "");
    if(n < 0 || (size_t)n >= cap) {
        out[0] = '\0';
        return 0;
    }
    return (size_t)n;
}

static const char* audit_or_empty(const char* s) {
    return s ? s : "";
}

static const char* audit_safe_or_blank(const char* s) {
    return audit_json_field_safe(audit_or_empty(s)) ? audit_or_empty(s) : "";
}

size_t g5_audit_build_pmkid_json_ex(
    const G5PmkidJsonIn* in,
    bool tx_ch_ok,
    const G5AuditJsonOps* ops,
    char* out,
    size_t cap) {
    if(!in || !ops || !ops->session_id_valid || !ops->json_escape || !ops->audit_basename ||
       !out || cap == 0) {
        return 0;
    }
    out[0] = '\0';
    if(!ops->session_id_valid(in->session_id)) return 0;
    if(!in->result || !audit_json_field_safe(in->result)) return 0;
    if(!in->bssid || !audit_json_field_safe(in->bssid)) return 0;
    if(!tx_ch_ok) return 0;

    char escaped_ssid[96];
    char escaped_fw[48];
    char escaped_caps[32];
    size_t escaped_length = 0;
    if(!ops->json_escape(
           audit_or_empty(in->ssid), escaped_ssid, sizeof(escaped_ssid), &escaped_length))
        return 0;
    if(!ops->json_escape(
           audit_or_empty(in->fw_version), escaped_fw, sizeof(escaped_fw), &escaped_length))
        return 0;
    if(!ops->json_escape(
           audit_or_empty(in->fw_caps), escaped_caps, sizeof(escaped_caps), &escaped_length))
        return 0;

    char hc_name[G5_AUDIT_BASENAME_MAX];
    hc_name[0] = '\0';
    if(in->have_22000) {
        if(ops->audit_basename(
               G5AuditFilePmkid22000, in->session_id, hc_name, sizeof(hc_name)) == 0)
            return 0;
    }

    const int n = snprintf(
        out,
        cap,
        "{\n"
        "  \"schema\":\"%s\",\n"
        "  \"session_id\":\"%s\",\n"
        "  \"kind\":\"pmkid\",\n"
        "  \"result\":\"%s\",\n"
        "  \"target\":{\"ssid\":\"%s\",\"bssid\":\"%s\",\"channel\":%d},\n"
        "  \"firmware\":{\"version\":\"%s\",\"caps\":\"%s\"},\n"
        "  \"quality\":{\"state\":\"%s\",\"reason\":\"%s\",\"essid_hex\":\"%s\",\"pmkid\":\"%s\"},\n"
        "  \"artifacts\":{\"hc22000\":%s%s%s}\n"
        "}\n",
        G5_CAPTURE_SCHEMA,
        in->session_id,
        in->result,
        escaped_ssid,
        in->bssid,
        in->channel,
        escaped_fw,
        escaped_caps,
        in->result,
        audit_safe_or_blank(in->reason),
        audit_safe_or_blank(in->essid_hex),
        audit_safe_or_blank(in->pmkid_hex),
        in->have_22000 ? "\"" : "",
        in->have_22000 ? hc_name : "null",
        in->have_22000 ? "\"" : "");
    if(n < 0 || (size_t)n >= cap) {
        out[0] = '\0';
        return 0;
    }
    return (size_t)n;
}

#ifndef G5_AUDIT_PLUGIN_ONLY
G5AuditDecision g5_audit_decide(const G5AuditFacts* facts) {
    const bool tx_ok = facts ? g5_audit_valid_tx_ch(facts->channel) : false;
    return g5_audit_decide_ex(facts, tx_ok);
}

size_t g5_audit_build_pmkid_json(const G5PmkidJsonIn* in, char* out, size_t cap) {
    static const G5AuditJsonOps kHostOps = {
        .session_id_valid = g5_session_id_valid,
        .json_escape = g5_evidence_json_escape,
        .audit_basename = g5_audit_basename,
    };
    const bool tx_ok = in ? g5_audit_valid_tx_ch(in->channel) : false;
    return g5_audit_build_pmkid_json_ex(in, tx_ok, &kHostOps, out, cap);
}

size_t g5_audit_build_audit_json(const G5AuditJsonIn* in, char* out, size_t cap) {
    static const G5AuditJsonOps kHostOps = {
        .session_id_valid = g5_session_id_valid,
        .json_escape = g5_evidence_json_escape,
        .audit_basename = g5_audit_basename,
    };
    const bool tx_ok = in ? g5_audit_valid_tx_ch(in->channel) : false;
    return g5_audit_build_audit_json_ex(in, tx_ok, &kHostOps, out, cap);
}
#endif
