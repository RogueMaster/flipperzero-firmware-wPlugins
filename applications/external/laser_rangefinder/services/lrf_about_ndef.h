#pragma once

#include <nfc/nfc.h>
#include <nfc/nfc_listener.h>
#include <nfc/protocols/mf_ultralight/mf_ultralight.h>
#include <notification/notification.h>

/* Emulates an NTAG213 carrying an https:// URI, mirroring flipper-mtools'
 * About page. LED blinks magenta while the listener runs. */
typedef struct {
    Nfc* nfc;
    NfcListener* listener;
    MfUltralightData* data;
} LrfAboutNdef;

void lrf_about_ndef_init(LrfAboutNdef* ndef);
/* Call stop (safe even when inactive) before deinit. All calls use the app thread. */
void lrf_about_ndef_deinit(LrfAboutNdef* ndef);
bool lrf_about_ndef_start(LrfAboutNdef* ndef, NotificationApp* notification);
void lrf_about_ndef_stop(LrfAboutNdef* ndef, NotificationApp* notification);
