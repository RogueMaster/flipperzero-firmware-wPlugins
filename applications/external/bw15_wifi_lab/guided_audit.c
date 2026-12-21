#include "guided_audit.h"

#include <stdio.h>
#include <string.h>

static bool session_char_ok(unsigned char c) {
    return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_';
}

bool g5_session_id_valid(const char* session_id) {
    if(!session_id || session_id[0] == '\0') return false;
    size_t n = 0;
    for(; session_id[n] != '\0'; ++n) {
        if(n + 1 >= G5_SESSION_ID_MAX) return false;
        if(!session_char_ok((unsigned char)session_id[n])) return false;
    }
    return n > 0;
}

size_t g5_session_format_id(
    char* out,
    size_t cap,
    unsigned year,
    unsigned month,
    unsigned day,
    unsigned hour,
    unsigned minute,
    unsigned second,
    uint32_t tick) {
    if(!out || cap < 25) return 0;
    const int n = snprintf(
        out,
        cap,
        "%04u%02u%02u_%02u%02u%02u_%08lX",
        year,
        month,
        day,
        hour,
        minute,
        second,
        (unsigned long)tick);
    if(n < 0 || (size_t)n >= cap) {
        if(cap) out[0] = '\0';
        return 0;
    }
    if(!g5_session_id_valid(out)) {
        out[0] = '\0';
        return 0;
    }
    return (size_t)n;
}

size_t g5_audit_basename(G5AuditFileKind kind, const char* session_id, char* out, size_t cap) {
    if(!out || cap == 0) return 0;
    out[0] = '\0';
    if(!g5_session_id_valid(session_id)) return 0;

    const char* fmt = NULL;
    switch(kind) {
    case G5AuditFileCapturePcap:
        fmt = "capture_%s.pcap";
        break;
    case G5AuditFileCaptureJson:
        fmt = "capture_%s.json";
        break;
    case G5AuditFilePmkid22000:
        fmt = "pmkid_%s.22000";
        break;
    case G5AuditFilePmkidJson:
        fmt = "pmkid_%s.json";
        break;
    case G5AuditFileAuditJson:
        fmt = "audit_%s.json";
        break;
    default:
        return 0;
    }

    const int n = snprintf(out, cap, fmt, session_id);
    if(n < 0 || (size_t)n >= cap) {
        out[0] = '\0';
        return 0;
    }
    return (size_t)n;
}

size_t g5_audit_join_path(const char* dir, const char* basename, char* out, size_t cap) {
    if(!out || cap == 0) return 0;
    out[0] = '\0';
    if(!dir || dir[0] == '\0' || !basename || basename[0] == '\0') return 0;
    if(strchr(basename, '/') || strchr(basename, '\\')) return 0;
    const int n = snprintf(out, cap, "%s/%s", dir, basename);
    if(n < 0 || (size_t)n >= cap) {
        out[0] = '\0';
        return 0;
    }
    return (size_t)n;
}

size_t g5_audit_capture_path(
    const char* data_dir,
    const char* scan_session_id,
    G5AuditFileKind kind,
    const char* file_session_id,
    char* out,
    size_t cap) {
    char dir[96];
    char base[G5_AUDIT_BASENAME_MAX];
    if(!out || cap == 0) return 0;
    out[0] = '\0';
    if(!g5_session_id_valid(scan_session_id)) return 0;
    if(g5_audit_join_path(data_dir, scan_session_id, dir, sizeof(dir)) == 0) return 0;
    if(g5_audit_basename(kind, file_session_id, base, sizeof(base)) == 0) return 0;
    return g5_audit_join_path(dir, base, out, cap);
}

/* g5_audit_build_pmkid_json / g5_audit_build_pmkid_json_ex live in plugins/audit/audit_logic.c
 * alongside g5_audit_build_audit_json_ex so the host .fap needs zero evidence_pack linkage. */

/* Must match firmware/5ghost-fw/src/core/channels.h g5_ch_tx[] (22 entries, no DFS). */
static const uint8_t g5_audit_ch_tx[] = {1,  2,  3,  4,  5,  6,  7,   8,   9,   10,  11,
                                         12, 13, 36, 40, 44, 48, 149, 153, 157, 161, 165};

static bool g5_tx_table_has(int ch) {
    if(ch < 0 || ch > 255) return false;
    const uint8_t c = (uint8_t)ch;
    for(size_t i = 0; i < sizeof(g5_audit_ch_tx); i++) {
        if(g5_audit_ch_tx[i] == c) return true;
    }
    return false;
}

/* Must match scan-only entries in firmware g5_ch_scan[] (channels.h). */
static const uint8_t g5_audit_ch_dfs[] =
    {52, 56, 60, 64, 100, 104, 108, 112, 116, 120, 124, 128, 132, 136, 140, 144};

static bool g5_dfs_table_has(int ch) {
    if(ch < 0 || ch > 255) return false;
    const uint8_t c = (uint8_t)ch;
    for(size_t i = 0; i < sizeof(g5_audit_ch_dfs); i++) {
        if(g5_audit_ch_dfs[i] == c) return true;
    }
    return false;
}

G5ChCap g5_ch_cap(int ch) {
    if(ch < 1 || ch > 196) return G5ChUnknown;
    if(g5_tx_table_has(ch)) {
        /* 12/13 and 149–165 remain in the base table. Region deletes them in
         * g5_audit_valid_tx_ch_for, not here. */
        if(ch == 12 || ch == 13 || (ch >= 149 && ch <= 165)) return G5ChActiveTxUnscoped;
        return G5ChActiveTx;
    }
    if(g5_dfs_table_has(ch)) return G5ChDfsRestricted;
    return G5ChDriverUnsupported;
}

bool g5_audit_valid_tx_ch_for(int ch, int region) {
    if(!g5_tx_table_has(ch)) return false;
    if(region < 0) region = G5AuditRegionLab;
    if(region == G5AuditRegionUs && (ch == 12 || ch == 13)) return false;
    if((region == G5AuditRegionEu || region == G5AuditRegionJp) && ch >= 149 && ch <= 165) {
        return false;
    }
    if(region != G5AuditRegionLab && region != G5AuditRegionUs && region != G5AuditRegionEu &&
       region != G5AuditRegionJp) {
        return false;
    }
    return true;
}

bool g5_audit_valid_tx_ch(int ch) {
    return g5_audit_valid_tx_ch_for(ch, -1);
}

const char* g5_ch_block_button(G5ChCap cap) {
    switch(cap) {
    case G5ChDfsRestricted:
        return "DFS RX";
    case G5ChUnknown:
    case G5ChDriverUnsupported:
        return "No TX";
    default:
        return NULL;
    }
}

const char* g5_ch_block_header(G5ChCap cap) {
    if(cap == G5ChDfsRestricted) return "DFS";
    return "No TX";
}

const char* g5_ch_block_short(G5ChCap cap) {
    if(cap == G5ChDfsRestricted) return "DFS: RX only";
    if(cap == G5ChUnknown) return "Bad channel";
    return "No TX";
}

void g5_ch_block_message(G5ChCap cap, int ch, char* out, size_t n) {
    if(!out || n == 0) return;
    out[0] = '\0';
    switch(cap) {
    case G5ChDfsRestricted:
        if(ch > 0 && ch < 1000)
            snprintf(out, n, "Ch %d DFS\nReceive only\nNo transmit", ch);
        else
            snprintf(out, n, "DFS channel\nReceive only\nNo transmit");
        return;
    case G5ChUnknown:
        snprintf(out, n, "Channel unknown\nTransmit blocked");
        return;
    case G5ChActiveTx:
    case G5ChActiveTxUnscoped:
        return;
    default:
        if(ch > 0 && ch < 1000)
            snprintf(out, n, "Ch %d\nNot supported\nTransmit blocked", ch);
        else
            snprintf(out, n, "Not supported\nTransmit blocked");
        return;
    }
}

static bool parse_u32_span(const char* s, size_t len, uint32_t* out) {
    if(!s || len == 0 || !out) return false;
    uint32_t v = 0;
    for(size_t i = 0; i < len; i++) {
        if(s[i] < '0' || s[i] > '9') return false;
        const uint32_t d = (uint32_t)(s[i] - '0');
        if(v > (UINT32_MAX - d) / 10u) return false;
        v = v * 10u + d;
    }
    *out = v;
    return true;
}

bool g5_parse_scanprog(const char* line, G5ScanProg* out) {
    if(!line || !out) return false;
    if(strncmp(line, "SCANPROG:", 9) != 0) return false;

    const char* p = line + 9;
    size_t n = strlen(p);
    while(n > 0 && (p[n - 1] == '\r' || p[n - 1] == '\n'))
        n--;
    if(n == 0) return false;

    const char* end = p + n;
    const char* slash = memchr(p, '/', (size_t)(end - p));
    if(!slash || slash == p) return false;

    const char* bar1 = memchr(slash + 1, '|', (size_t)(end - (slash + 1)));
    if(!bar1 || bar1 == slash + 1) return false;

    const char* ch_kv = bar1 + 1;
    if((size_t)(end - ch_kv) < 4 || strncmp(ch_kv, "ch=", 3) != 0) return false;
    const char* bar2 = memchr(ch_kv + 3, '|', (size_t)(end - (ch_kv + 3)));
    if(!bar2 || bar2 == ch_kv + 3) return false;

    const char* aps_kv = bar2 + 1;
    if((size_t)(end - aps_kv) < 5 || strncmp(aps_kv, "aps=", 4) != 0) return false;
    const char* aps_val = aps_kv + 4;
    if(memchr(aps_val, '|', (size_t)(end - aps_val)) != NULL) return false;

    uint32_t step = 0, total = 0, ch = 0, aps = 0;
    if(!parse_u32_span(p, (size_t)(slash - p), &step)) return false;
    if(!parse_u32_span(slash + 1, (size_t)(bar1 - (slash + 1)), &total)) return false;
    if(!parse_u32_span(ch_kv + 3, (size_t)(bar2 - (ch_kv + 3)), &ch)) return false;
    if(!parse_u32_span(aps_val, (size_t)(end - aps_val), &aps)) return false;

    if(total == 0 || total > 65535u || step > total || ch > 196u || aps > 65535u) return false;

    out->step = (uint16_t)step;
    out->total = (uint16_t)total;
    out->ch = (uint8_t)ch;
    out->aps = (uint16_t)aps;
    return true;
}

bool g5_parse_apx(const char* line, int* idx_out, G5ApxInfo* out) {
    if(!line || !out) return false;
    if(strncmp(line, "APX:", 4) != 0) return false;

    const char* p = line + 4;
    size_t len = strlen(p);
    while(len > 0 && (p[len - 1] == '\r' || p[len - 1] == '\n'))
        len--;
    if(len == 0) return false;

    const char* end = p + len;
    const char* bar = memchr(p, '|', (size_t)(end - p));
    if(!bar || bar == p) return false;

    uint32_t idx_u = 0;
    if(!parse_u32_span(p, (size_t)(bar - p), &idx_u) || idx_u > 100000u) return false;

    G5ApxInfo info;
    memset(&info, 0, sizeof(info));

    int field_count = 1;
    const char* tok = bar + 1;
    while(tok <= end) {
        const char* next = memchr(tok, '|', (size_t)(end - tok));
        const size_t tlen = next ? (size_t)(next - tok) : (size_t)(end - tok);
        field_count++;

        if(tlen >= 3 && strncmp(tok, "ht=", 3) == 0) {
            const char* v = tok + 3;
            const size_t vlen = tlen - 3;
            if(vlen == 2 && memcmp(v, "20", 2) == 0)
                info.ht = 20;
            else if(vlen == 2 && memcmp(v, "40", 2) == 0)
                info.ht = 40;
        } else if(tlen >= 4 && strncmp(tok, "off=", 4) == 0) {
            uint32_t o = 0;
            if(parse_u32_span(tok + 4, tlen - 4, &o) && o <= 3u) info.off = (int8_t)o;
        } else if(tlen >= 3 && strncmp(tok, "cc=", 3) == 0) {
            const char* s = tok + 3;
            const size_t slen = tlen - 3;
            size_t cn = 0;
            while(cn < 3 && cn < slen && s[cn] >= 0x20 && s[cn] < 0x7f) {
                info.cc[cn] = s[cn];
                cn++;
            }
            info.cc[cn] = '\0';
            while(cn > 0 && info.cc[cn - 1] == ' ')
                info.cc[--cn] = '\0';
        } else if(tlen >= 4 && strncmp(tok, "gen=", 4) == 0) {
            uint32_t g = 0;
            if(parse_u32_span(tok + 4, tlen - 4, &g) && (g == 4u || g == 5u || g == 6u)) {
                info.wifi_gen = (uint8_t)g;
            }
        } else if(tlen >= 3 && strncmp(tok, "bw=", 3) == 0) {
            uint32_t b = 0;
            if(parse_u32_span(tok + 3, tlen - 3, &b) &&
               (b == 20u || b == 40u || b == 80u || b == 160u)) {
                info.bw = (uint16_t)b;
            }
        } else if(tlen >= 4 && strncmp(tok, "eap=", 4) == 0) {
            uint32_t e = 0;
            if(parse_u32_span(tok + 4, tlen - 4, &e) && e <= 1u) info.eap = (e != 0u);
        } else if(tlen >= 4 && strncmp(tok, "wps=", 4) == 0) {
            uint32_t w = 0;
            if(parse_u32_span(tok + 4, tlen - 4, &w) && w <= 1u) info.wps = (w != 0u);
        }

        if(!next) break;
        tok = next + 1;
    }

    if(field_count < 4) return false;
    if(idx_out) *idx_out = (int)idx_u;
    *out = info;
    return true;
}

size_t g5_format_ap_phy_tag(
    uint8_t wifi_gen,
    uint16_t bw,
    uint8_t ht,
    int8_t off,
    bool compact,
    char* out,
    size_t cap) {
    if(!out || cap == 0) return 0;
    out[0] = '\0';

    int n = 0;
    if(wifi_gen == 5u || wifi_gen == 6u) {
        if(bw == 80u || bw == 160u) {
            n = snprintf(
                out,
                cap,
                compact ? "WiFi %u %uM" : "WiFi %u %uMHz",
                (unsigned)wifi_gen,
                (unsigned)bw);
        } else if(!compact && bw == 40u) {
            n = snprintf(out, cap, "WiFi %u 40MHz", (unsigned)wifi_gen);
        } else {
            n = snprintf(out, cap, "WiFi %u", (unsigned)wifi_gen);
        }
    } else if(bw == 80u || bw == 160u) {
        n = snprintf(out, cap, compact ? "%uM" : "%uMHz", (unsigned)bw);
    } else if(ht == 20u) {
        n = snprintf(out, cap, "HT20");
    } else if(ht == 40u && off == 1) {
        n = snprintf(out, cap, "HT40+");
    } else if(ht == 40u && off == 3) {
        n = snprintf(out, cap, "HT40-");
    }

    if(n <= 0) {
        out[0] = '\0';
        return 0;
    }
    return (size_t)n >= cap ? cap - 1 : (size_t)n;
}
