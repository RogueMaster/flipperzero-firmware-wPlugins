#pragma once

// ISO 14443-3A bits the rules share with the emulation and scout_xtx: no firmware headers, as the
// rules build on the host for the tests

#include <stddef.h>
#include <stdint.h>

// 7-bit frames
#define SCOUT_CMD_REQA (0x26)
#define SCOUT_CMD_WUPA (0x52)
#define SCOUT_CMD_GEN1 (0x40) // the Gen1 backdoor wake-up

// MIFARE Classic 1K's SAK: the only one MF3 sends its RATS to, and TP is spotted on
#define SCOUT_SAK_MFC_1K (0x08U)

// RATS, ISO 14443-4's first frame: E0, then FSDI and CID
#define SCOUT_CMD_RATS   (0xE0)
#define SCOUT_RATS_PARAM (0x80)

// A tag's 4-bit ACK or NAK
#define SCOUT_ACK_BITS     (4U)
#define SCOUT_ACK          (0x0AU)
// NAKs that refuse the command, so nothing was written
#define SCOUT_NAK_ARGUMENT (0x00U)
#define SCOUT_NAK_CRC      (0x01U)
#define SCOUT_NAK_AUTH     (0x04U)

static inline uint16_t scout_crc_a(const uint8_t* data, size_t len) {
    uint16_t crc = 0x6363;
    for(size_t i = 0; i < len; i++) {
        uint8_t byte = data[i] ^ (uint8_t)crc;
        byte ^= (uint8_t)(byte << 4);
        crc = (crc >> 8) ^ ((uint16_t)byte << 8) ^ ((uint16_t)byte << 3) ^ (byte >> 4);
    }
    return crc;
}
