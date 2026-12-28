#pragma once
/*
 * Link-layer parser for wM-Bus Frame Format A and B.
 * Input is a CRC-stripped (Format A) or full (Format B) telegram starting
 * with the L-byte:
 *
 *   L | C | M(2) | A(4=ID,1=Ver,1=Type) | CI | <APDU...>
 *
 * For Format B the CRCs are at the end and have already been verified by
 * the caller (wmbus_crc_verify_format_b). For Format A the inter-block CRCs
 * have been removed.
 */

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

typedef struct {
    uint8_t L;
    uint8_t C; /* control field */
    uint16_t M; /* manufacturer */
    uint32_t id; /* 4-byte BCD-or-binary device id, little-endian */
    uint8_t version;
    uint8_t medium; /* device type */
    uint8_t ci; /* CI field (control information) */
    /* Application data section (after CI) */
    const uint8_t* apdu;
    size_t apdu_len;

    /* Encryption flags decoded from CI / configuration word, when present. */
    uint8_t enc_mode; /* 0 = none, 5 = AES-128-CBC w/ static IV,
                          * 7 = AES-128-CBC, IV 0, CMAC-derived key,
                          * WMBUS_ENC_ELL_CTR = ELL AES-128-CTR */
    uint16_t access_no; /* (for short headers) */
    /* TPL status byte (EN 13757-7 §7.5.4), sent in clear even when the
     * payload is encrypted. Only set when the CI carries a TPL header. */
    bool has_tpl_status;
    uint8_t tpl_status;
    uint16_t tpl_cw; /* TPL configuration word, when present */
    /* Bytes of TPL header after the CI: 4 short / 12 long, one more for
     * mode 7's configuration field extension; 0 = no TPL header. */
    uint8_t tpl_hdr_len;
    bool tpl_long; /* long header: ID(4) M(2) Ver Type come first */
    uint8_t tpl_enc_blocks; /* modes 5/7: CW bits 7..4, 0 = all the rest */
    uint8_t tpl_kdf_sel; /* mode 7: extension bits 5..4, 1 = OMS KDF */

    /* Authentication and Fragmentation Layer (CI 0x90, EN 13757-7). When
     * present, `ci` and `apdu` above already describe the TPL after it. */
    bool has_afl;
    bool afl_has_counter;
    uint8_t afl_counter[4]; /* message counter MCR, wire order */

    /* Extended Link Layer (CI 0x8C..0x8F), EN 13757-4 §13.2.11.
     * `apdu` still starts right after the CI byte; the ELL payload
     * (inner CI + data, after the payload CRC for 0x8D / 0x8F) starts at
     * `apdu + ell_hdr_len`. 0x8E / 0x8F are 0x8C / 0x8D with a second
     * address, M(2) A(6), after ACC: whom the frame is for, not which
     * meter sent it, so it is skipped. 0x86 (variable length) is not
     * handled.
     * wmbus_link_enter_ell moves on to the payload. */
    bool is_ell;
    uint8_t ell_hdr_len; /* CC ACC, M2 A2 (8E, 8F), SN (8D, 8F) */
    uint8_t ell_cc;
    uint8_t ell_acc;
    uint8_t ell_sn[4]; /* wire order, 0x8D / 0x8F only */
    uint8_t ell_sec; /* SN bits 29..31: 0 none, 1 AES-128-CTR */

    /* The A field as received: ID (4, wire order), Ver, Type. `id`,
     * `version` and `medium` above are the same bytes, except for Diehl
     * frames whose A field is coded differently (see
     * `diehl_transform`); PRIOS seeding needs the bytes as sent. */
    uint8_t a_raw[6];
    uint8_t diehl_transform; /* WmbusDiehlTransform */
} WmbusLinkFrame;

/* How a Diehl-group frame's A field was re-read, after wmbusmeters
 * `transformDiehlAddress` (src/manufacturer_specificities.cc). */
typedef enum {
    WmbusDiehlNone = 0,
    /* PRIOS, PRIOS_SCR and REAL_DATA frames: Ver and Type are sent first,
     * then the 4-byte ID. */
    WmbusDiehlSwap,
    /* SAP-branded PRIOS: Ver and Type hold part of a 5-byte serial;
     * the device is a water meter, read as Ver 0x00, Type 0x07. */
    WmbusDiehlSapPrios,
} WmbusDiehlTransform;

/* `enc_mode` marker for ELL AES-CTR. Outside the 5-bit range of OMS
 * security modes, so it never collides with a TPL configuration word. */
#define WMBUS_ENC_ELL_CTR 0x81

/* Parse the link header. Returns true if header is well-formed (does not
 * imply payload is decryptable). */
bool wmbus_link_parse(const uint8_t* frame, size_t len, WmbusLinkFrame* out);

/* Go on with what an ELL carries: `inner` (from wmbus_ell_unwrap) starts at
 * the inner CI. `ci`, `apdu`, the AFL and the TPL fields then describe it as
 * they do for a frame without an ELL; `enc_mode` stays WMBUS_ENC_ELL_CTR
 * unless the TPL has a mode of its own. */
void wmbus_link_enter_ell(WmbusLinkFrame* link, const uint8_t* inner, size_t len);

/* The meter a long TPL header (CI 0x72 / 0x73, ...) names. It differs from
 * the link header when a radio module, adapter or repeater sends for the
 * meter. */
typedef struct {
    uint16_t M;
    uint32_t id;
    uint8_t version;
    uint8_t medium;
} WmbusTplAddr;

/* False when `link` has no long TPL header. An ELL is seen through only
 * after wmbus_link_enter_ell. */
bool wmbus_link_tpl_addr(const WmbusLinkFrame* link, WmbusTplAddr* out);

/* Length of the TPL header that follows `ci` at the start of `p` (n
 * bytes): AccessNo, Status and the configuration word (4), after the
 * 8-byte TPL address for a long header (12), plus the configuration
 * field extension in mode 7. 0 when `ci` carries no TPL header or `p` is
 * too short for it. Same value as `tpl_hdr_len` for the link's own CI;
 * this form also serves a TPL found inside an ELL payload. The record
 * stream (DIF/VIF, or a manufacturer layout) starts at `p + result`. */
size_t wmbus_tpl_header_len(uint8_t ci, const uint8_t* p, size_t n);

/* The TPL status byte as short words for a Data row, after wmbusmeters
 * `decodeTPLStatusByteWithMfct` without the per-driver lookups: "OK", or
 * any of BUSY / ERROR / ALARM (bits 1..0), "POWER LOW" (bit 2),
 * "PERM ERR" (bit 3), "TEMP ERR" (bit 4), and "MFCT xx" (hex) for the
 * manufacturer bits 7..5, joined by spaces. Cut to fit `cap`. What a make
 * means by bits 7..5: wmbus_engine_status (drivers/engine/driver.h). */
void wmbus_tpl_status_str(uint8_t sts, char* out, size_t cap);

/* The flags of a TPL status byte, one mask each, so the detail screen can
 * give each its own row: the joined words of a byte with several flags are
 * wider than a row (0x2B is "ALARM PERM ERR MFCT 20"). Writes the masked
 * values of `sts` to `parts`, each of which wmbus_tpl_status_str renders as
 * one short word, and returns their number; for 0 it is the single {0},
 * "OK". */
#define WMBUS_TPL_STATUS_PARTS 5
size_t wmbus_tpl_status_parts(uint8_t sts, uint8_t parts[WMBUS_TPL_STATUS_PARTS]);
