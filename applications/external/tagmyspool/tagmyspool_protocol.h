/**
 * TagMySpool link protocol, version 2.
 *
 * Frames travel as the raw bytes of the Flipper RPC DataExchangeRequest message.
 *
 *   request:  [op] [seq] [payload...]
 *   response: [op | 0x80] [seq] [status] [payload...]
 *
 * The phone sends one request at a time and matches the response by seq.
 * The phone app has its own copy of these definitions. Change both together, and
 * raise TMS_PROTOCOL_VERSION when they stop being compatible.
 */
#pragma once

#define TMS_PROTOCOL_VERSION 2

#define TMS_RESPONSE_FLAG 0x80

/** Largest frame accepted from the phone. */
#define TMS_FRAME_MAX 64

typedef enum {
    /** -> (empty)          <- [protocol version] */
    TmsOpHello = 0x00,
    /** -> [timeout ms, LE16] <- [tag kind] [uid length] [uid...] */
    TmsOpConnectCard = 0x01,
    /** -> (empty)          <- (empty) */
    TmsOpDisconnectCard = 0x02,
    /** -> [PC/SC storage-card APDU]  <- [data...] [SW1] [SW2] */
    TmsOpApdu = 0x03,
} TmsOp;

typedef enum {
    TmsStatusOk = 0x00,
    TmsStatusNoCard = 0x01,
    TmsStatusUnsupportedTag = 0x02,
    TmsStatusBadRequest = 0x03,
} TmsStatus;
