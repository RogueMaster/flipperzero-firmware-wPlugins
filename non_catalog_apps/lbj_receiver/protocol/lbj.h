/**
 * China Railway LBJ (train approach warning, TB/T 3504) message layer.
 *
 * Takes POCSAG codewords and turns each transmission into one LbjFrame.
 * Plain C with no Flipper dependencies.
 */
#pragma once

#include "pocsag.h"

#ifdef __cplusplus
extern "C" {
#endif

#define LBJ_FREQUENCY_HZ 821237500UL

#define LBJ_RIC_INFO  1234000UL /**< train number, speed, kilometre mark */
#define LBJ_RIC_INFO2 1234002UL /**< class, locomotive, route, position */
#define LBJ_RIC_TIME  1234008UL /**< time broadcast */

#define LBJ_FUNC_DOWN 1 /**< 下行 */
#define LBJ_FUNC_UP   3 /**< 上行 */

#define LBJ_INFO_NIBBLES  15
#define LBJ_INFO2_NIBBLES 50
#define LBJ_TIME_NIBBLES  5
#define LBJ_ROUTE_BYTES   8

/** A nibble that came from a codeword that could not be read */
#define LBJ_NIBBLE_UNKNOWN 0xFF

/**
 * Two repaired bits in one codeword is as far as the error correction goes. A
 * codeword with more damage than that can come out of the repair as a wrong one,
 * so a train number read this way waits for a second reading.
 */
#define LBJ_TRAIN_UNSURE_BITS 2

typedef enum {
    LbjHasDirection = 1 << 0,
    LbjHasTrain = 1 << 1,
    LbjHasSpeed = 1 << 2,
    LbjHasKm = 1 << 3,
    LbjHasClass = 1 << 4,
    LbjHasLoco = 1 << 5,
    LbjHasRoute = 1 << 6,
    LbjHasPosition = 1 << 7,
    LbjHasTime = 1 << 8,
    LbjHasInfo2 = 1 << 9, /**< the extended message was received (even if no field survived) */
} LbjFrameFlags;

typedef struct {
    uint16_t flags;
    uint8_t function; /**< POCSAG function bits, see LBJ_FUNC_* (valid with LbjHasDirection) */
    char train[7]; /**< train number digits */
    uint8_t train_fixed; /**< most bits repaired in a codeword that carries the number */
    bool train_lost; /**< a train number was sent but could not be read */
    uint16_t speed; /**< km/h */
    uint32_t km_x10; /**< kilometre mark in 0.1 km */
    char train_class[3]; /**< class letters in front of the number, e.g. "K", "G", "Z" */
    char loco[9]; /**< 3 digit type code + 5 digit road number */
    uint8_t loco_end; /**< the digit after the road number: 1 or 2 for the cab end, 0 = none */
    uint8_t route[LBJ_ROUTE_BYTES]; /**< route name in GB2312, left aligned, space padded */
    char longitude[10]; /**< dddmmmmmm: degrees and minutes with 4 decimals */
    char latitude[9]; /**< ddmmmmmm */
    uint8_t hour;
    uint8_t minute;

    uint8_t fixed_bits; /**< bit errors that were corrected */
    uint8_t bad_codewords; /**< codewords that could not be corrected */
    /* Message text as on a pager, '?' for unreadable nibbles; empty if not received */
    char raw_info[LBJ_INFO_NIBBLES + 1];
    char raw_info2[LBJ_INFO2_NIBBLES + 1];
} LbjFrame;

typedef void (*LbjFrameCallback)(const LbjFrame* frame, void* context);

typedef enum {
    LbjSectionNone,
    LbjSectionInfo,
    LbjSectionInfo2,
    LbjSectionTime,
} LbjSection;

typedef struct {
    LbjFrameCallback callback;
    void* context;

    LbjSection section;
    bool cw0_missing; /**< codeword 0 of the batch could not be read */
    bool info_implied; /**< info collected without seeing its address */
    bool info2_implied;
    bool have_function;
    uint8_t function;

    uint8_t info[LBJ_INFO_NIBBLES];
    uint8_t info_errors[LBJ_INFO_NIBBLES / 5]; /**< bits repaired, per codeword */
    uint8_t info2[LBJ_INFO2_NIBBLES];
    uint8_t time[LBJ_TIME_NIBBLES];
    uint8_t info_len;
    uint8_t info2_len;
    uint8_t time_len;
    bool info_seen;
    bool info2_seen;
    bool time_seen;

    uint8_t fixed_bits;
    uint8_t bad_codewords;

    uint32_t stat_frames; /**< frames handed to the callback */
    uint32_t stat_dropped; /**< LBJ transmissions with nothing usable left in them */
} LbjDecoder;

void lbj_decoder_init(LbjDecoder* decoder, LbjFrameCallback callback, void* context);

/** PocsagCallback: pass an LbjDecoder as the context of the POCSAG decoder. */
void lbj_decoder_on_pocsag_event(const PocsagEvent* event, void* context);

/** Character of a message nibble in pager notation. */
char lbj_nibble_char(uint8_t nibble);

/**
 * Longitude or latitude of a frame in units of 0.00001 degree.
 * @param text           LbjFrame.longitude or LbjFrame.latitude
 * @param degree_digits  3 for longitude, 2 for latitude
 */
uint32_t lbj_position_e5(const char* text, uint8_t degree_digits);

#ifdef __cplusplus
}
#endif
