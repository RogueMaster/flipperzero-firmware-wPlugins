#ifndef WBLP_BLE_H
#define WBLP_BLE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

enum {
    WBLP_CAP_BLE = 2,
    WBLP_BLE_START = 0x30,
    WBLP_BLE_STATUS = 0x31,
    WBLP_BLE_ITEM = 0x32,
    WBLP_BLE_STOP = 0x33,
    WBLP_BLE_STATE = 0x34,
    WBLP_BLE_RECORD = 0x35,
    WBLP_BLE_GATT_START = 0x36,
    WBLP_BLE_GATT_STATUS = 0x37,
    WBLP_BLE_GATT_ITEM = 0x38,
    WBLP_BLE_GATT_STOP = 0x39,
    WBLP_BLE_GATT_STATE = 0x3a,
    WBLP_BLE_GATT_RECORD = 0x3b,
    WBLP_BLE_CHAR_STATUS = 0x3c,
    WBLP_BLE_CHAR_ITEM = 0x3d,
    WBLP_BLE_CHAR_STATE = 0x3e,
    WBLP_BLE_CHAR_RECORD = 0x3f,
    WBLP_EXTRA_BLE_GATT = 0x10,
    WBLP_EXTRA_BLE_CHAR = 0x20,
    WBLP_EXTRA_BLE_READ = 0x80,
    WBLP_BLE_READ_START = 0x66,
    WBLP_BLE_READ_STATUS = 0x67,
    WBLP_BLE_READ_STOP = 0x68,
    WBLP_BLE_READ_RESULT = 0x69,
    WBLP_BLE_READ_MAX = 22,
    WBLP_BLE_READ_HEADER = 2,
    WBLP_BLE_READ_RESULT_MAX = WBLP_BLE_READ_HEADER + WBLP_BLE_READ_MAX,
    WBLP_BLE_CHAR_MAX = 12,
    WBLP_BLE_CHAR_STATE_SIZE = 4,
    WBLP_BLE_CHAR_RECORD_SIZE = 20,
    WBLP_BLE_CHAR_PROPERTIES = 3,
    WBLP_BLE_CHAR_UUID = 4,
    WBLP_BLE_CHAR_READ = 0x02,
    WBLP_BLE_CHAR_WRITE_NR = 0x04,
    WBLP_BLE_CHAR_WRITE = 0x08,
    WBLP_BLE_CHAR_NOTIFY = 0x10,
    WBLP_BLE_CHAR_INDICATE = 0x20,
    WBLP_BLE_GATT_MAX = 24,
    WBLP_BLE_GATT_STATE_SIZE = 3,
    WBLP_BLE_GATT_UUID = 2,
    WBLP_BLE_GATT_PRIMARY = 18,
    WBLP_BLE_GATT_RECORD_SIZE = 19,
    WBLP_BLE_MAX = 24,
    WBLP_BLE_INDEX = 0,
    WBLP_BLE_ADDRESS = 1,
    WBLP_BLE_ADDRESS_TYPE = 7,
    WBLP_BLE_RSSI = 8,
    WBLP_BLE_ADV_LENGTH = 9,
    WBLP_BLE_ADV = 10,
    WBLP_BLE_ADV_MAX = 31,
    WBLP_BLE_RECORD_SIZE = WBLP_BLE_ADV + WBLP_BLE_ADV_MAX
};

typedef struct {
    const uint8_t* name;
    uint8_t name_length;
    bool flags_present, company_present;
    uint8_t flags;
    uint16_t company;
    uint8_t service_bytes;
    const uint8_t* service;
} WblpBleAdvertising;

static inline bool wblp_ble_valid_record(const uint8_t* data, size_t size) {
    return size == WBLP_BLE_RECORD_SIZE && data[WBLP_BLE_INDEX] < WBLP_BLE_MAX &&
           data[WBLP_BLE_ADV_LENGTH] <= WBLP_BLE_ADV_MAX;
}

static inline int wblp_ble_rssi(uint8_t byte) {
    if(byte == 127) return -129; /* Controller marks RSSI unavailable with 127. */
    return byte < 128 ? byte : (int)byte - 256;
}

static inline void
    wblp_ble_rank_with_flags(uint8_t records[][WBLP_BLE_RECORD_SIZE], uint8_t count, bool* flags) {
    for(uint8_t i = 1; i < count; ++i) {
        uint8_t entry[WBLP_BLE_RECORD_SIZE];
        memcpy(entry, records[i], sizeof(entry));
        const bool flag = flags && flags[i];
        const int rssi = wblp_ble_rssi(entry[WBLP_BLE_RSSI]);
        uint8_t pos = i;
        while(pos && wblp_ble_rssi(records[pos - 1][WBLP_BLE_RSSI]) < rssi) {
            memcpy(records[pos], records[pos - 1], sizeof(entry));
            if(flags) flags[pos] = flags[pos - 1];
            --pos;
        }
        memcpy(records[pos], entry, sizeof(entry));
        if(flags) flags[pos] = flag;
    }
    for(uint8_t i = 0; i < count; ++i)
        records[i][WBLP_BLE_INDEX] = i;
}

static inline void wblp_ble_rank(uint8_t records[][WBLP_BLE_RECORD_SIZE], uint8_t count) {
    wblp_ble_rank_with_flags(records, count, NULL);
}

static inline WblpBleAdvertising wblp_ble_parse(const uint8_t* data, size_t size) {
    WblpBleAdvertising result;
    memset(&result, 0, sizeof(result));
    for(size_t pos = 0; pos < size;) {
        const uint8_t field_size = data[pos++];
        if(!field_size || field_size > size - pos) break;
        const uint8_t type = data[pos];
        const uint8_t* value = data + pos + 1;
        const uint8_t length = field_size - 1;
        if(length && (type == 0x09 || (type == 0x08 && !result.name))) {
            result.name = value;
            result.name_length = length;
        } else if(type == 0x01 && length >= 1) {
            result.flags_present = true;
            result.flags = value[0];
        } else if(type == 0xff && length >= 2) {
            result.company_present = true;
            result.company = (uint16_t)(value[0] | ((uint16_t)value[1] << 8));
        } else if(!result.service) {
            const uint8_t width = type == 0x02 || type == 0x03 ? 2 :
                                  type == 0x04 || type == 0x05 ? 4 :
                                  type == 0x06 || type == 0x07 ? 16 :
                                                                 0;
            if(width && length >= width && length % width == 0) {
                result.service = value;
                result.service_bytes = width;
            }
        }
        pos += field_size;
    }
    return result;
}
#endif
