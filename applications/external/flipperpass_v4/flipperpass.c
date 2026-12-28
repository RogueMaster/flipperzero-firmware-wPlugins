#include "app/fp_app.h"
#include "app/fp_ui.h"
#include "app/fp_usb_input.h"
#include "core/fp_memory.h"
#include <furi.h>
#include <gui/gui.h>
#include <gui/view_port.h>
#include <input/input.h>

static void draw_cb(Canvas* canvas, void* ctx) {
    FpApp* app = ctx;
    if(furi_mutex_acquire(app->mutex, 0) == FuriStatusOk) {
        fp_ui_draw(canvas, app);
        fp_usb_input_hidden_drawn(app);
        furi_mutex_release(app->mutex);
    } else {
        canvas_clear(canvas);
        canvas_draw_str(canvas, 6, 32, "Working...");
    }
}
static void input_cb(InputEvent* event, void* ctx) {
    // Vault actions must not be approved via RPC/virtual button events.
    if(event->sequence_source != INPUT_SEQUENCE_SOURCE_HARDWARE) return;
    FpApp* app = ctx;
    if(event->key == InputKeyBack && event->type == InputTypePress)
        fp_backend_hid_request_cancel();
    furi_message_queue_put(app->queue, event, 0);
}

int32_t flipperpass_v4_app(void* p) {
    (void)p;
    FpApp app = {0};
    app.backend = fp_backend_alloc();
    if(!app.backend) return -1;
    fp_dolphin_load(&app.dolphin);
    app.mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    app.queue = furi_message_queue_alloc(8, sizeof(InputEvent));
    app.viewport = view_port_alloc();
    app.gui = furi_record_open(RECORD_GUI);
    fp_ui_lock(&app);
    app.running = true;
    view_port_draw_callback_set(app.viewport, draw_cb, &app);
    view_port_input_callback_set(app.viewport, input_cb, &app);
    gui_add_view_port(app.gui, app.viewport, GuiLayerFullscreen);
    view_port_update(app.viewport);

    InputEvent e;
    while(app.running) {
        bool input = furi_message_queue_get(
                         app.queue,
                         &e,
                         (app.scene == FpSceneHid || app.scene == FpSceneUsbEntry) ? 5 : 100) ==
                     FuriStatusOk;
        bool redraw = false;
        furi_mutex_acquire(app.mutex, FuriWaitForever);
        if(fp_ui_contains_secrets(&app) &&
           furi_get_tick() - app.last_activity >= furi_ms_to_ticks(FP_AUTOLOCK_MS)) {
            fp_ui_lock(&app);
            app.status = FpStatusLocked;
            redraw = true;
        } else if(input) {
            fp_ui_input(&app, &e);
            app.last_activity = furi_get_tick();
            redraw = true;
        }
        if(fp_ui_tick(&app)) redraw = true;
        furi_mutex_release(app.mutex);
        if(redraw) view_port_update(app.viewport);
    }

    if(app.scene == FpSceneUsbEntry) fp_usb_input_stop(&app);
    fp_import_clear(&app.usb_import);
    gui_remove_view_port(app.gui, app.viewport);
    fp_secure_zero(app.entry, sizeof(app.entry));
    fp_secure_zero(app.master, sizeof(app.master));
    fp_secure_zero(app.old_master, sizeof(app.old_master));
    fp_secure_zero(app.revealed, sizeof(app.revealed));
    fp_secure_zero(app.recovery, sizeof(app.recovery));
    fp_secure_zero(app.check_code, sizeof(app.check_code));
    fp_secure_zero(&app.active, sizeof(app.active));
    fp_backend_close_record(&app.draft);
    furi_record_close(RECORD_GUI);
    view_port_free(app.viewport);
    furi_message_queue_free(app.queue);
    furi_mutex_free(app.mutex);
    fp_backend_free(app.backend);
    return 0;
}
