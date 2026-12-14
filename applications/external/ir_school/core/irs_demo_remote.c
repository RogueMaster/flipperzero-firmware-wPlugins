#include "irs_demo_remote.h"

#include <string.h>

/* Made up; they belong to no real product. 0x2C is not a palindrome in binary,
 * so the LSB-first order shows on the Bits layer. */
#define TV_ADDRESS       0x2C
#define SOUNDBAR_ADDRESS 0x61
#define NEC_FIELD_BITS   8

static const char* const remote_names[IrsDemoRemoteCount] = {
    "TV remote",
    "Soundbar remote",
};

static const uint32_t addresses[IrsDemoRemoteCount] = {TV_ADDRESS, SOUNDBAR_ADDRESS};

static const uint32_t commands[IrsTvButtonCount] = {
    0x10, /* Power */
    0x11, /* Volume + */
    0x12, /* Volume - */
    0x13, /* Channel + */
    0x14, /* Channel - */
};

const char* irs_demo_remote_name(IrsDemoRemote remote) {
    return remote < IrsDemoRemoteCount ? remote_names[remote] : "";
}

IrsCode irs_demo_remote_press(IrsDemoRemote remote, IrsTvButton button) {
    IrsCode code = {0};
    strcpy(code.protocol, "NEC");
    code.is_decoded = true;
    code.address = addresses[remote < IrsDemoRemoteCount ? remote : IrsDemoRemoteTv];
    code.command = commands[button < IrsTvButtonCount ? button : IrsTvButtonPower];
    code.address_bits = NEC_FIELD_BITS;
    code.command_bits = NEC_FIELD_BITS;
    return code;
}
