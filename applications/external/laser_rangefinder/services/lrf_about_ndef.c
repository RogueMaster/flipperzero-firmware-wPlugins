#include "lrf_about_ndef.h"

#include <nfc/protocols/iso14443_3a/iso14443_3a.h>
#include <notification/notification_messages.h>
#include <string.h>

#include "../lrf_config.h"

void lrf_about_ndef_init(LrfAboutNdef* ndef) {
    ndef->nfc = nfc_alloc();
    ndef->listener = NULL;
    ndef->data = NULL;
}

void lrf_about_ndef_deinit(LrfAboutNdef* ndef) {
    if(ndef->nfc) {
        nfc_free(ndef->nfc);
        ndef->nfc = NULL;
    }
}

bool lrf_about_ndef_start(LrfAboutNdef* ndef, NotificationApp* notification) {
    if(ndef->listener) return true;
    if(!ndef->nfc) return false;
    static const uint8_t uid[7] = {0x04, 0xA1, 0xB2, 0xC3, 0xD4, 0xE5, 0xF6};
    static const uint8_t atqa[2] = {0x44, 0x00};
    static const uint8_t cc[4] = {0xE1, 0x10, 0x12, 0x00};
    static const char url[] = LRF_ABOUT_URL;
    enum {
        NdefRecordLen = sizeof(url) - 1 + 5
    };

    ndef->data = mf_ultralight_alloc();
    if(!ndef->data) return false;
    MfUltralightData* data = ndef->data;

    memset(data->page, 0, sizeof(data->page));
    memset(data->counter, 0, sizeof(data->counter));
    memset(data->tearing_flag, MF_ULTRALIGHT_TEARING_FLAG_DEFAULT, sizeof(data->tearing_flag));
    memset(&data->signature, 0, sizeof(data->signature));
    data->type = MfUltralightTypeNTAG213;
    data->version = (MfUltralightVersion){0x00, 0x04, 0x04, 0x02, 0x01, 0x00, 0x0F, 0x03};
    data->pages_total = mf_ultralight_get_pages_total(data->type);
    data->pages_read = data->pages_total;
    data->auth_attempts = 0;
    if(!mf_ultralight_set_uid(data, uid, sizeof(uid))) {
        lrf_about_ndef_stop(ndef, notification);
        return false;
    }
    Iso14443_3aData* iso = mf_ultralight_get_base_data(data);
    iso14443_3a_set_atqa(iso, atqa);
    iso14443_3a_set_sak(iso, 0x00);
    data->page[2].data[1] = 0x48;
    memcpy(data->page[3].data, cc, sizeof(cc));
    data->page[mf_ultralight_get_config_page_num(data->type)].data[3] = 0xFF;

    uint8_t tlv[2 + NdefRecordLen + 1] = {
        0x03, NdefRecordLen, 0xD1, 0x01, sizeof(url), 0x55, 0x04};
    /* URI prefix 0x04 is "https://"; the remaining bytes hold the host. */
    memcpy(tlv + 7, url, sizeof(url) - 1);
    tlv[2 + NdefRecordLen] = 0xFE;
    for(size_t i = 0; i < sizeof(tlv); ++i)
        data->page[4 + i / MF_ULTRALIGHT_PAGE_SIZE].data[i % MF_ULTRALIGHT_PAGE_SIZE] = tlv[i];

    ndef->listener = nfc_listener_alloc(ndef->nfc, NfcProtocolMfUltralight, data);
    if(!ndef->listener) {
        lrf_about_ndef_stop(ndef, notification);
        return false;
    }
    nfc_listener_start(ndef->listener, NULL, NULL);
    notification_message(notification, &sequence_blink_start_magenta);
    return true;
}

void lrf_about_ndef_stop(LrfAboutNdef* ndef, NotificationApp* notification) {
    if(ndef->listener) {
        nfc_listener_stop(ndef->listener);
        nfc_listener_free(ndef->listener);
        ndef->listener = NULL;
    }
    if(ndef->data) {
        mf_ultralight_free(ndef->data);
        ndef->data = NULL;
    }
    notification_message(notification, &sequence_blink_stop);
}
