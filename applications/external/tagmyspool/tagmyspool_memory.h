/** Plain memory tags made of 4-byte units: NTAG / MIFARE Ultralight pages and ISO 15693 blocks. */
#pragma once

#include <nfc/nfc.h>

#define TMS_UNIT_SIZE       4
#define TMS_UNITS_MAX       4
#define TMS_ISO15693_UID    8
#define TMS_ISO15693_RX_MAX 16

/** Each call powers the tag up, does all of its work, and powers the tag down again. */

/** Always reads TMS_UNITS_MAX pages, which is what the READ command returns. */
bool tms_ultralight_read(Nfc* nfc, uint8_t page, uint8_t* data);

bool tms_ultralight_write(Nfc* nfc, uint8_t page, size_t count, const uint8_t* data);

bool tms_iso15693_inventory(Nfc* nfc, uint8_t uid[TMS_ISO15693_UID]);

bool tms_iso15693_read(Nfc* nfc, uint8_t block, size_t count, uint8_t* data);

bool tms_iso15693_write(Nfc* nfc, uint8_t block, size_t count, const uint8_t* data);

/**
 * Send any other ISO 15693 command.
 * @param request flags, command code and parameters, without CRC
 * @param response at least TMS_ISO15693_RX_MAX bytes; starts with the response flags
 * @return response length, or 0 if the tag refused or did not answer
 */
size_t
    tms_iso15693_command(Nfc* nfc, const uint8_t* request, size_t request_len, uint8_t* response);
