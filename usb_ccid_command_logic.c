#include "usb_ccid_command_logic.h"

#include <limits.h>

#define SEADER_USB_CCID_HEADER_LENGTH 10U

static uint32_t seader_usb_ccid_read_length(const uint8_t* data) {
    return (uint32_t)data[1] | ((uint32_t)data[2] << 8U) | ((uint32_t)data[3] << 16U) |
           ((uint32_t)data[4] << 24U);
}

static SeaderUsbCcidAction seader_usb_ccid_action(uint8_t type) {
    switch(type) {
    case 0x62U:
        return SeaderUsbCcidActionGetAtr;
    case 0x6FU:
        return SeaderUsbCcidActionTransfer;
    case 0x61U:
        return SeaderUsbCcidActionSetParameters;
    case 0x6CU:
    case 0x6DU:
        return SeaderUsbCcidActionDefaultParameters;
    case 0x63U:
    case 0x65U:
    default:
        return SeaderUsbCcidActionSlotStatus;
    }
}

SeaderUsbCcidFrameState seader_usb_ccid_frame_state(
    const uint8_t* data,
    size_t data_length,
    size_t maximum_length,
    size_t* frame_length) {
    if(frame_length) *frame_length = 0U;
    if(!data || data_length < SEADER_USB_CCID_HEADER_LENGTH) {
        return SeaderUsbCcidFrameNeedMore;
    }

    const uint32_t payload_length = seader_usb_ccid_read_length(data);
    if(payload_length > UINT16_MAX || maximum_length < SEADER_USB_CCID_HEADER_LENGTH ||
       (size_t)payload_length > maximum_length - SEADER_USB_CCID_HEADER_LENGTH) {
        return SeaderUsbCcidFrameInvalidLength;
    }

    const size_t total = SEADER_USB_CCID_HEADER_LENGTH + (size_t)payload_length;
    if(frame_length) *frame_length = total;
    return data_length < total ? SeaderUsbCcidFrameNeedMore : SeaderUsbCcidFrameReady;
}

bool seader_usb_ccid_decode(
    const uint8_t* frame,
    size_t frame_length,
    SeaderUsbCcidCommand* command) {
    if(!command) return false;

    size_t expected = 0U;
    if(seader_usb_ccid_frame_state(frame, frame_length, frame_length, &expected) !=
           SeaderUsbCcidFrameReady ||
       expected != frame_length) {
        return false;
    }

    const uint16_t payload_length = (uint16_t)seader_usb_ccid_read_length(frame);
    *command = (SeaderUsbCcidCommand){
        .type = frame[0],
        .slot = frame[5],
        .sequence = frame[6],
        .parameter = frame[7],
        .payload = frame + SEADER_USB_CCID_HEADER_LENGTH,
        .payload_length = payload_length,
        .action = seader_usb_ccid_action(frame[0]),
    };
    return true;
}
