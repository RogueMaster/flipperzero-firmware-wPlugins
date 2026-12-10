#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Second-generation WiiM Remote 2 BLE advertising identity */
#define WIIM_BLE_ADV_NAME     "WiiM Remote 2"
#define WIIM_BLE_ADV_NAME_LEN (13U)
/* Decimal-safe version string "9999" ({0x99, 0x99}) preventing spurious BLE OTA prompts
 * and parsing cleanly across companion apps and integrations. */
#define WIIM_BLE_FW_REV_STR   "9999"
#define WIIM_BLE_OAD_VER_LO   (0x99U)
#define WIIM_BLE_OAD_VER_HI   (0x99U)

/* Manufacturer Specific Data (AD Type 0xFF): ASCII "LP" (0x4C50) */
#define WIIM_BLE_MFG_DATA_BYTE0 (0x4CU)
#define WIIM_BLE_MFG_DATA_BYTE1 (0x50U)
#define WIIM_BLE_MFG_DATA_LEN   (2U)

/* OAD f000ffc1 & vendor 0xFCC0/0xFCC1/0xFCC2 framing constants */
#define WIIM_OAD_FFC1_MAX_LEN    (16U)
#define WIIM_VENDOR_FCC1_MAX_LEN (16U)
#define WIIM_VENDOR_FCC2_MAX_LEN (16U)

#define WIIM_BLE_VENDOR_FRAME_SOF        (0x5AU)
#define WIIM_BLE_VENDOR_FRAME_EOF        (0xA5U)
#define WIIM_BLE_VENDOR_POWER_FRAME_LEN  (5U)
#define WIIM_BLE_VENDOR_DCLICK_FRAME_LEN (4U)
#define WIIM_BLE_VENDOR_STARTPAIR_LEN    (9U)
#define WIIM_BLE_VENDOR_REPAIR_CMD_LEN   (6U)
#define WIIM_BLE_VENDOR_REPAIR_ACK_LEN   (4U)
#define WIIM_BLE_VENDOR_RESET_CMD_LEN    (5U)
#define WIIM_BLE_OAD_VER_FRAME_LEN       (2U)

/* Three-state USB-C charging status byte reported in 0xFCC1 power frames */
#define WIIM_BLE_POWER_STATUS_UNPLUGGED (0x00U)
#define WIIM_BLE_POWER_STATUS_CHARGING  (0x01U)
#define WIIM_BLE_POWER_STATUS_FULL      (0x11U)

typedef enum {
    WiimVendorCmdUnknown = 0,
    WiimVendorCmdPowerQuery, /* 6 B "Rercku" */
    WiimVendorCmdDoubleClickQuery, /* 6 B {0x52,0x65,0x77,0x00,0x00,0x77} */
    WiimVendorCmdRepair, /* 6 B "Repair" */
    WiimVendorCmdReset, /* 5 B "Reset"  */
} WiimVendorCmdKind;

typedef enum {
    WiimOadWriteIgnore = 0,
    WiimOadWriteVersionProbe, /* 1 B {0x00} */
    WiimOadWriteImageHeader, /* >= 16 B OAD Image Identify header */
} WiimOadWriteKind;

typedef enum {
    WiimCccdWriteIgnore = 0,
    WiimCccdWriteDisable, /* len >= 1, (data[0] & 0x01) == 0 */
    WiimCccdWriteEnable, /* len >= 1, (data[0] & 0x01) != 0 */
} WiimCccdWriteKind;

size_t wiim_proto_encode_vendor_power(
    uint8_t* out,
    size_t out_cap,
    uint8_t battery_pct,
    uint8_t power_status,
    uint8_t battery_adc);

size_t wiim_proto_encode_vendor_double_click(uint8_t* out, size_t out_cap, bool disabled);
size_t wiim_proto_encode_vendor_startpair(uint8_t* out, size_t out_cap);
size_t wiim_proto_encode_vendor_repair_ack(uint8_t* out, size_t out_cap);
size_t wiim_proto_encode_oad_version(uint8_t* out, size_t out_cap);

WiimVendorCmdKind wiim_proto_classify_vendor_cmd(const uint8_t* data, size_t len);
WiimOadWriteKind wiim_proto_classify_oad_write(const uint8_t* data, size_t len);
WiimCccdWriteKind wiim_proto_classify_cccd_write(const uint8_t* data, size_t len);

/* Single-precision 20 mV/LSB scaling (50 LSB/V: <=0/NaN -> 0, 3.70 V -> 185, 4.20 V -> 210, >=5.10 V -> 255) */
uint8_t wiim_proto_battery_adc_from_volts(float voltage_v);

bool wiim_proto_should_push_telemetry(
    bool prev_valid,
    uint8_t prev_pct,
    uint8_t prev_power_status,
    uint8_t cur_pct,
    uint8_t cur_power_status);

#ifdef __cplusplus
}
#endif
