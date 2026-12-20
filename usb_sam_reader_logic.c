#include "usb_sam_reader_logic.h"

#include <string.h>

uint16_t seader_usb_sam_normalize_command(
    uint8_t* output,
    size_t output_capacity,
    const uint8_t* command,
    uint16_t command_length) {
    if(!output || !command || command_length > output_capacity) return 0;

    memcpy(output, command, command_length);
    if(command_length < 5 || output[1] != 0xDA) return command_length;

    if(output[0] == 0x00) output[0] = 0xA0;
    if(output[4] == 0x00 || output[2] != 0x02 || output[3] != 0x63) {
        return command_length;
    }

    uint8_t data_length = output[4];
    if((uint16_t)(5U + data_length) > command_length) return command_length;

    bool has_expected_length = command_length > (uint16_t)(5U + data_length);
    uint16_t normalized_length = (uint16_t)(7U + data_length + (has_expected_length ? 2U : 0U));
    if(normalized_length > output_capacity) return command_length;

    memmove(output + 7, output + 5, data_length);
    output[4] = 0x00;
    output[5] = 0x00;
    output[6] = data_length;
    if(has_expected_length) {
        output[7U + data_length] = 0x00;
        output[8U + data_length] = 0x00;
    }
    return normalized_length;
}

static bool seader_usb_sam_raw_exchange(
    const SeaderUsbSamApduService* service,
    const uint8_t* command,
    uint16_t command_length,
    uint8_t* response,
    uint16_t response_capacity,
    uint16_t* response_length,
    uint8_t* command_scratch,
    size_t command_scratch_capacity) {
    uint16_t normalized_length = seader_usb_sam_normalize_command(
        command_scratch, command_scratch_capacity, command, command_length);
    if(normalized_length == 0) return false;
    return service->transceive(
        service->context,
        command_scratch,
        normalized_length,
        response,
        response_capacity,
        response_length);
}

bool seader_usb_sam_exchange(
    const SeaderUsbSamApduService* service,
    const uint8_t* command,
    uint16_t command_length,
    uint8_t* response,
    uint16_t response_capacity,
    uint16_t* response_length,
    uint8_t* command_scratch,
    size_t command_scratch_capacity) {
    if(!service || !service->transceive || !command || !response || !response_length ||
       !command_scratch || command_length == 0 || command_length > SEADER_USB_SAM_MAX_APDU ||
       response_capacity < 2) {
        return false;
    }

    uint16_t total = 0;
    if(!seader_usb_sam_raw_exchange(
           service,
           command,
           command_length,
           response,
           response_capacity,
           &total,
           command_scratch,
           command_scratch_capacity)) {
        goto transport_failure;
    }
    if(total > response_capacity) return false;

    uint8_t guard = 0;
    while(total >= 2 && response[total - 2] == 0x61 && guard++ < 16) {
        uint8_t expected = response[total - 1];
        total -= 2;
        uint16_t remaining = response_capacity - total;
        if(remaining < 2) break;

        const uint8_t get_response[5] = {0x00, 0xC0, 0x00, 0x00, expected};
        uint16_t received = 0;
        if(!seader_usb_sam_raw_exchange(
               service,
               get_response,
               sizeof(get_response),
               response + total,
               remaining,
               &received,
               command_scratch,
               command_scratch_capacity)) {
            goto transport_failure;
        }
        if(received > remaining) return false;
        total += received;
    }

    *response_length = total;
    return true;

transport_failure:
    response[0] = 0x6FU;
    response[1] = 0x00U;
    *response_length = 2U;
    return true;
}
