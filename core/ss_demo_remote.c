#include "ss_demo_remote.h"

#include <string.h>

#include "ss_profiles.h"

#define LIGHT_KEY  0xA5C3F1
#define LIGHT_BITS 24

#define GATE_BUTTON       0x2
#define GATE_SERIAL       0x0123456
#define GATE_BITS         64
#define GATE_BUTTON_SHIFT 60
#define GATE_SERIAL_SHIFT 32

/* An odd multiplier (2^32 / golden ratio) maps every press to a different hop. */
#define HOP_MULTIPLIER 0x9E3779B1u
#define HOP_OFFSET     0x1A2B3C4Du

static SsCode light_code(void) {
    SsCode code = {0};
    strcpy(code.protocol, "Princeton");
    code.kind = SsKindFixed;
    code.reported_bits = LIGHT_BITS;
    code.bit_count = LIGHT_BITS;
    code.key = LIGHT_KEY;
    return code;
}

static SsCode gate_code(uint32_t press) {
    const uint32_t hop = HOP_OFFSET + press * HOP_MULTIPLIER;
    const uint64_t fields = ((uint64_t)GATE_BUTTON << GATE_BUTTON_SHIFT) |
                            ((uint64_t)GATE_SERIAL << GATE_SERIAL_SHIFT) | hop;
    SsCode code = {0};
    strcpy(code.protocol, "KeeLoq");
    code.kind = SsKindRolling;
    code.reported_bits = GATE_BITS;
    code.bit_count = GATE_BITS;
    code.key = ss_reverse_bits(fields, GATE_BITS); /* KeeLoq goes out last bit first */
    return code;
}

SsCode ss_demo_remote_press(SsDemoRemote remote, uint32_t press) {
    return remote == SsDemoGate ? gate_code(press) : light_code();
}
