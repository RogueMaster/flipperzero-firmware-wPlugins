#pragma once
/*
 * Application-layer (EN 13757-3) DIF/VIF parser.
 *
 * Only a *practical* subset is implemented — enough to read consumption
 * values from typical heat/water/gas/electricity meters. The parser walks
 * the records and emits a callback per record so the caller can render or
 * store them. Manufacturer-specific records (DIF=0x0F / 0x1F) are surfaced
 * as opaque blobs for the driver registry to interpret.
 */

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

typedef enum {
    WmbusValueNone = 0,
    WmbusValueInt, /* signed integer (.i) */
    WmbusValueReal, /* float (.r), already scaled */
    WmbusValueBcd, /* BCD digits as integer (.i) */
    WmbusValueString, /* ASCII string (.s, .s_len) */
    WmbusValueDate, /* date(time), formatted in .s */
    WmbusValueRaw, /* unknown DIF — raw bytes */
} WmbusValueKind;

/* WmbusRecord.flags. A record with ERROR or NOT_VALUE has kind None. */
#define WMBUS_REC_ERROR       0x01 /* the meter reports a record error */
#define WMBUS_REC_NOT_VALUE   0x02 /* data is not a value in the VIF's unit */
#define WMBUS_REC_BACKWARD    0x04 /* accumulated backward flow only */
#define WMBUS_REC_QUALIFIED   0x08 /* a VIFE narrows the value's meaning */
#define WMBUS_REC_PHASE_SHIFT 4 /* electricity phase L1..L3, 0 = none */
#define WMBUS_REC_PHASE_MASK  0x30

typedef struct {
    /* Decoded fields */
    WmbusValueKind kind;
    int64_t i;
    float r; /* as precise as the 32-bit reals meters send */
    char s[24];
    size_t s_len;

    /* Description */
    const char* quantity; /* "Volume", "Energy", ... */
    const char* unit; /* "m^3", "kWh", "GJ", ... */
    int8_t exponent; /* 10^exponent applied to .i to obtain physical */

    /* Storage / tariff / sub-unit; all ones when the number does not fit. */
    uint16_t storage_no;
    uint8_t tariff;
    uint8_t subunit;
    uint8_t func; /* DIF: 0 instantaneous, 1 maximum, 2 minimum, 3 in error */
    uint8_t flags; /* WMBUS_REC_*, from the VIFEs */

    /* Raw header bytes (DIF, DIFEs, VIF, VIFEs) for advanced consumers. */
    uint8_t hdr[12];
    uint8_t hdr_len;
    /* Raw value bytes (for the WmbusValueRaw fallback). */
    const uint8_t* raw;
    uint8_t raw_len;
} WmbusRecord;

typedef void (*WmbusRecordCb)(const WmbusRecord* r, void* ctx);

/* Walk a decrypted APDU and emit records. Returns the number of records
 * successfully decoded (errors stop parsing but earlier records are kept). */
size_t wmbus_app_parse(const uint8_t* apdu, size_t len, WmbusRecordCb cb, void* ctx);

/* The meter's current volume in whole litres: the record the renderer shows as
 * `Volume`, so not a stored one or one per tariff. False when there is none in
 * cubic metres. */
bool wmbus_app_litres(const uint8_t* apdu, size_t len, uint32_t* litres);

/* The rows of the Data page less those kept for the status byte
 * (DETAIL_MAX_ROWS - WMBUS_TPL_STATUS_PARTS). */
#define WMBUS_APP_ROWS            27
/* For a driver that writes rows of its own after these: they stay on the page. */
#define WMBUS_APP_ROWS_BEFORE_OWN 12

/* Convenience: render an entire APDU into a multi-line string buffer, at most
 * WMBUS_APP_ROWS rows, whole ones only. */
size_t wmbus_app_render(const uint8_t* apdu, size_t len, char* out, size_t out_size);
size_t wmbus_app_render_rows(
    const uint8_t* apdu,
    size_t len,
    char* out,
    size_t out_size,
    uint8_t max_rows);
