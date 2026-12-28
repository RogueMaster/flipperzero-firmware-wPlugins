#include "fp_usb_input.h"
#include "../core/fp_memory.h"
#include <furi.h>
#include <furi_hal.h>
#include <furi_hal_usb_cdc.h>
#include <stdatomic.h>
#include <string.h>

enum { InputPort = 1 };
static atomic_bool received;
static atomic_bool disconnected;

static void on_received(void* context) {
    UNUSED(context);
    atomic_store(&received, true);
}

static void on_state(void* context, CdcState state) {
    UNUSED(context);
    if(state == CdcStateDisconnected) atomic_store(&disconnected, true);
}

static CdcCallbacks input_callbacks = {
    .rx_ep_callback = on_received,
    .state_callback = on_state,
};

static bool expired(const FpApp* app) {
    return furi_get_tick() - app->usb_started_at >= furi_ms_to_ticks(FP_IMPORT_TIMEOUT_MS);
}

bool fp_usb_input_start(FpApp* app) {
    if(!fp_backend_is_unlocked(app->backend) ||
       (app->scene != FpSceneMenu &&
        (app->scene != FpSceneAdd || app->add_field != 2 || app->draft.id)))
        return false;
    FpImportMode mode = app->scene == FpSceneMenu ? FpImportRecord : FpImportPassword;
    app->usb_previous = furi_hal_usb_get_config();
    // Do not show the pairing secret on a display mirrored over USB RPC.
    // Do not take over a dual interface used by another application.
    if(app->usb_previous == &usb_cdc_dual || !furi_hal_usb_set_config(NULL, NULL))
        return false;
    if(furi_hal_usb_get_config() != NULL || fp_import_begin(&app->usb_import, mode)) {
        fp_import_clear(&app->usb_import);
        furi_hal_usb_set_config(app->usb_previous, NULL);
        return false;
    }
    atomic_store(&received, false);
    atomic_store(&disconnected, false);
    app->usb_return = app->scene;
    app->usb_started_at = furi_get_tick();
    app->usb_hidden_at = 0;
    app->usb_armed = false;
    app->usb_hidden_drawn = false;
    app->usb_link_active = false;
    app->usb_hello = false;
    app->usb_ready = false;
    app->scene = FpSceneUsbEntry;
    return true;
}

void fp_usb_input_stop(FpApp* app) {
    if(app->usb_link_active) furi_hal_cdc_set_callbacks(InputPort, NULL, NULL);
    fp_import_clear(&app->usb_import);
    if(!furi_hal_usb_set_config(app->usb_previous, NULL)) app->status = FpStatusUnavailable;
    app->usb_started_at = 0;
    app->usb_hidden_at = 0;
    app->usb_armed = false;
    app->usb_hidden_drawn = false;
    app->usb_link_active = false;
    app->usb_hello = false;
    app->usb_ready = false;
    app->scene = app->usb_return;
}

void fp_usb_input_arm(FpApp* app) {
    if(app->scene != FpSceneUsbEntry || app->usb_armed) return;
    if(expired(app) || !fp_backend_is_unlocked(app->backend)) {
        app->status = FpStatusCancelled;
        fp_usb_input_stop(app);
        return;
    }
    fp_secure_zero(app->usb_import.code, sizeof(app->usb_import.code));
    app->usb_armed = true;
}

void fp_usb_input_hidden_drawn(FpApp* app) {
    if(app->scene == FpSceneUsbEntry && app->usb_armed && !app->usb_hidden_drawn) {
        app->usb_hidden_drawn = true;
        app->usb_hidden_at = furi_get_tick();
    }
}

bool fp_usb_input_accept(FpApp* app) {
    if(app->scene != FpSceneUsbEntry || !app->usb_ready) return false;
    if(expired(app) || atomic_load(&disconnected) || !fp_backend_is_unlocked(app->backend)) {
        app->status = FpStatusCancelled;
        fp_usb_input_stop(app);
        return false;
    }
    if(app->usb_return == FpSceneMenu && app->usb_import.mode == FpImportRecord) {
        fp_backend_close_record(&app->draft);
        app->draft = app->usb_import.pending;
    } else if(app->usb_return == FpSceneAdd && app->usb_import.mode == FpImportPassword &&
              app->add_field == 2 && !app->draft.id) {
        fp_secure_zero(app->draft.password, sizeof(app->draft.password));
        memcpy(app->draft.password, app->usb_import.pending.password, sizeof(app->draft.password));
    } else {
        app->status = FpStatusDenied;
        fp_usb_input_stop(app);
        return false;
    }
    fp_usb_input_stop(app);
    return true;
}

bool fp_usb_input_poll(FpApp* app) {
    if(expired(app) || atomic_load(&disconnected) || !fp_backend_is_unlocked(app->backend)) {
        app->status = FpStatusCancelled;
        fp_usb_input_stop(app);
        return true;
    }
    if(!app->usb_link_active) {
        // Wait until the secret-free screen has actually been drawn; allow
        // the display update to finish before making USB accessible again.
        if(!app->usb_hidden_drawn ||
           furi_get_tick() - app->usb_hidden_at < furi_ms_to_ticks(250))
            return false;
        if(furi_hal_usb_get_config() != NULL ||
           !furi_hal_usb_set_config(&usb_cdc_dual, NULL)) {
            app->status = FpStatusUnavailable;
            fp_usb_input_stop(app);
            return true;
        }
        atomic_store(&received, false);
        atomic_store(&disconnected, false);
        app->usb_link_active = true;
        furi_hal_cdc_set_callbacks(InputPort, &input_callbacks, NULL);
        return true;
    }
    if(app->usb_ready || !atomic_exchange(&received, false)) return false;

    uint8_t packet[CDC_DATA_SZ];
    FpImportSession* session = &app->usb_import;
    for(unsigned batch = 0; batch < 4 && app->scene == FpSceneUsbEntry && !app->usb_ready;
        ++batch) {
        int32_t count = furi_hal_cdc_receive(InputPort, packet, sizeof(packet));
        if(count <= 0) break;
        if(batch == 3) atomic_store(&received, true);
        for(int32_t i = 0; i < count; ++i) {
            uint8_t ch = packet[i];
            FpStatus status = FpStatusOk;
            if(!app->usb_hello) {
                if(session->length == 0 && ch == '?') {
                    session->length = 1;
                } else if(session->length == 1 && ch == '\n') {
                    uint8_t hello[FP_IMPORT_HELLO_SIZE];
                    fp_import_hello(session, hello);
                    furi_hal_cdc_send(InputPort, hello, sizeof(hello));
                    app->usb_hello = true;
                    session->length = 0;
                } else {
                    status = FpStatusInvalid;
                }
            } else if(session->length >= sizeof(session->frame)) {
                status = FpStatusInvalid;
            } else {
                session->frame[session->length++] = ch;
                if(session->length >= FP_IMPORT_HEADER_SIZE) {
                    size_t expected = 0;
                    status = fp_import_frame_size(session, &expected);
                    if(!status && session->length == expected) {
                        if(i + 1 != count) status = FpStatusInvalid;
                        if(!status) status = fp_import_decode(session);
                        if(!status) app->usb_ready = true;
                    }
                }
            }
            if(status) {
                app->status = status;
                fp_usb_input_stop(app);
                break;
            }
        }
    }
    fp_secure_zero(packet, sizeof(packet));
    return true;
}
