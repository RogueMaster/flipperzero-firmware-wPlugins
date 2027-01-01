/** Interleaved 2 of 5 encoder. Plain C, no Furi dependencies. */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ITF_MAX_DIGITS   14U
/** start (4) + 10 per pair + stop (3) */
#define ITF_MAX_ELEMENTS (4U + 5U * ITF_MAX_DIGITS + 3U)
/** Minimum quiet zone on each side, in narrow elements */
#define ITF_QUIET_ZONE   10U

typedef enum {
    ItfStatusOk,
    ItfStatusEmpty,
    ItfStatusOddLength,
    ItfStatusTooLong,
    ItfStatusNotNumeric,
} ItfStatus;

typedef struct {
    /** Widths in narrow units (1 or 2). Even index = bar, odd index = space. */
    uint8_t elements[ITF_MAX_ELEMENTS];
    size_t count;
    /** Total width in narrow units, quiet zones excluded: 8 + 14 * pairs */
    size_t width;
} ItfCode;

/** Encode a digit string. `code` is only valid when ItfStatusOk is returned. */
ItfStatus itf_encode(const char* digits, ItfCode* code);

/** Pixels per narrow element: 2 if the code and its quiet zones fit in
 * `available_px`, otherwise 1. */
size_t itf_narrow_px(const ItfCode* code, size_t available_px);

#ifdef __cplusplus
}
#endif
