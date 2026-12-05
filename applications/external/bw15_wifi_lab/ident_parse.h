/*
 * 5Ghost WiFi Lab — FAP IDENT handshake parser, capability gating, and
 * auth/UID UI formatting helpers.
 *
 * Pure C11 with zero Flipper SDK dependencies so it compiles cleanly under
 * both ufbt (ARM Cortex-M4) and host clang (-std=c11 -Wall -Wextra -Werror -pedantic).
 *
 * Copyright (c) 2026 PINGEQUA. Clean-room original.
 */
#ifndef G5_IDENT_PARSE_H
#define G5_IDENT_PARSE_H

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define G5_IDENT_FW_VER_MAX  16u
#define G5_IDENT_CAPS_MAX    20u
#define G5_IDENT_UID_MAX     9u /* 8 uppercase hex chars + NUL */
#define G5_IDENT_UID_LBL_MAX 16u /* "UID:XXXXXXXX" (12 chars + NUL) */

typedef enum {
    G5_FW_NO_MODULE = 0,
    G5_FW_OFFICIAL = 1,
    G5_FW_UNOFFICIAL = 2,
} G5FwStatus;

typedef struct {
    G5FwStatus status;
    char fw_version[G5_IDENT_FW_VER_MAX];
    char fw_caps[G5_IDENT_CAPS_MAX];
    char auth; /* 'U' (V2 UID), 'L' (V1 legacy EEPROM), 'N' (unauth), 'D' (dev), or '\0' */
    char uid[G5_IDENT_UID_MAX]; /* 8 uppercase hex chars, or "" if none/invalid/absent */
    bool auth_seen;
    bool uid_seen;
} G5IdentInfo;

/*
 * Parse a complete "IDENT:k=v;..." UART line into *out.
 * - Zeroes *out before parsing (no stale fields survive across reconnects).
 * - Returns false iff line is NULL, out is NULL, or line does not start with "IDENT:".
 * - Legacy 5GHOST firmware without auth= remains G5_FW_OFFICIAL.
 * - brand=5GHOST with auth=U/L/D -> G5_FW_OFFICIAL.
 * - brand=5GHOST with auth=N or malformed auth= -> G5_FW_UNOFFICIAL (fail-closed).
 * - Non-5GHOST or missing brand= -> G5_FW_UNOFFICIAL.
 * - uid= accepts exactly 8 hex chars (normalized uppercase); "none" or invalid -> "".
 */
bool g5_ident_parse(const char* line, G5IdentInfo* out);

/*
 * Capability gate used by menus and scenes (strict fail-closed on auth=N or malformed auth=).
 * - Official firmware: trust reported fw_caps.
 * - Unofficial with auth_seen:
 *     - auth == 'N': allow ONLY 'S' when present in fw_caps (cannot be escalated via forged caps).
 *     - malformed / conflicting auth=: deny all caps (fail-closed).
 * - Unofficial without auth_seen: trust non-empty fw_caps, else legacy fallback (cap != 'H').
 * - No-module: preserve offline fallback (cap != 'H').
 */
bool g5_ident_has_cap(const G5IdentInfo* ident, char cap);

/* Home header right-aligned status string. */
const char* g5_ident_home_status(G5FwStatus status, bool update_available);

/* About page 4 inverted status badge (fits 128x64 header clear of page dots). */
const char* g5_ident_about_badge(G5FwStatus status, char auth);

/*
 * Format About page 4 footer right-aligned UID label ("UID:A1B2C3D4" or "UID:none").
 * Returns true if a label was written, false when nothing should be drawn
 * (no module, or legacy firmware with neither auth= nor uid=).
 */
bool g5_ident_format_uid_label(
    G5FwStatus status,
    char auth,
    const char* uid,
    bool uid_seen,
    char* out,
    size_t out_size);

#ifdef __cplusplus
}
#endif

#endif /* G5_IDENT_PARSE_H */
