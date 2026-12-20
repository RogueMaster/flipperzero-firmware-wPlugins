#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    SeaderUsbCcidFrameNeedMore,
    SeaderUsbCcidFrameReady,
    SeaderUsbCcidFrameInvalidLength,
} SeaderUsbCcidFrameState;

typedef enum {
    SeaderUsbCcidActionGetAtr,
    SeaderUsbCcidActionSlotStatus,
    SeaderUsbCcidActionTransfer,
    SeaderUsbCcidActionSetParameters,
    SeaderUsbCcidActionDefaultParameters,
} SeaderUsbCcidAction;

typedef struct {
    uint8_t type;
    uint8_t slot;
    uint8_t sequence;
    uint8_t parameter;
    const uint8_t* payload;
    uint16_t payload_length;
    SeaderUsbCcidAction action;
} SeaderUsbCcidCommand;

SeaderUsbCcidFrameState seader_usb_ccid_frame_state(
    const uint8_t* data,
    size_t data_length,
    size_t maximum_length,
    size_t* frame_length);

bool seader_usb_ccid_decode(
    const uint8_t* frame,
    size_t frame_length,
    SeaderUsbCcidCommand* command);
