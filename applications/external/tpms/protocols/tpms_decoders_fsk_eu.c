#include "tpms_proto.h"
#include "tpms_bits.h"

#include <string.h>

bool tpms_decode_renault(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame) {
    uint8_t b[9] = {0};
    if(tpms_manchester_decode(bits, 0, nbits, b, 72) < 72) return false;
    if(tpms_crc8(b, 8, 0x07, 0x00) != b[8]) return false;

    const int16_t temp = (int16_t)b[2] - 30;
    if(temp < -50 || temp > 150) return false;

    const uint32_t raw_p = ((uint32_t)(b[0] & 0x03) << 8) | b[1];
    frame->id = ((uint32_t)b[5] << 16) | ((uint32_t)b[4] << 8) | b[3];
    frame->bit_count = 72;
    frame->pressure_kpa_x100 = (int32_t)raw_p * 75;
    frame->temperature_c = temp;
    frame->flags = b[0] >> 2;
    frame->have = TPMS_HAS_PRESSURE | TPMS_HAS_TEMP | TPMS_HAS_FLAGS;
    memcpy(frame->raw, b, 9);
    frame->raw_len = 9;
    return true;
}

bool tpms_decode_renault_0435r(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame) {
    uint8_t b[9] = {0};
    if(tpms_manchester_decode(bits, 0, nbits, b, 72) < 72) return false;
    if(tpms_xor_bytes(b, 9) != 0) return false;

    const uint8_t tick = b[8] & 0x7F;
    const bool has_tick = (b[8] >> 7) != 0;
    if(b[8] != 0 && (!has_tick || tick > 30)) return false;

    /* Production frames use high nibble 0xC; LF-activated relearn frames use 0xD. */
    if((b[3] & 0xF0) != 0xC0 && (b[3] & 0xF0) != 0xD0) return false;

    frame->id = ((uint32_t)b[0] << 16) | ((uint32_t)b[1] << 8) | b[2];
    frame->bit_count = 72;
    frame->pressure_kpa_x100 = ((int32_t)b[4] * 400 + 1) / 3;
    frame->temperature_c = (int16_t)b[5] - 50;
    frame->flags = b[3];
    frame->have = TPMS_HAS_PRESSURE | TPMS_HAS_TEMP | TPMS_HAS_FLAGS;
    memcpy(frame->raw, b, 9);
    frame->raw_len = 9;
    return true;
}

bool tpms_decode_citroen_jeep(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame) {
    uint8_t b[10] = {0};
    if(tpms_manchester_decode(bits, 0, nbits, b, 80) < 80) return false;
    if(b[6] == 0 || b[7] == 0) return false;
    if(tpms_xor_bytes(&b[1], 9) != 0) return false;

    /* Continental/VDO/FCA (Jeep) uses state 0xDC/0xDD with 2x Citroen pressure step. */
    const bool is_jeep = (b[0] == 0xDC || b[0] == 0xDD);
    frame->model_override = is_jeep ? "Jeep/FCA" : "Citroen/PSA";
    frame->id = ((uint32_t)b[1] << 24) | ((uint32_t)b[2] << 16) | ((uint32_t)b[3] << 8) | b[4];
    frame->bit_count = 80;
    frame->pressure_kpa_x100 = ((int32_t)b[6] * (is_jeep ? 2728 : 1364) + 5) / 10;
    frame->temperature_c = (int16_t)b[7] - 50;
    frame->flags = b[5] >> 4;
    frame->have = TPMS_HAS_PRESSURE | TPMS_HAS_TEMP | TPMS_HAS_FLAGS;
    memcpy(frame->raw, b, 10);
    frame->raw_len = 10;
    return true;
}

bool tpms_decode_ford(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame) {
    uint8_t b[8] = {0};
    if(tpms_manchester_decode(bits, 0, nbits, b, 64) < 64) return false;
    if((tpms_add_bytes(b, 7) & 0xFF) != b[7]) return false;

    const uint32_t id = ((uint32_t)b[0] << 24) | ((uint32_t)b[1] << 16) | ((uint32_t)b[2] << 8) |
                        b[3];
    if(id == 0) return false;

    const uint16_t raw_p = (uint16_t)(((uint16_t)(b[6] & 0x20) << 3) | b[4]);
    const int32_t psi_x100 = (int32_t)raw_p * 25;

    frame->id = id;
    frame->bit_count = 64;
    frame->pressure_kpa_x100 = tpms_kpa_from_psi_x100(psi_x100);
    frame->flags = b[6];
    frame->have = TPMS_HAS_PRESSURE | TPMS_HAS_FLAGS;

    /* Temperature is valid only when MSB is clear and flags low nibble is not 0xB. */
    if((b[5] & 0x80) == 0 && (b[6] & 0x0F) != 0x0B) {
        frame->temperature_c = (int16_t)b[5] - 56;
        frame->have |= TPMS_HAS_TEMP;
    }
    if(b[6] & 0x40) frame->have |= TPMS_MOVING;

    memcpy(frame->raw, b, 8);
    frame->raw_len = 8;
    return true;
}

bool tpms_decode_abarth_q85(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame) {
    uint8_t b[12] = {0};
    const uint16_t decoded = tpms_manchester_decode(bits, 0, nbits, b, 96);
    if(decoded < 72) return false;
    if(tpms_xor_bytes(b, 9) != 0) return false;

    /* Check 12-byte EGQ Q85 first (adds 0x40 marker + little-endian CRC-16 CCITT-FALSE). */
    if(decoded >= 96 && b[9] == 0x40) {
        const uint16_t expected = (uint16_t)b[10] | ((uint16_t)b[11] << 8);
        if(tpms_crc16(b, 10, 0x1021, 0xFFFF) == expected) {
            const int16_t temp = (int16_t)b[6] - 55;
            if(temp < -20 || temp > 80) return false;

            frame->model_override = "EGQ Q85";
            frame->id = ((uint32_t)b[0] << 24) | ((uint32_t)b[1] << 16) | ((uint32_t)b[2] << 8) |
                        b[3];
            frame->bit_count = 96;
            frame->pressure_kpa_x100 = (int32_t)b[5] * 300;
            frame->temperature_c = temp;
            frame->flags = ((uint16_t)b[7] << 8) | b[4];
            frame->have = TPMS_HAS_PRESSURE | TPMS_HAS_TEMP | TPMS_HAS_FLAGS;
            memcpy(frame->raw, b, 12);
            frame->raw_len = 12;
            return true;
        }
    }

    const int16_t temp = (int16_t)b[6] - 50;
    if(temp < -50 || temp > 125) return false;

    frame->model_override = "VDO TG1C";
    frame->id = ((uint32_t)b[0] << 24) | ((uint32_t)b[1] << 16) | ((uint32_t)b[2] << 8) | b[3];
    frame->bit_count = 72;
    frame->pressure_kpa_x100 = (int32_t)b[5] * 138;
    frame->temperature_c = temp;
    frame->flags = ((uint16_t)b[7] << 8) | b[4];
    frame->have = TPMS_HAS_PRESSURE | TPMS_HAS_TEMP | TPMS_HAS_FLAGS;
    memcpy(frame->raw, b, 9);
    frame->raw_len = 9;
    return true;
}

bool tpms_decode_porsche(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame) {
    uint8_t b[10] = {0};
    uint16_t decoded = 0;
    tpms_diff_manchester_decode(bits, 0, nbits, b, 80, &decoded);
    if(decoded < 80) return false;
    if(tpms_crc16(b, 10, 0x1021, 0xFFFF) != 0) return false;

    frame->id = ((uint32_t)b[0] << 24) | ((uint32_t)b[1] << 16) | ((uint32_t)b[2] << 8) | b[3];
    frame->bit_count = 80;
    frame->pressure_kpa_x100 = (int32_t)b[4] * 250 - 10000;
    frame->temperature_c = (int16_t)b[5] - 40;
    frame->flags = ((uint16_t)b[6] << 8) | b[7];
    frame->have = TPMS_HAS_PRESSURE | TPMS_HAS_TEMP | TPMS_HAS_FLAGS;
    memcpy(frame->raw, b, 10);
    frame->raw_len = 10;
    return true;
}

bool tpms_decode_bmw_g3(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame) {
    uint8_t b[11] = {0};
    uint16_t decoded = 0;
    tpms_diff_manchester_decode(bits, 0, nbits, b, 88, &decoded);
    if(decoded < 80) return false;

    uint8_t bytes = 0;
    if(decoded >= 88 && tpms_crc16(b, 11, 0x1021, 0x0000) == 0) {
        bytes = 11;
        frame->model_override = "BMW Gen3";
    } else if(tpms_crc16(b, 10, 0x1021, 0x0000) == 0) {
        bytes = 10;
        frame->model_override = "BMW Gen2";
    } else {
        return false;
    }

    frame->id = ((uint32_t)b[0] << 24) | ((uint32_t)b[1] << 16) | ((uint32_t)b[2] << 8) | b[3];
    frame->bit_count = (uint8_t)(bytes * 8);
    frame->pressure_kpa_x100 = ((int32_t)b[4] - 43) * 250;
    frame->temperature_c = (int16_t)b[5] - 40;
    frame->flags = ((uint16_t)b[6] << 8) | b[7];
    frame->have = TPMS_HAS_PRESSURE | TPMS_HAS_TEMP | TPMS_HAS_FLAGS;
    memcpy(frame->raw, b, bytes);
    frame->raw_len = bytes;
    return true;
}

bool tpms_decode_bmw_audi(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame) {
    uint8_t b[11] = {0};
    const uint16_t decoded = tpms_manchester_decode(bits, 0, nbits, b, 88);
    if(decoded < 64) return false;

    tpms_bits_invert_partial(b, decoded);

    uint8_t bytes = 0;
    if(decoded >= 88 && tpms_crc8(b, 11, 0x2F, 0xAA) == 0) {
        bytes = 11;
        frame->model_override = "BMW Gen4/5";
    } else if(tpms_crc8(b, 8, 0x2F, 0xAA) == 0) {
        bytes = 8;
        frame->model_override = "Audi Alert";
    } else {
        return false;
    }

    frame->id = ((uint32_t)b[1] << 24) | ((uint32_t)b[2] << 16) | ((uint32_t)b[3] << 8) | b[4];
    frame->bit_count = (uint8_t)(bytes * 8);
    frame->pressure_kpa_x100 = (int32_t)b[5] * 245;
    frame->temperature_c = (int16_t)b[6] - 52;
    frame->flags = b[0];
    frame->have = TPMS_HAS_PRESSURE | TPMS_HAS_TEMP | TPMS_HAS_FLAGS;
    memcpy(frame->raw, b, bytes);
    frame->raw_len = bytes;
    return true;
}

bool tpms_decode_mercedes_benz(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame) {
    if(nbits < 80) return false;
    const uint8_t* b = bits;
    if(b[0] != 0x83 && b[0] != 0xA3) return false;
    if(tpms_crc8(b, 10, 0x2F, 0xAA) != 0) return false;

    const int32_t psi_x100 = ((int32_t)b[5] * 400 + 5) / 11;
    frame->id = ((uint32_t)b[1] << 24) | ((uint32_t)b[2] << 16) | ((uint32_t)b[3] << 8) | b[4];
    frame->bit_count = 80;
    frame->pressure_kpa_x100 = tpms_kpa_from_psi_x100(psi_x100);
    frame->temperature_c = (int16_t)b[6] - 51;
    frame->flags = b[7] >> 5;
    frame->have = TPMS_HAS_PRESSURE | TPMS_HAS_TEMP | TPMS_HAS_FLAGS;
    memcpy(frame->raw, b, 10);
    frame->raw_len = 10;
    return true;
}

bool tpms_decode_airpuxem(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame) {
    uint8_t raw[11] = {0};
    if(tpms_manchester_decode(bits, 0, nbits, raw, 84) < 84) return false;
    if((raw[0] >> 4) != 0x5) return false;

    uint8_t p[10] = {0};
    tpms_bits_extract(raw, 4, 80, p);
    if(tpms_crc8(p, 8, 0x2F, 0xAA) != p[8]) return false;

    const int32_t pressure_kpa =
        (int32_t)(p[5] | (((p[4] >> 7) & 1U) << 8) | (((p[4] >> 3) & 1U) << 9)) - 100;
    frame->id = ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
    frame->bit_count = 84;
    frame->pressure_kpa_x100 = pressure_kpa * 100;
    frame->temperature_c = (int8_t)p[6];
    frame->flags = (p[4] >> 4) & 0x07;
    frame->have = TPMS_HAS_PRESSURE | TPMS_HAS_TEMP | TPMS_HAS_FLAGS;
    memcpy(frame->raw, p, 10);
    frame->raw_len = 10;
    return true;
}

bool tpms_decode_ave(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame) {
    uint8_t b[8] = {0};
    uint16_t decoded = 0;
    tpms_diff_manchester_decode(bits, 0, nbits, b, 64, &decoded);
    if(decoded < 64) return false;
    if(tpms_crc8(b, 8, 0x31, 0xFF) != 0) return false;

    const uint8_t mode = (b[6] >> 6) & 0x03;
    const uint8_t batt = (b[6] >> 3) & 0x07;
    const int32_t p_raw = b[4];
    int32_t pressure_kpa_x100;

    switch(mode) {
    case 0:
        pressure_kpa_x100 = ((p_raw - 47) * 2352 + (p_raw >= 47 ? 5 : -5)) / 10;
        break;
    case 2:
        pressure_kpa_x100 = ((p_raw * 10 - 182) * 5491 + (p_raw * 10 >= 182 ? 50 : -50)) / 100;
        break;
    case 3:
        pressure_kpa_x100 = (p_raw * 5491 + 5) / 10;
        break;
    case 1:
    default:
        pressure_kpa_x100 = (p_raw * 2352 + 5) / 10;
        break;
    }

    frame->id = ((uint32_t)b[0] << 24) | ((uint32_t)b[1] << 16) | ((uint32_t)b[2] << 8) | b[3];
    frame->bit_count = 64;
    frame->pressure_kpa_x100 = pressure_kpa_x100;
    frame->temperature_c = (int16_t)b[5] - 50;
    frame->flags = b[6] & 0x07;
    frame->have = TPMS_HAS_PRESSURE | TPMS_HAS_TEMP | TPMS_HAS_BATTERY | TPMS_HAS_FLAGS;
    if(batt == 7) frame->have |= TPMS_BATTERY_LOW;
    memcpy(frame->raw, b, 8);
    frame->raw_len = 8;
    return true;
}

bool tpms_decode_truck(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame) {
    uint8_t raw[10] = {0};
    if(tpms_manchester_decode(bits, 0, nbits, raw, 76) < 76) return false;

    uint8_t b[9] = {0};
    tpms_bits_extract(raw, 4, 72, b);
    if(b[0] == 0 && b[1] == 0 && b[2] == 0 && b[3] == 0) return false;
    if(tpms_xor_bytes(b, 9) != 0) return false;

    /* Solar truck kits use wheel positions 1..6; rejects 4-bit-shifted Citroen/VDO collisions. */
    if(b[4] < 1 || b[4] > 6) return false;

    const uint8_t flags = b[5] >> 4;
    const uint16_t pressure_kpa = (uint16_t)(((uint16_t)(b[5] & 0x0F) << 8) | b[6]);

    frame->id = ((uint32_t)b[0] << 24) | ((uint32_t)b[1] << 16) | ((uint32_t)b[2] << 8) | b[3];
    frame->bit_count = 72;
    frame->pressure_kpa_x100 = (int32_t)pressure_kpa * 100;
    frame->temperature_c = (int8_t)b[7];
    frame->flags = flags;
    frame->have = TPMS_HAS_PRESSURE | TPMS_HAS_TEMP | TPMS_HAS_BATTERY | TPMS_HAS_FLAGS;
    if((flags & 0x03) != 0x03) frame->have |= TPMS_BATTERY_LOW;
    memcpy(frame->raw, b, 9);
    frame->raw_len = 9;
    return true;
}
