#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SEADER_USB_SAM_MAX_APDU 272U

typedef bool (*SeaderUsbSamRawTransceive)(
    void* context,
    const uint8_t* command,
    uint16_t command_length,
    uint8_t* response,
    uint16_t response_capacity,
    uint16_t* response_length);

typedef struct {
    void* context;
    SeaderUsbSamRawTransceive transceive;
} SeaderUsbSamApduService;

uint16_t seader_usb_sam_normalize_command(
    uint8_t* output,
    size_t output_capacity,
    const uint8_t* command,
    uint16_t command_length);

bool seader_usb_sam_exchange(
    const SeaderUsbSamApduService* service,
    const uint8_t* command,
    uint16_t command_length,
    uint8_t* response,
    uint16_t response_capacity,
    uint16_t* response_length,
    uint8_t* command_scratch,
    size_t command_scratch_capacity);
