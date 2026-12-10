#include "wiim_protocol_logic.h"

#include <string.h>

_Static_assert(
    (sizeof(WIIM_BLE_ADV_NAME) - 1U) == WIIM_BLE_ADV_NAME_LEN,
    "WIIM_BLE_ADV_NAME_LEN must match WIIM_BLE_ADV_NAME");
_Static_assert(
    (sizeof(WIIM_BLE_FW_REV_STR) - 1U) == 4U,
    "WIIM_BLE_FW_REV_STR must be a 4-character revision string");
_Static_assert(
    WIIM_BLE_VENDOR_POWER_FRAME_LEN <= WIIM_VENDOR_FCC1_MAX_LEN,
    "Power frame must fit within WIIM_VENDOR_FCC1_MAX_LEN");
_Static_assert(
    WIIM_BLE_VENDOR_DCLICK_FRAME_LEN <= WIIM_VENDOR_FCC1_MAX_LEN,
    "Double-click frame must fit within WIIM_VENDOR_FCC1_MAX_LEN");
_Static_assert(
    WIIM_BLE_VENDOR_STARTPAIR_LEN <= WIIM_VENDOR_FCC1_MAX_LEN,
    "Startpair frame must fit within WIIM_VENDOR_FCC1_MAX_LEN");
_Static_assert(
    WIIM_BLE_VENDOR_REPAIR_ACK_LEN <= WIIM_VENDOR_FCC1_MAX_LEN,
    "Repair ack frame must fit within WIIM_VENDOR_FCC1_MAX_LEN");
_Static_assert(
    WIIM_BLE_OAD_VER_FRAME_LEN <= WIIM_OAD_FFC1_MAX_LEN,
    "OAD version frame must fit within WIIM_OAD_FFC1_MAX_LEN");

size_t wiim_proto_encode_vendor_power(
    uint8_t* out,
    size_t out_cap,
    uint8_t battery_pct,
    uint8_t power_status,
    uint8_t battery_adc) {
    if((out == NULL) || (out_cap < WIIM_BLE_VENDOR_POWER_FRAME_LEN)) {
        return 0U;
    }

    if(battery_pct > 100U) {
        battery_pct = 100U;
    }

    out[0] = WIIM_BLE_VENDOR_FRAME_SOF;
    out[1] = battery_pct;
    out[2] = power_status;
    out[3] = battery_adc;
    out[4] = WIIM_BLE_VENDOR_FRAME_EOF;
    return WIIM_BLE_VENDOR_POWER_FRAME_LEN;
}

size_t wiim_proto_encode_vendor_double_click(uint8_t* out, size_t out_cap, bool disabled) {
    if((out == NULL) || (out_cap < WIIM_BLE_VENDOR_DCLICK_FRAME_LEN)) {
        return 0U;
    }

    out[0] = 0x52U;
    out[1] = 0x65U;
    out[2] = 0x77U;
    out[3] = disabled ? 0x01U : 0x00U;
    return WIIM_BLE_VENDOR_DCLICK_FRAME_LEN;
}

size_t wiim_proto_encode_vendor_startpair(uint8_t* out, size_t out_cap) {
    static const uint8_t frame[WIIM_BLE_VENDOR_STARTPAIR_LEN] = {
        0x73U,
        0x74U,
        0x61U,
        0x72U,
        0x74U,
        0x70U,
        0x61U,
        0x69U,
        0x72U,
    };

    if((out == NULL) || (out_cap < sizeof(frame))) {
        return 0U;
    }

    memcpy(out, frame, sizeof(frame));
    return sizeof(frame);
}

size_t wiim_proto_encode_vendor_repair_ack(uint8_t* out, size_t out_cap) {
    static const uint8_t frame[WIIM_BLE_VENDOR_REPAIR_ACK_LEN] = {
        0x52U,
        0x65U,
        0x70U,
        0x01U,
    };

    if((out == NULL) || (out_cap < sizeof(frame))) {
        return 0U;
    }

    memcpy(out, frame, sizeof(frame));
    return sizeof(frame);
}

size_t wiim_proto_encode_oad_version(uint8_t* out, size_t out_cap) {
    if((out == NULL) || (out_cap < WIIM_BLE_OAD_VER_FRAME_LEN)) {
        return 0U;
    }

    out[0] = WIIM_BLE_OAD_VER_LO;
    out[1] = WIIM_BLE_OAD_VER_HI;
    return WIIM_BLE_OAD_VER_FRAME_LEN;
}

WiimVendorCmdKind wiim_proto_classify_vendor_cmd(const uint8_t* data, size_t len) {
    static const uint8_t cmd_power_query[6] = {
        0x52U, 0x65U, 0x72U, 0x63U, 0x6BU, 0x75U, /* "Rercku" */
    };
    static const uint8_t cmd_double_click_query[6] = {
        0x52U,
        0x65U,
        0x77U,
        0x00U,
        0x00U,
        0x77U,
    };
    static const uint8_t cmd_repair[WIIM_BLE_VENDOR_REPAIR_CMD_LEN] = {
        0x52U, 0x65U, 0x70U, 0x61U, 0x69U, 0x72U, /* "Repair" */
    };
    static const uint8_t cmd_reset[WIIM_BLE_VENDOR_RESET_CMD_LEN] = {
        0x52U, 0x65U, 0x73U, 0x65U, 0x74U, /* "Reset" */
    };

    if((data == NULL) || (len == 0U)) {
        return WiimVendorCmdUnknown;
    }

    if((len == sizeof(cmd_power_query)) &&
       (memcmp(data, cmd_power_query, sizeof(cmd_power_query)) == 0)) {
        return WiimVendorCmdPowerQuery;
    }
    if((len == sizeof(cmd_double_click_query)) &&
       (memcmp(data, cmd_double_click_query, sizeof(cmd_double_click_query)) == 0)) {
        return WiimVendorCmdDoubleClickQuery;
    }
    if((len == sizeof(cmd_repair)) && (memcmp(data, cmd_repair, sizeof(cmd_repair)) == 0)) {
        return WiimVendorCmdRepair;
    }
    if((len == sizeof(cmd_reset)) && (memcmp(data, cmd_reset, sizeof(cmd_reset)) == 0)) {
        return WiimVendorCmdReset;
    }

    return WiimVendorCmdUnknown;
}

WiimOadWriteKind wiim_proto_classify_oad_write(const uint8_t* data, size_t len) {
    if((data == NULL) || (len == 0U)) {
        return WiimOadWriteIgnore;
    }

    if((len == 1U) && (data[0] == 0x00U)) {
        return WiimOadWriteVersionProbe;
    }
    if(len >= WIIM_OAD_FFC1_MAX_LEN) {
        return WiimOadWriteImageHeader;
    }

    return WiimOadWriteIgnore;
}

WiimCccdWriteKind wiim_proto_classify_cccd_write(const uint8_t* data, size_t len) {
    if((data == NULL) || (len == 0U)) {
        return WiimCccdWriteIgnore;
    }

    return ((data[0] & 0x01U) != 0U) ? WiimCccdWriteEnable : WiimCccdWriteDisable;
}

uint8_t wiim_proto_battery_adc_from_volts(float voltage_v) {
    if(!(voltage_v > 0.0f)) {
        return 0U;
    }

    const float scaled = (voltage_v * 50.0f) + 0.5f;
    if(!(scaled < 255.0f)) {
        return 255U;
    }

    return (uint8_t)scaled;
}

bool wiim_proto_should_push_telemetry(
    bool prev_valid,
    uint8_t prev_pct,
    uint8_t prev_power_status,
    uint8_t cur_pct,
    uint8_t cur_power_status) {
    return !prev_valid || (cur_pct != prev_pct) || (cur_power_status != prev_power_status);
}
