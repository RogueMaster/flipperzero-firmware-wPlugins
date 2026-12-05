#include "desfire.h"

#include <string.h>

/* ISO 7816-4 wrapping of native DESFire commands: 90 <cmd> 00 00 [Lc <data>] 00 */
#define DESFIRE_ISO_CLA          (0x90U)
#define DESFIRE_ISO_SW1          (0x91U)
#define DESFIRE_ISO_HEADER_SIZE  (5U) /* CLA INS P1 P2 Lc */
#define DESFIRE_ISO_TRAILER_SIZE (1U) /* Le */
#define DESFIRE_ISO_SW_SIZE      (2U)

#define DESFIRE_MAX_PARAMS_SIZE (8U)
#define DESFIRE_MAX_FRAME_SIZE  (64U)

#define DESFIRE_CMD_GET_VERSION        (0x60U)
#define DESFIRE_CMD_SELECT_APPLICATION (0x5AU)
#define DESFIRE_CMD_READ_DATA          (0xBDU)
#define DESFIRE_CMD_GET_VALUE          (0x6CU)
#define DESFIRE_CMD_GET_FILE_SETTINGS  (0xF5U)
#define DESFIRE_CMD_ADDITIONAL_FRAME   (0xAFU)

#define DESFIRE_CARD_STATUS_OK                    (0x00U)
#define DESFIRE_CARD_STATUS_PERMISSION_DENIED     (0x9DU)
#define DESFIRE_CARD_STATUS_APPLICATION_NOT_FOUND (0xA0U)
#define DESFIRE_CARD_STATUS_AUTHENTICATION_ERROR  (0xAEU)
#define DESFIRE_CARD_STATUS_ADDITIONAL_FRAME      (0xAFU)
#define DESFIRE_CARD_STATUS_FILE_NOT_FOUND        (0xF0U)

#define DESFIRE_VALUE_SIZE               (4U)
#define DESFIRE_OFFSET_SIZE              (3U)
#define DESFIRE_FILE_TYPE_VALUE          (0x02U)
#define DESFIRE_VALUE_FILE_SETTINGS_SIZE (17U)
#define DESFIRE_VERSION_SIZE             (28U)

#define DESFIRE_HW_TYPE_DESFIRE (0x01U)

static uint32_t desfire_read_le(const uint8_t* bytes, size_t size) {
    uint32_t value = 0;
    for(size_t i = size; i > 0; i--) {
        value = (value << 8) | bytes[i - 1];
    }
    return value;
}

static void desfire_write_le(uint8_t* bytes, uint32_t value, size_t size) {
    for(size_t i = 0; i < size; i++) {
        bytes[i] = (uint8_t)(value >> (8 * i));
    }
}

static DesfireStatus desfire_map_card_status(uint8_t card_status) {
    switch(card_status) {
    case DESFIRE_CARD_STATUS_OK:
        return DesfireStatusOk;
    case DESFIRE_CARD_STATUS_PERMISSION_DENIED:
        return DesfireStatusPermissionDenied;
    case DESFIRE_CARD_STATUS_APPLICATION_NOT_FOUND:
        return DesfireStatusApplicationNotFound;
    case DESFIRE_CARD_STATUS_AUTHENTICATION_ERROR:
        return DesfireStatusAuthenticationError;
    case DESFIRE_CARD_STATUS_FILE_NOT_FOUND:
        return DesfireStatusFileNotFound;
    default:
        return DesfireStatusCardError;
    }
}

/** Exchange a single frame. On success card_status holds the DESFire status byte. */
static DesfireStatus desfire_exchange_frame(
    const DesfireTransport* transport,
    uint8_t command,
    const uint8_t* params,
    size_t params_size,
    uint8_t* frame,
    size_t* frame_size,
    uint8_t* card_status) {
    uint8_t apdu[DESFIRE_ISO_HEADER_SIZE + DESFIRE_MAX_PARAMS_SIZE + DESFIRE_ISO_TRAILER_SIZE];
    size_t apdu_size = 0;

    apdu[apdu_size++] = DESFIRE_ISO_CLA;
    apdu[apdu_size++] = command;
    apdu[apdu_size++] = 0x00; /* P1 */
    apdu[apdu_size++] = 0x00; /* P2 */
    if(params_size > 0) {
        apdu[apdu_size++] = (uint8_t)params_size;
        memcpy(&apdu[apdu_size], params, params_size);
        apdu_size += params_size;
    }
    apdu[apdu_size++] = 0x00; /* Le */

    size_t rx_size = 0;
    if(!transport->transceive(
           transport->context, apdu, apdu_size, frame, DESFIRE_MAX_FRAME_SIZE, &rx_size)) {
        return DesfireStatusTransportError;
    }
    if(rx_size < DESFIRE_ISO_SW_SIZE) return DesfireStatusMalformedResponse;
    if(frame[rx_size - DESFIRE_ISO_SW_SIZE] != DESFIRE_ISO_SW1) return DesfireStatusNotDesfire;

    *card_status = frame[rx_size - 1];
    *frame_size = rx_size - DESFIRE_ISO_SW_SIZE;
    return DesfireStatusOk;
}

/**
 * Run a command, following "additional frame" answers until the card is done,
 * and collect all response data.
 */
static DesfireStatus desfire_command(
    const DesfireTransport* transport,
    uint8_t command,
    const uint8_t* params,
    size_t params_size,
    uint8_t* response,
    size_t response_capacity,
    size_t* response_size) {
    if(params_size > DESFIRE_MAX_PARAMS_SIZE) return DesfireStatusMalformedResponse;

    size_t collected = 0;
    uint8_t card_status = DESFIRE_CARD_STATUS_ADDITIONAL_FRAME;
    bool first_frame = true;

    while(card_status == DESFIRE_CARD_STATUS_ADDITIONAL_FRAME) {
        uint8_t frame[DESFIRE_MAX_FRAME_SIZE];
        size_t frame_size = 0;
        DesfireStatus status = desfire_exchange_frame(
            transport,
            first_frame ? command : DESFIRE_CMD_ADDITIONAL_FRAME,
            first_frame ? params : NULL,
            first_frame ? params_size : 0,
            frame,
            &frame_size,
            &card_status);
        if(status != DesfireStatusOk) return status;

        if(collected + frame_size > response_capacity) return DesfireStatusMalformedResponse;
        if(frame_size > 0) memcpy(&response[collected], frame, frame_size);
        collected += frame_size;
        first_frame = false;
    }

    *response_size = collected;
    return desfire_map_card_status(card_status);
}

/** Run a command whose answer must be exactly expected_size bytes long. */
static DesfireStatus desfire_command_exact(
    const DesfireTransport* transport,
    uint8_t command,
    const uint8_t* params,
    size_t params_size,
    uint8_t* response,
    size_t expected_size) {
    size_t response_size = 0;
    DesfireStatus status = desfire_command(
        transport, command, params, params_size, response, expected_size, &response_size);
    if(status == DesfireStatusOk && response_size != expected_size) {
        status = DesfireStatusMalformedResponse;
    }
    return status;
}

static void desfire_parse_version_info(const uint8_t* bytes, DesfireVersionInfo* info) {
    info->vendor_id = bytes[0];
    info->type = bytes[1];
    info->subtype = bytes[2];
    info->major_version = bytes[3];
    info->minor_version = bytes[4];
    info->storage_size = bytes[5];
    info->protocol = bytes[6];
}

DesfireStatus desfire_get_version(const DesfireTransport* transport, DesfireVersion* version) {
    uint8_t response[DESFIRE_VERSION_SIZE];
    DesfireStatus status = desfire_command_exact(
        transport, DESFIRE_CMD_GET_VERSION, NULL, 0, response, sizeof(response));
    if(status != DesfireStatusOk) return status;

    desfire_parse_version_info(&response[0], &version->hardware);
    desfire_parse_version_info(&response[7], &version->software);
    memcpy(version->uid, &response[14], DESFIRE_UID_SIZE);
    memcpy(version->batch, &response[21], DESFIRE_BATCH_SIZE);
    version->production_week = response[26];
    version->production_year = response[27];
    return DesfireStatusOk;
}

DesfireStatus
    desfire_select_application(const DesfireTransport* transport, const DesfireAid* aid) {
    return desfire_command_exact(
        transport, DESFIRE_CMD_SELECT_APPLICATION, aid->bytes, DESFIRE_AID_SIZE, NULL, 0);
}

DesfireStatus desfire_read_data(
    const DesfireTransport* transport,
    DesfireFileId file_id,
    uint32_t offset,
    uint8_t* data,
    size_t length) {
    uint8_t params[1 + 2 * DESFIRE_OFFSET_SIZE];
    params[0] = file_id;
    desfire_write_le(&params[1], offset, DESFIRE_OFFSET_SIZE);
    desfire_write_le(&params[1 + DESFIRE_OFFSET_SIZE], (uint32_t)length, DESFIRE_OFFSET_SIZE);

    return desfire_command_exact(
        transport, DESFIRE_CMD_READ_DATA, params, sizeof(params), data, length);
}

DesfireStatus
    desfire_get_value(const DesfireTransport* transport, DesfireFileId file_id, int32_t* value) {
    uint8_t response[DESFIRE_VALUE_SIZE];
    DesfireStatus status = desfire_command_exact(
        transport, DESFIRE_CMD_GET_VALUE, &file_id, sizeof(file_id), response, sizeof(response));
    if(status != DesfireStatusOk) return status;

    *value = (int32_t)desfire_read_le(response, DESFIRE_VALUE_SIZE);
    return DesfireStatusOk;
}

DesfireStatus desfire_get_value_file_settings(
    const DesfireTransport* transport,
    DesfireFileId file_id,
    DesfireValueFileSettings* settings) {
    uint8_t response[DESFIRE_VALUE_FILE_SETTINGS_SIZE];
    size_t response_size = 0;
    DesfireStatus status = desfire_command(
        transport,
        DESFIRE_CMD_GET_FILE_SETTINGS,
        &file_id,
        sizeof(file_id),
        response,
        sizeof(response),
        &response_size);
    if(status != DesfireStatusOk) return status;
    if(response_size < 1) return DesfireStatusMalformedResponse;
    if(response[0] != DESFIRE_FILE_TYPE_VALUE) return DesfireStatusWrongFileType;
    if(response_size != DESFIRE_VALUE_FILE_SETTINGS_SIZE) return DesfireStatusMalformedResponse;

    /* type(1) communication(1) access rights(2) lower(4) upper(4) credit(4) enabled(1) */
    settings->lower_limit = (int32_t)desfire_read_le(&response[4], DESFIRE_VALUE_SIZE);
    settings->upper_limit = (int32_t)desfire_read_le(&response[8], DESFIRE_VALUE_SIZE);
    settings->limited_credit_value = (int32_t)desfire_read_le(&response[12], DESFIRE_VALUE_SIZE);
    settings->limited_credit_enabled = (response[16] & 0x01U) != 0;
    return DesfireStatusOk;
}

DesfireGeneration desfire_version_get_generation(const DesfireVersion* version) {
    if(version->hardware.type != DESFIRE_HW_TYPE_DESFIRE) return DesfireGenerationUnknown;

    switch(version->hardware.major_version) {
    case 0x00:
        return DesfireGenerationEv0;
    case 0x01:
        return DesfireGenerationEv1;
    case 0x12:
        return DesfireGenerationEv2;
    case 0x33:
        return DesfireGenerationEv3;
    default:
        return DesfireGenerationUnknown;
    }
}

const char* desfire_generation_get_name(DesfireGeneration generation) {
    switch(generation) {
    case DesfireGenerationEv0:
        return "EV0";
    case DesfireGenerationEv1:
        return "EV1";
    case DesfireGenerationEv2:
        return "EV2";
    case DesfireGenerationEv3:
        return "EV3";
    case DesfireGenerationUnknown:
    default:
        return "unknown";
    }
}

uint32_t desfire_version_get_storage_bytes(const DesfireVersion* version) {
    /* Upper 7 bits: n with size = 2^n; lowest bit set means "between 2^n and 2^(n+1)". */
    uint8_t exponent = version->hardware.storage_size >> 1;
    return exponent < 32 ? (1UL << exponent) : 0;
}
