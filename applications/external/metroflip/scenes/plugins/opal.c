/*
 * opal.c - Parser for Opal card (Sydney, Australia).
 *
 * Copyright 2023 Michael Farrell <micolous+git@gmail.com>
 *
 * This will only read "standard" MIFARE DESFire-based Opal cards.
 *
 * Reference: https://github.com/metrodroid/metrodroid/wiki/Opal
 *
 * This program is free software: you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#include "common/card_plugin.h"

#include <nfc/protocols/mf_desfire/mf_desfire.h>

static const MfDesfireApplicationId opal_app_id = {.data = {0x31, 0x45, 0x53}};

static const MfDesfireFileId opal_file_id = 0x07;

static const char* opal_modes[5] =
    {"Rail / Metro", "Ferry / Light Rail", "Bus", "Unknown mode", "Manly Ferry"};

// Strings kept <= 31 chars (METROFLIP_CARD_VIEW_VALUE_LEN - 1).
static const char* opal_usages[14] = {
    "New / Unused",
    "Tap on: new journey",
    "Tap on: transfer same mode",
    "Tap on: transfer other mode",
    NULL,
    NULL,
    NULL,
    "Tap off: distance fare",
    "Tap off: flat fare",
    "Auto tap off: failed to tap off",
    "Tap off: trip without start",
    "Tap off: reversal",
    "Tap on: rejected",
    "Unknown usage",
};

// Opal file 0x7 structure. Assumes a little-endian CPU.
typedef struct FURI_PACKED {
    uint32_t serial         : 32;
    uint8_t check_digit     : 4;
    bool blocked            : 1;
    uint16_t txn_number     : 16;
    int32_t balance         : 21;
    uint16_t days           : 15;
    uint16_t minutes        : 11;
    uint8_t mode            : 3;
    uint16_t usage          : 4;
    bool auto_topup         : 1;
    uint8_t weekly_journeys : 4;
    uint16_t checksum       : 16;
} OpalFile;

static_assert(sizeof(OpalFile) == 16, "OpalFile");

static void opal_days_minutes_to_datetime(uint16_t days, uint16_t minutes, DateTime* out) {
    out->year = 1980;
    out->month = 1;
    out->weekday = ((days + 1) % 7) + 1;
    out->hour = minutes / 60;
    out->minute = minutes % 60;
    out->second = 0;

    for(;;) {
        const uint16_t num_days_in_year = datetime_get_days_per_year(out->year);
        if(days < num_days_in_year) break;
        days -= num_days_in_year;
        out->year++;
    }
    days++;
    for(;;) {
        const bool is_leap = datetime_is_leap_year(out->year);
        const uint8_t num_days_in_month = datetime_get_days_per_month(is_leap, out->month);
        if(days <= num_days_in_month) break;
        days -= num_days_in_month;
        out->month++;
    }
    out->day = days;
}

static bool opal_show(View* view, const NfcDeviceData* device_data) {
    const MfDesfireData* data = device_data;
    const MfDesfireApplication* mf_app = mf_desfire_get_application(data, &opal_app_id);
    if(mf_app == NULL) return false;

    const MfDesfireFileSettings* file_settings =
        mf_desfire_get_file_settings(mf_app, &opal_file_id);
    if(file_settings == NULL || file_settings->type != MfDesfireFileTypeStandard ||
       file_settings->data.size != sizeof(OpalFile))
        return false;

    const MfDesfireFileData* file_data = mf_desfire_get_file_data(mf_app, &opal_file_id);
    // The data is missing when the card does not let anyone read the file
    if(file_data == NULL || simple_array_get_count(file_data->data) < sizeof(OpalFile))
        return false;

    const OpalFile* opal = simple_array_cget_data(file_data->data);

    if(opal->check_digit > 9) return false;

    char val[METROFLIP_CARD_VIEW_VALUE_LEN];

    /* ── Page: Card Info ── */
    uint8_t p = metroflip_card_view_add_page(view, "Card Info");

    const uint8_t s2 = opal->serial / 10000000;
    const uint16_t s3 = (opal->serial / 1000) % 10000;
    const uint16_t s4 = opal->serial % 1000;
    snprintf(val, sizeof(val), "3085 22%02u %04u %03u%u", s2, s3, s4, opal->check_digit);
    metroflip_card_view_add_field(view, p, "Serial", val, false);

    const bool neg = (opal->balance < 0);
    const int32_t abs_bal = neg ? labs(opal->balance) : opal->balance;
    snprintf(
        val,
        sizeof(val),
        "%s$%ld.%02u",
        neg ? "-" : "",
        (long)(abs_bal / 100),
        (unsigned)(abs_bal % 100));
    metroflip_card_view_add_field(view, p, "Balance", val, true);

    metroflip_card_view_add_field(view, p, "Status", opal->blocked ? "Blocked" : "Active", false);

    metroflip_card_view_add_field(
        view, p, "Auto Top-up", opal->auto_topup ? "Enabled" : "Disabled", false);

    /* ── Page: Last Activity ── */
    p = metroflip_card_view_add_page(view, "Last Activity");

    const bool is_manly = (opal->usage >= 4) && (opal->usage <= 6);
    const uint8_t mode = is_manly ? 4 : opal->mode;
    const uint8_t usage = is_manly ? opal->usage - 3 : opal->usage;

    // A new card has been nowhere yet
    const bool is_new = opal->days == 0;
    if(!is_new) {
        metroflip_card_view_add_field(view, p, "Mode", opal_modes[mode > 4 ? 3 : mode], false);
    }

    const char* usage_str = opal_usages[usage > 12 ? 13 : usage];
    if(usage_str) {
        metroflip_card_view_add_field(view, p, "Action", usage_str, false);
    }

    if(!is_new) {
        DateTime ts;
        opal_days_minutes_to_datetime(opal->days, opal->minutes, &ts);
        FuriString* ds = furi_string_alloc();
        locale_format_date(ds, &ts, locale_get_date_format(), "-");
        FuriString* ts_str = furi_string_alloc();
        locale_format_time(ts_str, &ts, locale_get_time_format(), false);
        snprintf(
            val, sizeof(val), "%s %s", furi_string_get_cstr(ds), furi_string_get_cstr(ts_str));
        furi_string_free(ds);
        furi_string_free(ts_str);
        metroflip_card_view_add_field(view, p, "When", val, false);
    }

    snprintf(val, sizeof(val), "%u", opal->weekly_journeys);
    metroflip_card_view_add_field(view, p, "Wk Trips", val, false);

    snprintf(val, sizeof(val), "%u", opal->txn_number);
    metroflip_card_view_add_field(view, p, "Txn Number", val, false);

    return true;
}

const CardPlugin card_plugin = {
    .title = "Opal",
    .protocol = NfcProtocolMfDesfire,
    .show = opal_show,
};
