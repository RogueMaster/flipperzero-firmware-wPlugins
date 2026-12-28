#pragma once
/* wM-Buster driver engine — public contract.
 * =============================================================
 *
 * The engine is intentionally small. It does three things:
 *
 *   1. Walks a hand-curated array of `WmbusDriver` descriptors
 *      (see `src/drivers/engine/registry.c`) and finds the first one
 *      that matches the (manufacturer, version, medium) triple
 *      from the wM-Bus link layer. Wildcards are allowed.
 *
 *   2. Calls the driver's `fn->decode` function with the plain-text
 *      APDU and a buffer to fill. Without one the engine
 *      uses the generic OMS DIF/VIF walker (see
 *      `protocol/wmbus_app_layer.c`) prefixed with the driver's
 *      `title` so the detail-view subtitle and meter-list short
 *      summary read nicely.
 *
 *   3. Provides `wmbus_engine_model_name()`, the *single* source
 *      of truth for friendly meter names — it is the same array.
 *      No separate model table.
 *
 * Adding a new meter is one file under `src/drivers/europe/<mfr>/`
 * plus one extern + one entry in `src/drivers/engine/registry.c`.
 * The contributing walkthrough is in `CONTRIBUTING.md`.
 */

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#include "../../protocol/wmbus_link.h"

/* Tells newer compilers that a char array has no NUL on purpose. */
#if defined(__has_attribute)
#if __has_attribute(nonstring)
#define WMBUS_NONSTRING __attribute__((nonstring))
#endif
#endif
#ifndef WMBUS_NONSTRING
#define WMBUS_NONSTRING
#endif

/* Manufacturer/version/type tuple as carried by the wmbus link
 * header. `version == 0xFF` and `medium == 0xFF` are wildcards.
 * The list is null-terminated by an entry with manuf[0] == 0. */
typedef struct {
    WMBUS_NONSTRING
    char manuf[3]; /* 3 letters without a NUL, e.g. "TCH": a row
                         * is 5 bytes, and all of them are in RAM   */
    uint8_t version; /* link-header byte 5 (or 0xFF wildcard)  */
    uint8_t medium; /* link-header byte 6 (or 0xFF wildcard)  */
} WmbusMVT;

/* The address a driver is looked up by. Not always that of the sender: see
 * WmbusTelegram.drv (app/telegram.h). */
typedef struct {
    uint16_t manuf;
    uint8_t version;
    uint8_t medium;
} WmbusDriverAddr;

/* Decode a plain-text APDU into a multi-line, human-readable
 * report. The first line is treated as the meter title (used as
 * the detail-view subtitle and the meter-list short summary).
 * Subsequent lines are "Label  Value" pairs separated by
 * whitespace; the detail view renders them as a table.
 *
 * Drivers should keep labels under 11 characters and values
 * under 19 characters to avoid truncation in the detail canvas.
 *
 * Returns the number of bytes written (excluding the trailing
 * NUL). If the buffer is too small the function may write a
 * truncated result; the engine guarantees `cap >= 256` when it
 * dispatches a driver itself. */
typedef size_t (*WmbusDecodeFn)(
    uint16_t manuf,
    uint8_t version,
    uint8_t medium,
    const uint8_t* apdu,
    size_t apdu_len,
    char* out,
    size_t cap);

/* Extended decode context — used by drivers that need the meter ID or CI
 * byte (e.g. Diehl PRIOS LFSR seeding) on top of the (M,V,T) triple.
 * Always provided when a driver opts in via `decode_ex`; legacy drivers
 * keep using the plain `decode` callback above. */
typedef struct {
    uint16_t manuf;
    uint8_t version;
    uint8_t medium;
    uint8_t ci;
    uint32_t id; /* link-header A field, little-endian       */
    /* The data after the CI byte and its TPL header (if any): the DIF/VIF
     * records for an OMS CI, the manufacturer layout otherwise. */
    const uint8_t* apdu;
    size_t apdu_len;
    /* The TPL header that `ci` carries (AccessNo, Status, CW, after the
     * TPL address for a long header), right before `apdu`; NULL / 0 when
     * the CI has none. For drivers whose layout reads those bytes. */
    const uint8_t* tpl;
    size_t tpl_len;
    /* The 6 A-field bytes as received (WmbusLinkFrame.a_raw), or NULL.
     * Differs from id/version/medium only for re-read Diehl frames. */
    const uint8_t* a_raw;
} WmbusDecodeCtx;

/* Fill `ctx` for the data that follows CI byte `ci` (`data`, `len`
 * bytes; the link's own `apdu`, or the payload inside an ELL) of the
 * frame `link`: (M, V, T), ID and A field from `link`, and the TPL
 * header of `ci` split off into `tpl` so `apdu` starts at the records. */
void wmbus_engine_ctx_init(
    WmbusDecodeCtx* ctx,
    const WmbusLinkFrame* link,
    uint8_t ci,
    const uint8_t* data,
    size_t len);

typedef size_t (*WmbusDecodeExFn)(const WmbusDecodeCtx* ctx, char* out, size_t cap);

/* Rows to add after the walker's, for what only this make means by a
 * record (e.g. the bits of an error word). `rec` are the DIF/VIF records.
 * After decryption the walker always runs, so a driver with a decoder of its
 * own sets this too if its telegrams are encrypted (Apator 162).
 * Returns the bytes written, whole rows only. */
typedef size_t (*WmbusNotesFn)(
    uint8_t version,
    uint8_t medium,
    const uint8_t* rec,
    size_t len,
    char* out,
    size_t cap);

/* What this make means by the manufacturer bits 7..5 of the TPL status byte
 * `status` (the whole byte: other bits may be part of the code). Also asked
 * when bit 4 (temporary error) is set without them. Writes the
 * value of the row (at most 19 characters) to `out` and returns its label
 * (at most 11), or NULL when the code is not documented for this meter. */
typedef const char* (
    *WmbusStatusFn)(uint8_t version, uint8_t medium, uint8_t status, char* out, size_t cap);

/* What a driver does on its own, for the few that do anything: most are a
 * title and an MVT list. Kept out of `WmbusDriver`, which is in RAM once per
 * driver, so that those pay for one pointer and not for four. */
typedef struct {
    WmbusDecodeFn decode; /* NULL → generic OMS walker + `title`     */
    WmbusDecodeExFn decode_ex; /* preferred when set; receives full ctx   */
    WmbusNotesFn notes; /* optional; with a decoder: decrypted only */
    WmbusStatusFn status; /* optional, any driver                    */
} WmbusDriverFns;

/* One row per logical meter family. Drivers live in their own .c
 * files under `src/drivers/europe/<manufacturer>/`; they expose a
 * `const WmbusDriver` global that `engine/registry.c`
 * references via `extern`. */
typedef struct {
    const char* title; /* user-visible (e.g. "Sensus iPERL water") */
    const WmbusMVT* mvt; /* null-terminated MVT list                 */
    const WmbusDriverFns* fn; /* NULL → generic OMS walker + `title`     */
} WmbusDriver;

/* Find the first registered driver whose MVT list matches the
 * triple. Never returns NULL — when nothing matches, a sentinel
 * "generic OMS" driver is returned so callers can decode the
 * payload using the standard walker. */
const WmbusDriver* wmbus_engine_find(uint16_t manuf, uint8_t version, uint8_t medium);

/* Convenience: render an APDU into `out` using whichever driver
 * matches. Returns bytes written. */
size_t wmbus_engine_decode(
    uint16_t manuf,
    uint8_t version,
    uint8_t medium,
    const uint8_t* apdu,
    size_t apdu_len,
    char* out,
    size_t cap);

/* Same as `wmbus_engine_decode` but with full context — callers that have
 * the meter ID and CI byte (i.e. anyone driving from a parsed link frame)
 * should use this so drivers like Diehl PRIOS can derive their stream-cipher
 * seed. Falls back to the legacy callback when `decode_ex` is unset.
 * A non-zero, non-OMS `ci` that no custom decoder claims is rendered as a
 * proprietary hex dump instead of being fed to the OMS walker (`ci == 0`
 * means "unknown", as on the legacy entry, and skips that gate). */
size_t wmbus_engine_decode_ctx(const WmbusDecodeCtx* ctx, char* out, size_t cap);

/* True for CI bytes whose payload is a standard OMS DIF/VIF record
 * stream. Anything else (Techem 0xA0..0xA2, compact 0x79/0x7B/0x73, …)
 * is manufacturer-private and must never reach the generic walker:
 * `wmbus_engine_decode_ctx` renders it as a labelled hex dump unless
 * a driver with its own decoder claims the (M, V, T) triple. */
bool wmbus_ci_is_oms(uint8_t ci);

/* Title, size and the first bytes in hex, for a payload no decoder can read.
 * For custom decoders that walk OMS data and get a non-OMS CI. */
size_t wmbus_engine_render_proprietary(const WmbusDecodeCtx* ctx, char* out, size_t cap);

/* The rows the driver of (M,V,T) adds to the walker's for the records
 * `rec`; 0 when it adds none. `wmbus_engine_decode_ctx` calls it itself:
 * this is for a caller that runs the walker without a driver (a decrypted
 * telegram). */
size_t wmbus_engine_notes(
    uint16_t manuf,
    uint8_t version,
    uint8_t medium,
    const uint8_t* rec,
    size_t len,
    char* out,
    size_t cap);

/* The meaning of bits 7..4 of the TPL status byte for the driver of (M,V,T),
 * as in WmbusStatusFn. NULL when those bits are 0 or the driver does not
 * know the code: show wmbus_tpl_status_str's "MFCT xx" or "TEMP ERR" then. */
const char* wmbus_engine_status(
    uint16_t manuf,
    uint8_t version,
    uint8_t medium,
    uint8_t status,
    char* out,
    size_t cap);

/* Friendly model name for a (M,V,T) triple — the same data the
 * dispatcher uses, kept consistent between the meter list and the
 * detail screen. Returns NULL when no driver matches. */
const char* wmbus_engine_model_name(uint16_t manuf, uint8_t version, uint8_t medium);

/* Internal: shared helper used by every "OMS-walker only" driver.
 * Writes "<title>\n" then runs `wmbus_app_render` into the rest
 * of the buffer. Exposed so a custom driver can fall back to the
 * walker for the tail of its frame. */
size_t wmbus_engine_render_oms(
    const char* title,
    const uint8_t* apdu,
    size_t apdu_len,
    char* out,
    size_t cap);

/* The hand-curated registry. Defined in `src/drivers/engine/registry.c`.
 * Walk it from index 0 to `wmbus_engine_registry_len - 1`. */
extern const WmbusDriver* const wmbus_engine_registry[];
extern const size_t wmbus_engine_registry_len;
