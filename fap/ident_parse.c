/*
 * 5Ghost WiFi Lab — FAP IDENT handshake parser, capability gating, and
 * auth/UID UI formatting helpers.
 *
 * Pure C11 with zero Flipper SDK dependencies (no strtok, no sscanf).
 *
 * Copyright (c) 2026 PINGEQUA. Clean-room original.
 */
#include "ident_parse.h"

#include <stdio.h>
#include <string.h>

static bool is_hex_char(char c) {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

static char to_upper_hex(char c) {
    if(c >= 'a' && c <= 'f') return (char)(c - 'a' + 'A');
    return c;
}

static void copy_bounded(char* dst, size_t dst_size, const char* src, size_t src_len) {
    if(!dst || dst_size == 0) return;
    size_t n = src_len;
    if(n >= dst_size) n = dst_size - 1u;
    if(n > 0) memcpy(dst, src, n);
    dst[n] = '\0';
}

bool g5_ident_parse(const char* line, G5IdentInfo* out) {
    if(!out) return false;
    memset(out, 0, sizeof(*out));
    out->status = G5_FW_NO_MODULE;

    if(!line || strncmp(line, "IDENT:", 6) != 0) return false;

    const char* p = line + 6;
    size_t payload_len = strlen(p);
    while(payload_len > 0 && (p[payload_len - 1u] == '\n' || p[payload_len - 1u] == '\r')) {
        payload_len--;
    }

    const char* end = p + payload_len;
    bool brand_seen = false;
    bool brand_conflict = false;
    bool is_5ghost = false;
    bool auth_conflict = false;
    bool uid_conflict = false;

    while(p < end) {
        const char* sep = memchr(p, ';', (size_t)(end - p));
        const char* tok_end = sep ? sep : end;
        size_t tok_len = (size_t)(tok_end - p);

        if(tok_len >= 6u && strncmp(p, "brand=", 6) == 0) {
            const char* val = p + 6;
            size_t val_len = tok_len - 6u;
            if(brand_seen) {
                /* Duplicate brand= key fails closed instead of last-write-wins. */
                brand_conflict = true;
                is_5ghost = false;
            } else {
                brand_seen = true;
                is_5ghost = (val_len == 6u && memcmp(val, "5GHOST", 6) == 0);
            }
        } else if(tok_len >= 3u && strncmp(p, "fw=", 3) == 0) {
            copy_bounded(out->fw_version, sizeof(out->fw_version), p + 3, tok_len - 3u);
        } else if(tok_len >= 5u && strncmp(p, "caps=", 5) == 0) {
            copy_bounded(out->fw_caps, sizeof(out->fw_caps), p + 5, tok_len - 5u);
        } else if(tok_len >= 5u && strncmp(p, "auth=", 5) == 0) {
            const char* val = p + 5;
            size_t val_len = tok_len - 5u;
            if(out->auth_seen) {
                /* Duplicate auth= key fails closed (prevents auth=N;auth=U override). */
                auth_conflict = true;
                out->auth = '\0';
            } else {
                out->auth_seen = true;
                if(val_len == 1u &&
                   (val[0] == 'U' || val[0] == 'L' || val[0] == 'N' || val[0] == 'D')) {
                    out->auth = val[0];
                } else {
                    out->auth = '\0';
                }
            }
        } else if(tok_len >= 4u && strncmp(p, "uid=", 4) == 0) {
            const char* val = p + 4;
            size_t val_len = tok_len - 4u;
            if(out->uid_seen) {
                uid_conflict = true;
                out->uid[0] = '\0';
            } else {
                out->uid_seen = true;
                out->uid[0] = '\0';
                if(val_len == 8u) {
                    bool ok = true;
                    for(size_t i = 0; i < 8u; i++) {
                        if(!is_hex_char(val[i])) {
                            ok = false;
                            break;
                        }
                    }
                    if(ok) {
                        for(size_t i = 0; i < 8u; i++) {
                            out->uid[i] = to_upper_hex(val[i]);
                        }
                        out->uid[8] = '\0';
                    }
                }
            }
        }

        if(!sep) break;
        p = sep + 1;
    }

    if(uid_conflict) out->uid[0] = '\0';

    if(brand_conflict || !is_5ghost) {
        out->status = G5_FW_UNOFFICIAL;
    } else if(!out->auth_seen) {
        /* Legacy 5Ghost firmware (<= 2.7.4) predating auth= remains official. */
        out->status = G5_FW_OFFICIAL;
    } else if(!auth_conflict && (out->auth == 'U' || out->auth == 'L' || out->auth == 'D')) {
        out->status = G5_FW_OFFICIAL;
    } else {
        /* auth=N, malformed auth=, or duplicate auth= fails closed to unofficial. */
        out->status = G5_FW_UNOFFICIAL;
    }

    return true;
}

bool g5_ident_has_cap(const G5IdentInfo* ident, char cap) {
    if(!ident || cap == '\0') return false;
    if(ident->status == G5_FW_OFFICIAL) {
        if(ident->fw_caps[0] == '\0') return false;
        return strchr(ident->fw_caps, cap) != NULL;
    }
    if(ident->status == G5_FW_UNOFFICIAL) {
        if(ident->auth_seen) {
            /* Unauthenticated 5Ghost board: scan-only ('S') max; malformed/conflict auth= denies all. */
            if(ident->auth == 'N') {
                return (cap == 'S') && (strchr(ident->fw_caps, 'S') != NULL);
            }
            return false;
        }
        if(ident->fw_caps[0] != '\0') {
            return strchr(ident->fw_caps, cap) != NULL;
        }
        return (cap != 'H');
    }
    return (cap != 'H');
}

const char* g5_ident_home_status(G5FwStatus status, bool update_available) {
    if(status == G5_FW_OFFICIAL) {
        return update_available ? "Official !" : "Official";
    }
    if(status == G5_FW_UNOFFICIAL) {
        return "Unofficial";
    }
    return "No module";
}

const char* g5_ident_about_badge(G5FwStatus status, char auth) {
    if(status == G5_FW_OFFICIAL) {
        if(auth == 'U') return "OFFICIAL U";
        if(auth == 'L') return "OFFICIAL L";
        if(auth == 'D') return "OFFICIAL D";
        return "OFFICIAL";
    }
    if(status == G5_FW_UNOFFICIAL) {
        return "UNOFFIC.";
    }
    return "NO MODULE";
}

bool g5_ident_format_uid_label(
    G5FwStatus status,
    char auth,
    const char* uid,
    bool uid_seen,
    char* out,
    size_t out_size) {
    if(!out || out_size == 0) return false;
    out[0] = '\0';
    if(status == G5_FW_NO_MODULE) return false;

    if(uid && uid[0] != '\0') {
        int n = snprintf(out, out_size, "UID:%.8s", uid);
        return (n > 0 && (size_t)n < out_size);
    }
    if(auth != '\0' || uid_seen) {
        int n = snprintf(out, out_size, "UID:none");
        return (n > 0 && (size_t)n < out_size);
    }
    return false;
}
