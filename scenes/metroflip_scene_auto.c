#include "../metroflip_i.h"
#include <dolphin/dolphin.h>
#include <furi.h>
#include <bit_lib.h>
#include <lib/nfc/protocols/nfc_protocol.h>
#include <nfc/protocols/mf_classic/mf_classic_poller_sync.h>
#include <nfc/protocols/mf_classic/mf_classic.h>
#include <nfc/protocols/mf_classic/mf_classic_poller.h>
#include "ultralight.h"
#include "keys.h"
#include "desfire.h"
#include <nfc/protocols/mf_desfire/mf_desfire_poller.h>
#include <nfc/protocols/felica/felica_poller.h>
#include <lib/nfc/protocols/mf_desfire/mf_desfire.h>
#include <lib/nfc/protocols/iso14443_4a/iso14443_4a.h>
#include <lib/nfc/protocols/iso14443_4a/iso14443_4a_poller.h>
#include "../api/metroflip/metroflip_api.h"

/* Icon declarations (compiled from images/, not in API table) */
extern const Icon I_DolphinScan1_97x61;
extern const Icon I_DolphinScan2_97x61;
extern const Icon I_DolphinScan3_97x61;

#define TAG "Metroflip:Scene:Auto"

/* ── Scan animation ── */

typedef struct {
    uint8_t frame;
    const char* status;
} ScanAnimModel;

/* Dolphin frames: no waves -> 1 wave -> 2 waves -> all 3 waves (original) */
static const Icon* dolphin_scan_frames[] = {
    &I_DolphinScan1_97x61,
    &I_DolphinScan2_97x61,
    &I_DolphinScan3_97x61,
    &I_RFIDDolphinReceive_97x61,
};

static void scan_anim_draw(Canvas* canvas, void* model) {
    if(!model) return;
    ScanAnimModel* m = (ScanAnimModel*)model;

    canvas_set_bitmap_mode(canvas, true);
    canvas_set_color(canvas, ColorBlack);

    /* Draw dolphin with progressive waves */
    canvas_draw_icon(canvas, 0, 3, dolphin_scan_frames[m->frame % 4]);

    /* Status text with animated dots */
    canvas_set_font(canvas, FontPrimary);
    const char* dots[] = {"", ".", "..", "..."};
    char text[32];
    snprintf(text, sizeof(text), "%s%s", m->status ? m->status : "Scanning", dots[m->frame % 4]);
    canvas_draw_str(canvas, 68, 55, text);
}

static bool scan_anim_input(InputEvent* event, void* context) {
    Metroflip* app = (Metroflip*)context;
    if(event->key == InputKeyBack) {
        if(event->type == InputTypeShort) {
            /* Send as custom event so the scene transition happens
               asynchronously, after this input callback has returned. */
            view_dispatcher_send_custom_event(
                app->view_dispatcher, MetroflipCustomEventViewExit);
        }
        return true; /* consume all back events (press/short/release) */
    }
    return false;
}

static uint32_t scan_anim_previous(void* context) {
    UNUSED(context);
    return VIEW_NONE;
}

/* Some DESFire cards may never be read completely, for example because of a file that is refused. If
 * the card gave the same amount of data again and again, that is all. If it gave nothing at all, it is
 * more likely that it was too far away */
static bool metroflip_scene_auto_is_final(Metroflip* app, const MfDesfireData* data) {
    uint32_t size = desfire_size(data);
    app->same_sizes = size == app->last_size ? app->same_sizes + 1 : 1;
    app->last_size = size;
    return app->same_sizes >= (size ? 4 : 10);
}

static NfcCommand
    metroflip_scene_detect_desfire_poller_callback(NfcGenericEvent event, void* context) {
    furi_assert(event.protocol == NfcProtocolMfDesfire);

    Metroflip* app = context;
    NfcCommand command = NfcCommandContinue;

    /* The firmware starts again after an error, and only a card that was away for a moment answers to
       that. Then the type says "success", and there is the code of the error. A card that was there all
       the time does not answer, as it is still busy with the last command. Then the type says "failed",
       without a code: the card may have refused the last command, or it is not there any more */
    const MfDesfirePollerEvent* mf_desfire_event = event.event_data;
    const MfDesfireError error = mf_desfire_event->type == MfDesfirePollerEventTypeReadFailed ?
                                     MfDesfireErrorProtocol :
                                     mf_desfire_event->data->error;
    const MfDesfireData* card = nfc_poller_get_data(app->poller);
    bool is_lost = error == MfDesfireErrorNotPresent || error == MfDesfireErrorTimeout;
    bool is_complete = desfire_is_complete(card, error);
    if(is_complete || (!is_lost && metroflip_scene_auto_is_final(app, card))) {
        nfc_device_set_data(app->nfc_device, NfcProtocolMfDesfire, card);
        const MfDesfireData* data = nfc_device_get_data(app->nfc_device, NfcProtocolMfDesfire);
        if(!is_complete) desfire_remove_unfinished((MfDesfireData*)data);
        furi_string_reset(app->text_box_store);
        app->card_type = desfire_type(data);

        // For T-Mobilitat Desfire cards, extract card number from ISO14443_4a historical bytes
        if(app->card_type && strstr(app->card_type, "T-mobilitat") != NULL) {
            const Iso14443_4aData* iso_data =
                nfc_device_get_data(app->nfc_device, NfcProtocolIso14443_4a);
            if(iso_data) {
                memset(app->hist_bytes, 0, sizeof(app->hist_bytes));
                app->hist_bytes_count = 0;

                uint32_t hb_count;
                const uint8_t* hb = iso14443_4a_get_historical_bytes(iso_data, &hb_count);
                if(hb && hb_count > 0) {
                    memcpy(app->hist_bytes, hb, MIN(hb_count, sizeof(app->hist_bytes)));
                    app->hist_bytes_count = MIN(hb_count, sizeof(app->hist_bytes));
                    app->card_type = "tmobilitat";
                    app->is_desfire = false;
                }
            }
        }

        view_dispatcher_send_custom_event(app->view_dispatcher, MetroflipCustomEventPollerSuccess);

        command = NfcCommandStop;
    } else {
        /* Look for the card again. This poller could only go on after the card was taken away, it
           does not switch the field off */
        view_dispatcher_send_custom_event(app->view_dispatcher, MetroflipCustomEventCardLost);
        command = NfcCommandStop;
    }

    return command;
}

static NfcCommand
    metroflip_scene_detect_iso14443_4a_poller_callback(NfcGenericEvent event, void* context) {
    furi_assert(event.protocol == NfcProtocolIso14443_4a);

    Metroflip* app = context;
    const Iso14443_4aPollerEvent* iso14443_4a_event = event.event_data;

    if(iso14443_4a_event->type == Iso14443_4aPollerEventTypeReady) {
        nfc_device_set_data(
            app->nfc_device, NfcProtocolIso14443_4a, nfc_poller_get_data(app->poller));

        const Iso14443_4aData* data =
            nfc_device_get_data(app->nfc_device, NfcProtocolIso14443_4a);

        // Clear stale historical bytes
        memset(app->hist_bytes, 0, sizeof(app->hist_bytes));
        app->hist_bytes_count = 0;

        uint32_t hist_bytes_count;
        const uint8_t* hist_bytes = iso14443_4a_get_historical_bytes(data, &hist_bytes_count);
        if(hist_bytes && hist_bytes_count > 0) {
            memcpy(app->hist_bytes, hist_bytes, MIN(hist_bytes_count, sizeof(app->hist_bytes)));
            app->hist_bytes_count = MIN(hist_bytes_count, sizeof(app->hist_bytes));
        }

        // Determine card type from historical bytes
        if(app->hist_bytes_count >= 2 && app->hist_bytes[0] == 0x2A &&
           app->hist_bytes[1] == 0x26) {
            app->card_type = "tmobilitat";
        } else if(
            app->hist_bytes_count >= 2 && app->hist_bytes[0] == 0x04 &&
            app->hist_bytes[1] == 0x09) {
            app->card_type = "tmoney";
        } else {
            app->card_type = "atr";
        }

        view_dispatcher_send_custom_event(app->view_dispatcher, MetroflipCustomEventPollerSuccess);
        return NfcCommandStop;
    }

    /* The card may have heard the greeting, and only its answer was lost. Then it does not listen
       to another one until it was without power */
    return NfcCommandReset;
}

/* Only the cards of Jakarta have one of these purses, for the trains and for the metro. All others
 * are left to the plugin for Japan's cards */
static NfcCommand
    metroflip_scene_detect_felica_poller_callback(NfcGenericEventEx event, void* context) {
    Metroflip* app = context;
    const NfcEvent* nfc_event = event.parent_event_data;
    if(nfc_event->type != NfcEventTypePollerReady) return NfcCommandContinue;

    app->card_type = "suica";
    // The number of the chip has to be in the poller's own data, it is a part of each command
    FelicaData* data = (FelicaData*)nfc_poller_get_data(app->poller);
    const uint8_t block = 0;
    FelicaPollerReadCommandResponse* response;
    for(uint16_t purse = 0x1017; purse; purse = purse == 0x1017 ? 0x10D7 : 0) {
        FelicaError error;
        size_t failures = 0; // some cards may not answer to a service they do not have
        do {
            if(felica_poller_activate(event.poller, data) != FelicaErrorNone) {
                return NfcCommandContinue; // the card was moved
            }
            error = felica_poller_read_blocks(event.poller, 1, &block, purse, &response);
        } while(error != FelicaErrorNone && ++failures < 3);
        if(error == FelicaErrorNone && response->SF1 == 0) app->card_type = "kmt";
    }
    view_dispatcher_send_custom_event(app->view_dispatcher, MetroflipCustomEventPollerSuccess);
    return NfcCommandStop;
}

void metroflip_scene_detect_scan_callback(NfcScannerEvent event, void* context) {
    furi_assert(context);
    Metroflip* app = context;

    if(event.type == NfcScannerEventTypeDetected) {
        view_dispatcher_send_custom_event(app->view_dispatcher, MetroflipCustomEventCardDetected);
        if(event.data.protocols && event.data.protocol_num > 0) {
            nfc_detected_protocols_set(
                app->detected_protocols, event.data.protocols, event.data.protocol_num);
        } else {
            /* Store a real one-element list so the PollerDetect handler can
               read index 0 (the old code passed a casted enum as the pointer
               with count 0, which tripped the idx<num assert downstream). */
            const NfcProtocol invalid_protocol = NfcProtocolInvalid;
            nfc_detected_protocols_set(app->detected_protocols, &invalid_protocol, 1);
        }
        view_dispatcher_send_custom_event(
            app->view_dispatcher, MetroflipCustomEventPollerDetect);
    }
}

static void metroflip_scene_auto_scan(Metroflip* app) {
    app->auto_mode = false;
    app->scanner = nfc_scanner_alloc(app->nfc);
    nfc_scanner_start(app->scanner, metroflip_scene_detect_scan_callback, app);
}

/* Only after it has been stopped */
static void metroflip_scene_auto_free_poller(Metroflip* app) {
    nfc_poller_free(app->poller);
    app->poller = NULL;
    classic_reader_free(app);
}

static void metroflip_scene_auto_show_failure(Metroflip* app) {
    popup_set_header(
        app->popup, "Read failed.\nHold card\nsteady...", 68, 30, AlignLeft, AlignTop);
    /* The text of the animation only shows if we're still on it */
    if(app->scan_anim) {
        with_view_model(
            app->scan_anim, ScanAnimModel * m, { m->status = "Read failed"; }, true);
    }
}

/* The card was moved before it could be read: look for it again */
static void metroflip_scene_auto_scan_again(Metroflip* app) {
    metroflip_scene_auto_show_failure(app);
    metroflip_scene_auto_scan(app);
}

static void metroflip_scene_auto_card_lost(Metroflip* app) {
    nfc_poller_stop(app->poller);
    metroflip_scene_auto_free_poller(app);
    metroflip_scene_auto_scan_again(app);
}

/* A DESFire card may have files that the firmware does not read. Returns true while Metroflip does
 * that. If it never works, the card is shown without them */
static bool metroflip_scene_auto_read_records(Metroflip* app) {
    if(app->protocol != NfcProtocolMfDesfire || app->is_reading_records) return false;
    if(app->records_tries == 3 || !desfire_start_reading_records(app)) return false;
    app->records_tries++;
    app->is_reading_records = true;
    return true;
}

void metroflip_scene_auto_on_enter(void* context) {
    Metroflip* app = context;
    dolphin_deed(DolphinDeedNfcRead);

    /* app->poller may be a stale pointer left over from a previous plugin's
       poller (freed in its on_exit). This scene owns the slot from here on. */
    app->poller = NULL;
    app->is_desfire = false;
    app->mfc_card_type = CARD_TYPE_UNKNOWN;
    app->keys_needed = false;
    app->last_size = 0;
    app->same_sizes = 0;
    app->records_tries = 0;

    /* Configure scan animation view (allocated in metroflip_alloc) */
    view_set_draw_callback(app->scan_anim, scan_anim_draw);
    view_set_input_callback(app->scan_anim, scan_anim_input);
    view_set_previous_callback(app->scan_anim, scan_anim_previous);

    if(!view_get_model(app->scan_anim)) {
        view_allocate_model(app->scan_anim, ViewModelTypeLockFree, sizeof(ScanAnimModel));
    }
    with_view_model(
        app->scan_anim,
        ScanAnimModel * m,
        {
            m->frame = 0;
            m->status = "Scanning";
        },
        false);

    /* Start NFC scanner */
    view_dispatcher_switch_to_view(app->view_dispatcher, MetroflipViewLoading);
    metroflip_scene_auto_scan(app);

    metroflip_app_blink_start(app);
}

bool metroflip_scene_auto_on_event(void* context, SceneManagerEvent event) {
    Metroflip* app = context;
    bool consumed = false;
    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == MetroflipCustomEventTick) {
            /* Animate scan view */
            if(app->scan_anim && view_get_model(app->scan_anim)) {
                with_view_model(
                    app->scan_anim,
                    ScanAnimModel * m,
                    { m->frame = (m->frame + 1) % 4; },
                    true);
            }
            if(app->classic_reader && classic_reader_is_card_gone(app)) {
                metroflip_scene_auto_card_lost(app);
            }
            consumed = true;
        } else if(event.event == MetroflipCustomEventCardDetected) {
            if(app->classic_reader) {
                /* For the first time, or again after it was moved */
                popup_set_header(
                    app->popup,
                    card_type_get_popup_text(app->mfc_card_type),
                    68,
                    30,
                    AlignLeft,
                    AlignTop);
            }
            /* Update scan animation text */
            if(app->scan_anim) {
                with_view_model(
                    app->scan_anim, ScanAnimModel * m, { m->status = "Card found"; }, true);
            }
            consumed = true;
        } else if(event.event == MetroflipCustomEventPollerSuccess && app->poller) {
            nfc_poller_stop(app->poller);
            if(app->classic_reader) {
                classic_reader_finish(app);
                FURI_LOG_I(TAG, "Detected: %s", app->card_type);
            }
            metroflip_scene_auto_free_poller(app);
            if(!metroflip_scene_auto_read_records(app)) {
                /* Stop animation, switch to popup for status */
                Popup* popup = app->popup;
                popup_set_icon(popup, 0, 3, &I_RFIDDolphinReceive_97x61);
                popup_set_header(
                    popup, "Reading\ncomplete!\nParsing...", 68, 30, AlignLeft, AlignTop);
                view_dispatcher_switch_to_view(app->view_dispatcher, MetroflipViewPopup);
                scene_manager_next_scene(app->scene_manager, MetroflipSceneParse);
            }
            consumed = true;
        } else if(event.event == MetroflipCustomEventCardLost && app->poller) {
            metroflip_scene_auto_card_lost(app);
            consumed = true;
        } else if(event.event == MetroflipCustomEventWrongCard) {
            if(app->scan_anim) {
                with_view_model(
                    app->scan_anim, ScanAnimModel * m, { m->status = "Unsupported"; }, true);
            }
            consumed = true;
        } else if(event.event == MetroflipCustomEventPollerFail) {
            /* The detect poller keeps retrying; tell the user to re-seat the card */
            metroflip_scene_auto_show_failure(app);
            consumed = true;
        } else if(event.event == MetroflipCustomEventPollerDetect && app->auto_mode) {
            /* The scanner sends it again and again until it is stopped */
            consumed = true;
        } else if(event.event == MetroflipCustomEventPollerDetect) {
            nfc_scanner_stop(app->scanner);
            nfc_scanner_free(app->scanner);
            app->auto_mode = true;
            /* Stop animation, switch to popup for protocol-specific status */
            Popup* popup = app->popup;
            popup_set_icon(popup, 0, 3, &I_RFIDDolphinReceive_97x61);
            view_dispatcher_switch_to_view(app->view_dispatcher, MetroflipViewPopup);
            NfcProtocol proto =
                nfc_detected_protocols_get_protocol(app->detected_protocols, 0);
            FURI_LOG_I(TAG, "proto: %d", proto);
            if(proto != NfcProtocolMfDesfire && proto < NfcProtocolNum &&
               nfc_protocol_has_parent(proto, NfcProtocolIso14443_4a)) {
                /* The firmware knows more about this chip than Metroflip needs */
                proto = NfcProtocolIso14443_4a;
            }
            app->protocol = proto;
            app->is_desfire = proto == NfcProtocolMfDesfire;
            app->is_reading_records = false;
            if(proto == NfcProtocolMfClassic) {
                popup_set_header(
                    popup, "MIFARE Classic\ndetected.\nReading keys...", 68, 30, AlignLeft, AlignTop);
                app->data_loaded = false;
                if(!classic_reader_start(app)) {
                    metroflip_scene_auto_scan_again(app);
                }
                consumed = true;
            } else if(proto == NfcProtocolIso14443_4b) {
                popup_set_header(
                    popup, "ISO14443-4B\nCalypso card\ndetected!", 68, 30, AlignLeft, AlignTop);
                app->card_type = "calypso";
                app->is_desfire = false;
                scene_manager_next_scene(app->scene_manager, MetroflipSceneParse);
                consumed = true;
            } else if(proto == NfcProtocolFelica) {
                popup_set_header(
                    popup, "FeliCa card\ndetected!\nReading...", 68, 30, AlignLeft, AlignTop);
                app->poller = nfc_poller_alloc(app->nfc, NfcProtocolFelica);
                nfc_poller_start_ex(
                    app->poller, metroflip_scene_detect_felica_poller_callback, app);
                consumed = true;
            } else if(proto == NfcProtocolMfDesfire) {
                popup_set_header(
                    popup, "DESFire card\ndetected!\nReading AIDs...", 68, 30, AlignLeft, AlignTop);
                app->poller = nfc_poller_alloc(app->nfc, NfcProtocolMfDesfire);
                nfc_poller_start(app->poller, metroflip_scene_detect_desfire_poller_callback, app);
                consumed = true;
            } else if(proto == NfcProtocolIso14443_4a) {
                popup_set_header(
                    popup, "ISO14443-4A\ndetected!\nReading ATR...", 68, 30, AlignLeft, AlignTop);
                app->poller = nfc_poller_alloc(app->nfc, NfcProtocolIso14443_4a);
                nfc_poller_start(
                    app->poller,
                    metroflip_scene_detect_iso14443_4a_poller_callback,
                    app);
                consumed = true;
            } else if(proto == NfcProtocolSt25tb) {
                popup_set_header(
                    popup, "ST25TB card\ndetected!", 68, 30, AlignLeft, AlignTop);
                FURI_LOG_I(TAG, "Protocol is ST25TB");
                app->card_type = "intertic";
                scene_manager_next_scene(app->scene_manager, MetroflipSceneParse);
                consumed = true;
            } else if(proto == NfcProtocolMfUltralight) {
                popup_set_header(
                    popup, "MIFARE UL\ndetected!", 68, 30, AlignLeft, AlignTop);
                FURI_LOG_I(TAG, "Protocol is MfUl");
                MfUltralightData* data = mf_ultralight_alloc();
                if(read_ultralight(app->nfc, data)) {
                    nfc_device_set_data(app->nfc_device, NfcProtocolMfUltralight, data);
                    app->card_type = ultralight_type(data);
                    scene_manager_next_scene(app->scene_manager, MetroflipSceneParse);
                } else {
                    metroflip_scene_auto_scan_again(app);
                }
                mf_ultralight_free(data);
                consumed = true;
            } else if(proto == NfcProtocolInvalid) {
                app->card_type = "Unknown Card";
                popup_set_header(
                    popup, "Unknown\nprotocol", 58, 31, AlignLeft, AlignTop);
                scene_manager_next_scene(app->scene_manager, MetroflipSceneParse);
                consumed = true;
            } else {
                app->card_type = "Unknown Card";
                popup_set_header(
                    popup, "Unsupported\nprotocol", 68, 30, AlignLeft, AlignTop);
                scene_manager_next_scene(app->scene_manager, MetroflipSceneParse);
                consumed = true;
            }
        } else if(event.event == MetroflipCustomEventViewExit) {
            scene_manager_search_and_switch_to_previous_scene(
                app->scene_manager, MetroflipSceneStart);
            consumed = true;
        }
    } else if(event.type == SceneManagerEventTypeBack) {
        scene_manager_search_and_switch_to_previous_scene(app->scene_manager, MetroflipSceneStart);
        consumed = true;
    }

    return consumed;
}

void metroflip_scene_auto_on_exit(void* context) {
    Metroflip* app = context;
    if(!app->auto_mode) {
        nfc_scanner_stop(app->scanner);
        nfc_scanner_free(app->scanner);
    }
    app->auto_mode = false;

    /* If the user backed out while the DESFire/ISO14443-4A detect poller was
       still running, stop it here - otherwise it would keep polling (and
       posting events) after this scene is gone. On the success path the
       poller was already freed and NULLed by the PollerSuccess handler. */
    if(app->poller) {
        nfc_poller_stop(app->poller);
        metroflip_scene_auto_free_poller(app);
    }

    popup_reset(app->popup);

    metroflip_app_blink_stop(app);
}
