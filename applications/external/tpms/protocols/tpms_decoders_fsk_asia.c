#include "tpms_proto.h"
#include "tpms_bits.h"

#include <string.h>

static bool
    tpms_toyota_try(const uint8_t* bits, uint16_t start, uint16_t nbits, TpmsFrame* frame) {
    uint8_t b[9] = {0};
    uint16_t decoded = 0;
    const uint16_t consumed = tpms_diff_manchester_decode(bits, start, nbits, b, 72, &decoded);
    if(consumed - start < 144 || decoded < 72) return false;
    if(tpms_crc8(b, 8, 0x07, 0x80) != b[8]) return false;

    const uint8_t pressure1 = (uint8_t)(((b[4] & 0x7F) << 1) | (b[5] >> 7));
    const uint8_t pressure2 = (uint8_t)(b[7] ^ 0xFF);
    if(pressure1 != pressure2) return false;

    const uint8_t temp_raw = (uint8_t)(((b[5] & 0x7F) << 1) | (b[6] >> 7));
    const int32_t psi_x100 = (int32_t)pressure1 * 25 - 700;

    frame->id = ((uint32_t)b[0] << 24) | ((uint32_t)b[1] << 16) | ((uint32_t)b[2] << 8) | b[3];
    frame->bit_count = 72;
    frame->pressure_kpa_x100 = tpms_kpa_from_psi_x100(psi_x100);
    frame->temperature_c = (int16_t)temp_raw - 40;
    frame->flags = (b[4] & 0x80) | (b[6] & 0x7F);
    frame->have = TPMS_HAS_PRESSURE | TPMS_HAS_TEMP | TPMS_HAS_FLAGS;
    memcpy(frame->raw, b, 9);
    frame->raw_len = 9;
    return true;
}

bool tpms_decode_toyota(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame) {
    if(tpms_toyota_try(bits, 0, nbits, frame)) return true;
    /* Handle 5-chip high sync pulse (0011111) where bits[0] is the extra 1 chip. */
    if(nbits > 144 && tpms_bit_at(bits, 0) == 1) {
        return tpms_toyota_try(bits, 1, nbits, frame);
    }
    return false;
}

bool tpms_decode_pmv107j(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame) {
    uint8_t packet[9] = {0};
    uint16_t decoded = 0;
    tpms_diff_manchester_decode(bits, 0, nbits, packet, 67, &decoded);
    if(decoded < 66) return false;

    /* Realign 66 payload bits with 6 leading zero filler bits (matching rtl_433). */
    uint8_t b[9] = {0};
    b[0] = packet[0] >> 6;
    tpms_bits_extract(packet, 2, 64, &b[1]);

    if(tpms_crc8(b, 8, 0x13, 0x00) != b[8]) return false;
    if(b[5] != (uint8_t)(b[6] ^ 0xFF)) return false;

    const uint32_t id = ((uint32_t)b[0] << 26) | ((uint32_t)b[1] << 18) | ((uint32_t)b[2] << 10) |
                        ((uint32_t)b[3] << 2) | (b[4] >> 6);
    frame->id = id;
    frame->bit_count = 66;
    frame->pressure_kpa_x100 = ((int32_t)b[5] - 40) * 248;
    frame->temperature_c = (int16_t)b[7] - 40;
    frame->flags = b[4] & 0x3F;
    frame->have = TPMS_HAS_PRESSURE | TPMS_HAS_TEMP | TPMS_HAS_BATTERY | TPMS_HAS_FLAGS;
    if(b[4] & 0x20) frame->have |= TPMS_BATTERY_LOW;
    memcpy(frame->raw, b, 9);
    frame->raw_len = 9;
    return true;
}

static uint8_t tpms_nissan_checksum(const uint8_t* b) {
    uint8_t chk = 0;
    for(uint8_t i = 0; i < 4; i++) {
        chk += (uint8_t)(b[i] >> 7);
        chk += (uint8_t)(b[i] >> 5);
        chk += (uint8_t)(b[i] >> 3);
        chk += (uint8_t)(b[i] >> 1);
        chk += (uint8_t)(b[i] << 1);
    }
    chk += (uint8_t)(b[4] >> 7);
    chk += (uint8_t)(b[4] >> 5);
    chk += (uint8_t)(b[4] >> 3);
    return (uint8_t)(~chk & 0x03);
}

bool tpms_decode_nissan(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame) {
    uint8_t b[5] = {0};
    if(tpms_manchester_decode(bits, 0, nbits, b, 37) < 37) return false;
    tpms_bits_invert_partial(b, 37);

    if(tpms_nissan_checksum(b) != 0) return false;

    const uint8_t mode = b[0] >> 5;
    const uint32_t id = ((uint32_t)(b[0] & 0x1F) << 19) | ((uint32_t)b[1] << 11) |
                        ((uint32_t)b[2] << 3) | (b[3] >> 5);
    const uint8_t pressure_raw = (uint8_t)(((b[3] & 0x1F) << 3) | (b[4] >> 5));
    const int32_t psi_x100 = (int32_t)pressure_raw * 25 - 300;

    frame->id = id;
    frame->bit_count = 37;
    frame->pressure_kpa_x100 = tpms_kpa_from_psi_x100(psi_x100);
    frame->flags = mode;
    frame->have = TPMS_HAS_PRESSURE | TPMS_HAS_FLAGS;
    memcpy(frame->raw, b, 5);
    frame->raw_len = 5;
    return true;
}

bool tpms_decode_hyundai_vdo(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame) {
    uint8_t b[10] = {0};
    if(tpms_manchester_decode(bits, 0, nbits, b, 80) < 80) return false;
    if(tpms_crc8(b, 9, 0x07, 0xAA) != b[9]) return false;

    frame->id = ((uint32_t)b[1] << 24) | ((uint32_t)b[2] << 16) | ((uint32_t)b[3] << 8) | b[4];
    frame->bit_count = 80;
    frame->pressure_kpa_x100 = ((int32_t)b[6] * 1375 + 5) / 10;
    frame->temperature_c = (int16_t)b[7] - 50;
    frame->flags = b[5] >> 4;
    frame->have = TPMS_HAS_PRESSURE | TPMS_HAS_TEMP | TPMS_HAS_FLAGS;
    memcpy(frame->raw, b, 10);
    frame->raw_len = 10;
    return true;
}

bool tpms_decode_elantra2012(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame) {
    uint8_t b[8] = {0};
    if(tpms_manchester_decode(bits, 0, nbits, b, 64) < 64) return false;
    if(tpms_crc8(b, 8, 0x07, 0x00) != 0) return false;

    frame->id = ((uint32_t)b[2] << 24) | ((uint32_t)b[3] << 16) | ((uint32_t)b[4] << 8) | b[5];
    frame->bit_count = 64;
    frame->pressure_kpa_x100 = ((int32_t)b[0] + 60) * 100;
    frame->temperature_c = (int16_t)b[1] - 50;
    frame->flags = b[6];
    frame->have = TPMS_HAS_PRESSURE | TPMS_HAS_TEMP | TPMS_HAS_BATTERY | TPMS_HAS_FLAGS;
    if(b[6] & 0x02) frame->have |= TPMS_BATTERY_LOW;
    memcpy(frame->raw, b, 8);
    frame->raw_len = 8;
    return true;
}

bool tpms_decode_honda(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame) {
    uint8_t b[8] = {0};
    if(tpms_manchester_decode(bits, 0, nbits, b, 64) < 64) return false;
    if(tpms_crc8(b, 7, 0x07, 0x00) != b[7]) return false;

    /* Reject Elantra 2012 overlap per rtl_433. */
    if(b[0] > 0 && b[0] < 50) return false;

    frame->id = ((uint32_t)b[2] << 24) | ((uint32_t)b[3] << 16) | ((uint32_t)b[4] << 8) | b[5];
    frame->bit_count = 64;
    frame->pressure_kpa_x100 = tpms_kpa_from_psi_x100((int32_t)b[0] * 20);
    frame->temperature_c = (int16_t)b[1] - 50;
    frame->flags = b[6];
    frame->have = TPMS_HAS_PRESSURE | TPMS_HAS_TEMP | TPMS_HAS_FLAGS;
    memcpy(frame->raw, b, 8);
    frame->raw_len = 8;
    return true;
}

bool tpms_decode_kia(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame) {
    uint8_t b[9] = {0};
    if(tpms_manchester_decode(bits, 0, nbits, b, 69) < 69) return false;

    b[8] &= 0xF8;
    if(tpms_crc8(b, 8, 0x07, 0x76) != b[8]) return false;

    const uint8_t pressure_raw = (uint8_t)((b[0] << 4) | (b[1] >> 4));
    const uint8_t temp_raw = (uint8_t)((b[1] << 4) | (b[2] >> 4));
    const uint32_t id = ((uint32_t)b[2] << 28) | ((uint32_t)b[3] << 20) | ((uint32_t)b[4] << 12) |
                        ((uint32_t)b[5] << 4) | (b[6] >> 4);

    frame->id = id;
    frame->bit_count = 69;
    frame->pressure_kpa_x100 = tpms_kpa_from_psi_x100((int32_t)pressure_raw * 20);
    frame->temperature_c = (int16_t)temp_raw - 50;
    frame->flags = b[0] >> 4;
    frame->have = TPMS_HAS_PRESSURE | TPMS_HAS_TEMP | TPMS_HAS_FLAGS;
    memcpy(frame->raw, b, 9);
    frame->raw_len = 9;
    return true;
}

bool tpms_decode_jansite_solar(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame) {
    uint8_t b[9] = {0};
    if(tpms_manchester_decode(bits, 0, nbits, b, 72) < 72) return false;
    tpms_bits_invert(b, 9);

    const uint16_t crc = (uint16_t)(((uint16_t)b[7] << 8) | b[8]);
    if(tpms_crc16(b, 7, 0x8005, 0x0000) != crc) return false;

    frame->id = ((uint32_t)b[0] << 16) | ((uint32_t)b[1] << 8) | b[2];
    frame->bit_count = 72;
    frame->pressure_kpa_x100 = (int32_t)b[5] * 160;
    frame->temperature_c = (int16_t)b[4] - 55;
    frame->flags = b[3];
    frame->have = TPMS_HAS_PRESSURE | TPMS_HAS_TEMP | TPMS_HAS_FLAGS;
    memcpy(frame->raw, b, 9);
    frame->raw_len = 9;
    return true;
}

bool tpms_decode_jansite_ty588(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame) {
    uint8_t b[8] = {0};
    if(tpms_manchester_decode(bits, 0, nbits, b, 64) < 64) return false;
    if(b[7] != b[0]) return false;
    if(((b[3] + b[4]) & 0xFF) != 0x30) return false;
    if((b[0] & 0x0F) != (b[1] & 0x0F)) return false;

    const int16_t temp = (int16_t)((b[2] + b[5]) & 0xFF) - 139;
    const int32_t p_raw = (int32_t)((b[5] + b[6]) & 0xFF) - 90;
    if(temp < -40 || temp > 120 || p_raw < 0) return false;

    frame->id = ((uint32_t)b[0] << 16) | ((uint32_t)b[1] << 8) | b[3];
    frame->bit_count = 64;
    frame->pressure_kpa_x100 = p_raw * 250;
    frame->temperature_c = temp;
    frame->have = TPMS_HAS_PRESSURE | TPMS_HAS_TEMP;
    memcpy(frame->raw, b, 8);
    frame->raw_len = 8;
    return true;
}

bool tpms_decode_sefis_m3(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame) {
    uint8_t b[9] = {0};
    if(tpms_manchester_decode(bits, 0, nbits, b, 72) < 72) return false;
    tpms_bits_invert(b, 9);

    const uint16_t crc = (uint16_t)(((uint16_t)b[7] << 8) | b[8]);
    if(tpms_crc16(b, 7, 0x1021, 0x0000) != crc) return false;

    static const int8_t page_map[16] = {
        -1,
        -1,
        3,
        -1,
        1,
        2,
        -1,
        0,
        -1,
        -1,
        -1,
        -1,
        -1,
        -1,
        -1,
        -1,
    };
    const int8_t page = page_map[b[0] & 0x0F];
    if(page < 0) return false;

    const uint16_t code = (uint16_t)(((uint16_t)page << 12) | ((uint16_t)b[3] << 4) | (b[4] >> 4));
    int32_t kpa_x100 = 0;
    if(code > 0x0E00) {
        kpa_x100 = ((int32_t)(code - 0x0E00) * 1000 + 512) / 1024;
    }

    frame->id = ((uint32_t)b[0] << 16) | ((uint32_t)b[1] << 8) | b[2];
    frame->bit_count = 72;
    frame->pressure_kpa_x100 = kpa_x100;
    frame->temperature_c = (int16_t)(14 + ((b[2] + b[5]) & 0x0F));
    frame->flags = (uint16_t)page;
    frame->have = TPMS_HAS_PRESSURE | TPMS_HAS_TEMP | TPMS_HAS_FLAGS;
    memcpy(frame->raw, b, 9);
    frame->raw_len = 9;
    return true;
}

bool tpms_decode_steelmate(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame) {
    if(nbits < 48) return false;

    uint8_t b[6];
    for(uint8_t i = 0; i < 6; i++) {
        b[i] = tpms_reverse8((uint8_t)~bits[i]);
    }

    const uint8_t sum = (uint8_t)((0x01 + tpms_add_bytes(b, 5)) & 0xFF);
    if(sum != b[5]) return false;

    frame->id = ((uint32_t)b[0] << 8) | b[1];
    frame->bit_count = 48;
    frame->pressure_kpa_x100 = ((int32_t)b[2] * 625 + 1) / 2;
    frame->temperature_c = (int16_t)b[3] - 50;
    frame->flags = b[4];
    frame->have = TPMS_HAS_PRESSURE | TPMS_HAS_TEMP | TPMS_HAS_FLAGS;

    /* b[4] == 0xFE/0xFF are leak alarms; otherwise battery mV = 3900 - b[4]*10. */
    if(b[4] < 0xFE) {
        frame->have |= TPMS_HAS_BATTERY;
        const int32_t batt_mv = 3900 - (int32_t)b[4] * 10;
        if(batt_mv < 2300) frame->have |= TPMS_BATTERY_LOW;
    }

    memcpy(frame->raw, b, 6);
    frame->raw_len = 6;
    return true;
}

bool tpms_decode_trw(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame) {
    if(nbits < 80) return false;
    const uint8_t* b = bits;
    if(tpms_crc8(b, 10, 0x07, 0x00) != 0) return false;

    frame->id = ((uint32_t)b[1] << 24) | ((uint32_t)b[2] << 16) | ((uint32_t)b[3] << 8) | b[4];
    frame->bit_count = 80;
    frame->pressure_kpa_x100 = tpms_kpa_from_psi_x100((int32_t)b[6] * 40);
    frame->temperature_c = (int16_t)b[7] - 50;
    frame->flags = b[5] >> 4;
    frame->have = TPMS_HAS_PRESSURE | TPMS_HAS_TEMP | TPMS_HAS_FLAGS;
    if(b[8] != 0x0E) frame->have |= TPMS_MOVING;
    memcpy(frame->raw, b, 10);
    frame->raw_len = 10;
    return true;
}
