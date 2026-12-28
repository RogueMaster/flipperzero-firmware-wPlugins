#pragma once
/*
 * Compact frames (EN 13757-3 / OMS, CI 0x79 no header, 0x7B short TPL
 * header, 0x73 long TPL header). The data part reads
 *
 *   sig(2 LE)  data_crc(2 LE)  data...
 *
 * `sig` is CRC-16/EN-13757 over the format: the DIF, DIFE, VIF and VIFE
 * bytes of every record of the matching full frame. `data_crc` is the same
 * CRC over the rebuilt full frame (format bytes and data, record by record).
 * The format comes from a built-in table (wmbusmeters'
 * `compact_frame_formats`, keyed by manufacturer and medium) or is learned
 * at runtime from a full frame with the same signature, as wmbusmeters does
 * (`src/wmbus.cc` parse_TPL_79/7B/73, `src/dvparser.cc` parseDV and
 * lookupCompactFormat). Plain C, built by the host tests too.
 */

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

/* Runtime-learned formats: a byte ring of entries
 * [sig lo][sig hi][len][len format bytes], oldest evicted first. */
#define WMBUS_COMPACT_POOL 250

typedef struct {
    uint8_t pool[WMBUS_COMPACT_POOL];
    uint16_t used; /* bytes of `pool` in use, entries packed from 0 */
} WmbusCompactCache;

typedef enum {
    WmbusCompactOk = 0,
    WmbusCompactUnknownFormat, /* no built-in or learned format for sig  */
    WmbusCompactCrcMismatch, /* rebuilt frame fails the data CRC        */
    WmbusCompactMalformed, /* too short, or data does not fit format  */
} WmbusCompactResult;

void wmbus_compact_init(WmbusCompactCache* c);

/* CI 0x79 / 0x7B / 0x73. */
bool wmbus_ci_is_compact(uint8_t ci);

/* The full-frame CI with the same header: 0x79 -> 0x78, 0x7B -> 0x7A,
 * 0x73 -> 0x72; any other CI is returned unchanged. */
uint8_t wmbus_ci_full_of(uint8_t ci);

/* Write the format bytes of the full record stream `rec` (`n` bytes,
 * starting at the first DIF) to `fmt`. 2F fillers are skipped and the
 * stream ends at a 0F / 1F manufacturer marker. Returns the format length,
 * or 0 when the stream can't be a compact format: empty, malformed, a
 * variable-length (LVAR) record, a plain-text VIF, or longer than `cap`. */
size_t wmbus_compact_format(const uint8_t* rec, size_t n, uint8_t* fmt, size_t cap);

/* Remember the format of the full record stream `rec` of a meter with
 * `manuf` / `medium`, unless it is built in for that pair or already
 * learned. A format longer than the ring is skipped. */
void wmbus_compact_learn(
    WmbusCompactCache* c,
    uint16_t manuf,
    uint8_t medium,
    const uint8_t* rec,
    size_t n);

/* Expand the compact data `data` (`n` bytes, starting at the signature)
 * into a full record stream in `out`. `manuf` / `medium` pick the built-in
 * formats (for CI 0x73 from the TPL long header). `enc_end` is where the
 * decrypted part of `data` ends, 0 for a frame sent in clear: 2F idle
 * fillers right before it are skipped, as they pad the encrypted blocks
 * and are not record data. `*sig` gets the signature whenever `n >= 2`. */
WmbusCompactResult wmbus_compact_expand(
    const WmbusCompactCache* c,
    uint16_t manuf,
    uint8_t medium,
    const uint8_t* data,
    size_t n,
    size_t enc_end,
    uint8_t* out,
    size_t cap,
    size_t* out_len,
    uint16_t* sig);

/* The detail text for a compact frame that `wmbus_compact_expand` could
 * not expand: a title, then the reason, never values. The status line
 * comes first so the meter list shows it. */
size_t wmbus_compact_render_fail(
    WmbusCompactResult r,
    uint16_t manuf,
    uint8_t medium,
    uint16_t sig,
    char* out,
    size_t cap);
