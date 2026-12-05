/*
 * session.json text only. Channel class and transmit permission are the
 * existing region tables, not caller strings.
 */
#include "session_json.h"

#include "guided_audit.h"

#include <stdio.h>

static bool bssid_ok(const char* s) {
    int i;

    if(!s) return false;
    for(i = 0; i < 17; i++) {
        const unsigned char c = (unsigned char)s[i];
        if(c == '\0') return false;
        if((i % 3) == 2) {
            if(c != ':') return false;
        } else if(!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'F') || (c >= 'a' && c <= 'f'))) {
            return false;
        }
    }
    return s[17] == '\0';
}

static const char* region_name(int region) {
    switch(region) {
    case G5AuditRegionLab:
        return "LAB";
    case G5AuditRegionUs:
        return "US";
    case G5AuditRegionEu:
        return "EU";
    case G5AuditRegionJp:
        return "JP";
    default:
        return NULL;
    }
}

static const char* antenna_name(G5SessionAntenna antenna) {
    switch(antenna) {
    case G5SessionAntennaUnknown:
        return "unknown";
    case G5SessionAntennaOnboard:
        return "onboard";
    case G5SessionAntennaExternal:
        return "external";
    default:
        return NULL;
    }
}

static const char* class_name(G5ChCap cap) {
    switch(cap) {
    case G5ChUnknown:
        return "unknown";
    case G5ChDriverUnsupported:
        return "driver_unsupported";
    case G5ChDfsRestricted:
        return "dfs_restricted";
    case G5ChActiveTx:
        return "active_tx";
    case G5ChActiveTxUnscoped:
        return "active_tx_unscoped";
    default:
        return "unknown";
    }
}

size_t g5_session_build_json(const G5SessionJsonIn* in, char* out, size_t cap) {
    const char* region;
    const char* antenna;
    const char* klass;
    bool allowed;
    bool attempted;
    int n;

    if(out && cap > 0) out[0] = '\0';
    if(!in || !out || cap == 0) return 0;
    if(!bssid_ok(in->bssid)) return 0;
    if(in->rounds != 1 && in->rounds != 3) return 0;
    region = region_name(in->region);
    antenna = antenna_name(in->antenna);
    if(!region || !antenna) return 0;

    if(in->heard_deauth_frames == 0) {
        if(in->heard_deauth_channels != 0 || in->heard_deauth_peak_channel != 0) {
            return 0;
        }
    } else {
        if(in->heard_deauth_channels == 0 || in->heard_deauth_peak_channel == 0 ||
           in->heard_deauth_peak_channel > 196) {
            return 0;
        }
    }

    klass = class_name(g5_ch_cap(in->channel));
    allowed = g5_audit_valid_tx_ch_for(in->channel, in->region);
    attempted = allowed && in->tx_attempted;

    if(in->heard_deauth_frames == 0) {
        n = snprintf(
            out,
            cap,
            "{\n"
            "  \"version\":\"%s\",\n"
            "  \"region\":\"%s\",\n"
            "  \"antenna\":\"%s\",\n"
            "  \"rounds\":%d,\n"
            "  \"target\":{\"bssid\":\"%s\",\"channel\":%d,\"class\":\"%s\"},\n"
            "  \"tx_allowed\":%s,\n"
            "  \"tx_attempted\":%s\n"
            "}\n",
            G5_SESSION_JSON_VERSION,
            region,
            antenna,
            in->rounds,
            in->bssid,
            in->channel,
            klass,
            allowed ? "true" : "false",
            attempted ? "true" : "false");
    } else {
        n = snprintf(
            out,
            cap,
            "{\n"
            "  \"version\":\"%s\",\n"
            "  \"region\":\"%s\",\n"
            "  \"antenna\":\"%s\",\n"
            "  \"rounds\":%d,\n"
            "  \"target\":{\"bssid\":\"%s\",\"channel\":%d,\"class\":\"%s\"},\n"
            "  \"tx_allowed\":%s,\n"
            "  \"tx_attempted\":%s,\n"
            "  \"events\":[{\"type\":\"deauth_heard\",\"source\":\"chf_x\",\"frames\":%lu,"
            "\"channels\":%u,\"peak_channel\":%u}]\n"
            "}\n",
            G5_SESSION_JSON_VERSION,
            region,
            antenna,
            in->rounds,
            in->bssid,
            in->channel,
            klass,
            allowed ? "true" : "false",
            attempted ? "true" : "false",
            (unsigned long)in->heard_deauth_frames,
            (unsigned)in->heard_deauth_channels,
            (unsigned)in->heard_deauth_peak_channel);
    }
    if(n < 0 || (size_t)n >= cap) {
        out[0] = '\0';
        return 0;
    }
    return (size_t)n;
}
