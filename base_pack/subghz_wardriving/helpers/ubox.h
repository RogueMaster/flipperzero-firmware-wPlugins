#pragma once

// Minimal RX-only u-blox UBX parser, by apfxtech

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define UBX_SYNC1         0xB5
#define UBX_SYNC2         0x62
#define UBX_NAV_CLASS     0x01
#define UBX_NAV_PVT_ID    0x07
#define UBX_NAV_PVT_LEN   92
#define UBX_NAV_PVT_LEN_7 84 /**< u-blox 7 */

#define UBX_PAYLOAD_USED 32 /**< Nothing after it is read */

typedef enum {
    UboxStateSync1,
    UboxStateSync2,
    UboxStateClass,
    UboxStateId,
    UboxStateLen1,
    UboxStateLen2,
    UboxStatePayload,
    UboxStateCkA,
    UboxStateCkB,
} UboxState;

typedef struct {
    UboxState state;
    uint8_t msg_class;
    uint8_t msg_id;
    uint16_t len;
    uint16_t index;
    uint8_t ck_a;
    uint8_t ck_b;
    uint8_t calc_a;
    uint8_t calc_b;
    uint8_t payload[UBX_PAYLOAD_USED];
} UboxRx;

typedef struct {
    int32_t lat; /**< Latitude in degrees * 1e7 */
    int32_t lon; /**< Longitude in degrees * 1e7 */
    uint8_t sats; /**< Satellites used in fix */
    uint8_t hour;
    uint8_t min;
    uint8_t sec;
    bool time_valid; /**< validTime */
    bool valid; /**< gnssFixOK */
} UboxPvt;

typedef enum {
    UboxRxResultNone,
    UboxRxResultMessage, /**< Some other message is complete, so module and baud rate are right */
    UboxRxResultPvt, /**< A NAV-PVT is complete */
} UboxRxResult;

/** Reset the parser to its initial state */
void ubox_rx_init(UboxRx* rx);

/**
 * Feed a single byte to the parser.
 *
 * @param rx    Parser state
 * @param byte  Incoming byte
 * @param out   Filled only with UboxRxResultPvt
 */
UboxRxResult ubox_rx_byte(UboxRx* rx, uint8_t byte, UboxPvt* out);
