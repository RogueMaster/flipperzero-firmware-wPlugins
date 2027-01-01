/**
 * TagMySpool link: turns the Flipper into an NFC reader for the TagMySpool phone app.
 *
 * The phone starts this app over the stock Bluetooth RPC and exchanges small
 * frames with it (see tagmyspool_protocol.h). All tag data and keys come from the
 * phone; nothing is stored on the Flipper.
 */
#include <furi.h>
#include <gui/elements.h>
#include <gui/gui.h>
#include <input/input.h>
#include <notification/notification_messages.h>
#include <rpc/rpc_app.h>

#include "tagmyspool_card.h"
#include "tagmyspool_protocol.h"

#define TAG "TagMySpool"

#define TMS_QUEUE_SIZE      8
#define TMS_IDLE_POLL_MS    50
#define TMS_DETECT_PAUSE_MS 50
#define TMS_WAIT_MAX_MS     30000

typedef enum {
    TmsScreenOpenPhone,
    TmsScreenReady,
    TmsScreenPlaceTag,
    TmsScreenWorking,
    TmsScreenUnsupported,
} TmsScreen;

typedef struct {
    size_t size;
    uint8_t data[TMS_FRAME_MAX];
} TmsFrame;

typedef struct {
    FuriMessageQueue* frames;
    Gui* gui;
    ViewPort* view_port;
    NotificationApp* notifications;
    TmsCard* card;
    RpcAppSystem* rpc;

    volatile TmsScreen screen;
    volatile bool back_pressed;
    volatile bool exit_requested;
    volatile bool session_closed;
} TmsApp;

static void tms_draw_callback(Canvas* canvas, void* context) {
    TmsApp* app = context;

    const char* text = "";
    switch(app->screen) {
    case TmsScreenOpenPhone:
        text = "Close this app, then\nconnect from TagMySpool\non your phone.";
        break;
    case TmsScreenReady:
        text = "Connected.\nRead or write a tag\nfrom your phone.";
        break;
    case TmsScreenPlaceTag:
        text = "Hold the tag against\nthe back of the Flipper.";
        break;
    case TmsScreenWorking:
        text = "Tag found.\nKeep it still...";
        break;
    case TmsScreenUnsupported:
        text = "This tag type is not\nsupported. Try another.";
        break;
    }

    canvas_clear(canvas);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 64, 4, AlignCenter, AlignTop, "TagMySpool");
    canvas_set_font(canvas, FontSecondary);
    elements_multiline_text_aligned(canvas, 64, 36, AlignCenter, AlignCenter, text);
}

static void tms_input_callback(InputEvent* event, void* context) {
    TmsApp* app = context;
    if(event->key == InputKeyBack && event->type == InputTypeShort) app->back_pressed = true;
}

static void tms_set_screen(TmsApp* app, TmsScreen screen) {
    app->screen = screen;
    view_port_update(app->view_port);
}

/** Runs on the RPC thread, or on the timer thread when the session closes. */
static void tms_rpc_callback(const RpcAppSystemEvent* event, void* context) {
    TmsApp* app = context;

    switch(event->type) {
    case RpcAppEventTypeSessionClose:
        // The RPC service waits for the callback to be cleared before it frees the
        // context. The main loop does that, once it is sure not to use it any more.
        app->session_closed = true;
        break;
    case RpcAppEventTypeAppExit:
        rpc_system_app_confirm(app->rpc, true);
        app->exit_requested = true;
        break;
    case RpcAppEventTypeDataExchange: {
        const size_t size = event->data.bytes.size;
        bool accepted = false;
        if(size >= 2 && size <= TMS_FRAME_MAX) {
            TmsFrame frame = {.size = size};
            memcpy(frame.data, event->data.bytes.ptr, size);
            accepted = furi_message_queue_put(app->frames, &frame, 0) == FuriStatusOk;
        }
        rpc_system_app_confirm(app->rpc, accepted);
        break;
    }
    case RpcAppEventTypeLoadFile:
    case RpcAppEventTypeButtonPress:
    case RpcAppEventTypeButtonRelease:
    case RpcAppEventTypeButtonPressRelease:
        rpc_system_app_confirm(app->rpc, false);
        break;
    default:
        break;
    }
}

static bool tms_should_exit(const TmsApp* app) {
    return app->back_pressed || app->exit_requested || app->session_closed;
}

static void tms_reply(
    TmsApp* app,
    const TmsFrame* request,
    TmsStatus status,
    const uint8_t* payload,
    size_t payload_size) {
    if(app->session_closed) return;

    uint8_t response[TMS_FRAME_MAX];
    furi_check(payload_size + 3 <= sizeof(response));
    response[0] = request->data[0] | TMS_RESPONSE_FLAG;
    response[1] = request->data[1];
    response[2] = status;
    if(payload_size) memcpy(&response[3], payload, payload_size);

    rpc_system_app_exchange_data(app->rpc, response, payload_size + 3);
}

static void tms_handle_connect_card(TmsApp* app, const TmsFrame* request) {
    if(request->size != 4) {
        tms_reply(app, request, TmsStatusBadRequest, NULL, 0);
        return;
    }
    const uint32_t timeout_ms =
        MIN((uint32_t)(request->data[2] | (request->data[3] << 8)), (uint32_t)TMS_WAIT_MAX_MS);

    tms_set_screen(app, TmsScreenPlaceTag);
    notification_message(app->notifications, &sequence_display_backlight_on);
    notification_message(app->notifications, &sequence_blink_start_cyan);

    const uint32_t started = furi_get_tick();
    TmsCardResult result;
    do {
        result = tms_card_detect(app->card);
        if(result == TmsCardResultOk) break;
        if(result == TmsCardResultUnsupported) tms_set_screen(app, TmsScreenUnsupported);
        furi_delay_ms(TMS_DETECT_PAUSE_MS);
    } while(!tms_should_exit(app) && furi_get_tick() - started < furi_ms_to_ticks(timeout_ms));

    notification_message(app->notifications, &sequence_blink_stop);

    if(result == TmsCardResultOk) {
        const TmsCard* card = app->card;
        uint8_t payload[2 + TMS_UID_MAX];
        payload[0] = card->kind;
        payload[1] = card->uid_len;
        memcpy(&payload[2], card->uid, card->uid_len);
        tms_set_screen(app, TmsScreenWorking);
        tms_reply(app, request, TmsStatusOk, payload, 2 + card->uid_len);
    } else {
        const bool unsupported = result == TmsCardResultUnsupported;
        if(!unsupported) tms_set_screen(app, TmsScreenReady);
        notification_message(app->notifications, &sequence_error);
        tms_reply(app, request, unsupported ? TmsStatusUnsupportedTag : TmsStatusNoCard, NULL, 0);
    }
}

static void tms_handle_frame(TmsApp* app, const TmsFrame* request) {
    switch(request->data[0]) {
    case TmsOpHello: {
        const uint8_t version = TMS_PROTOCOL_VERSION;
        tms_reply(app, request, TmsStatusOk, &version, sizeof(version));
        break;
    }
    case TmsOpConnectCard:
        tms_handle_connect_card(app, request);
        break;
    case TmsOpDisconnectCard:
        tms_card_reset(app->card);
        tms_set_screen(app, TmsScreenReady);
        tms_reply(app, request, TmsStatusOk, NULL, 0);
        break;
    case TmsOpApdu: {
        uint8_t response[TMS_APDU_RSP_MAX];
        const size_t size =
            tms_card_apdu(app->card, &request->data[2], request->size - 2, response);
        tms_reply(app, request, TmsStatusOk, response, size);
        break;
    }
    default:
        tms_reply(app, request, TmsStatusBadRequest, NULL, 0);
        break;
    }
}

int32_t tagmyspool_app(void* p) {
    const char* args = p;

    TmsApp* app = malloc(sizeof(TmsApp));
    app->frames = furi_message_queue_alloc(TMS_QUEUE_SIZE, sizeof(TmsFrame));
    app->card = tms_card_alloc();
    app->notifications = furi_record_open(RECORD_NOTIFICATION);
    app->view_port = view_port_alloc();
    view_port_draw_callback_set(app->view_port, tms_draw_callback, app);
    view_port_input_callback_set(app->view_port, tms_input_callback, app);
    app->gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(app->gui, app->view_port, GuiLayerFullscreen);

    uint32_t rpc_address = 0;
    if(args && sscanf(args, "RPC %lX", &rpc_address) == 1) {
        app->rpc = (RpcAppSystem*)rpc_address;
        tms_set_screen(app, TmsScreenReady);
        rpc_system_app_set_callback(app->rpc, tms_rpc_callback, app);
        rpc_system_app_send_started(app->rpc);
    } else {
        tms_set_screen(app, TmsScreenOpenPhone);
    }

    while(!tms_should_exit(app)) {
        TmsFrame frame;
        if(furi_message_queue_get(app->frames, &frame, TMS_IDLE_POLL_MS) == FuriStatusOk) {
            tms_handle_frame(app, &frame);
        }
    }

    if(app->rpc) {
        if(!app->session_closed) rpc_system_app_send_exited(app->rpc);
        rpc_system_app_set_callback(app->rpc, NULL, NULL);
    }

    gui_remove_view_port(app->gui, app->view_port);
    furi_record_close(RECORD_GUI);
    view_port_free(app->view_port);
    furi_record_close(RECORD_NOTIFICATION);
    tms_card_free(app->card);
    furi_message_queue_free(app->frames);
    free(app);

    return 0;
}
