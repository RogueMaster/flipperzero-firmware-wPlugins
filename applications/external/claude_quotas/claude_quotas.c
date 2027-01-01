#include "quota_protocol.h"
#include "quota_view.h"

#include <cli/cli_vcp.h>
#include <expansion/expansion.h>
#include <furi.h>
#include <furi_hal_serial.h>
#include <furi_hal_serial_control.h>
#include <furi_hal_usb.h>
#include <furi_hal_usb_cdc.h>
#include <gui/gui.h>
#include <gui/view_port.h>
#include <storage/storage.h>
#include <string.h>
#include <toolbox/saved_struct.h>

/* CDC 0 stays the Flipper console, CDC 1 carries the quotas. */
#define USB_DATA_PORT  1
#define UART_BAUD_RATE 115200
/* A whole answer with its model lines. */
#define RX_BUFFER_SIZE 256

#define POLL_SECONDS  30
#define RETRY_SECONDS 5
/* Two missed polls and one slow answer. */
#define LINK_SECONDS  75
/* A Devboard answers its first request within this delay, slow relay included. */
#define GRACE_SECONDS 15

#define SETTINGS_PATH    APP_DATA_PATH("settings.bin")
#define SETTINGS_MAGIC   0xC1
#define SETTINGS_VERSION 1

typedef enum {
    QuotaEventExit = 1U << 0,
    QuotaEventDetails = 1U << 1,
    QuotaEventPrevious = 1U << 2,
    QuotaEventNext = 1U << 8,
    QuotaEventLanguage = 1U << 3,
    QuotaEventTransport = 1U << 4,
    QuotaEventRefresh = 1U << 5,
    QuotaEventRx = 1U << 6,
    QuotaEventUsbState = 1U << 7,
    QuotaEventAll = (1U << 9) - 1,
} QuotaEvent;

typedef struct {
    bool wifi;
    bool french;
    bool show_used;
} QuotaSettings;

typedef struct {
    FuriThreadId thread;
    Gui* gui;
    ViewPort* view_port;
    FuriMutex* view_mutex;
    QuotaView view;

    CliVcp* cli;
    Expansion* expansion;
    FuriHalSerialHandle* uart;
    FuriStreamBuffer* uart_stream;

    QuotaState state;
    QuotaParser parser;
    /* Ticks. */
    uint32_t opened_at;
    uint32_t open_attempt_at;
    uint32_t requested_at;
    uint32_t answered_at;
    uint32_t received_at;
    bool requested;
    bool answered;
} QuotaApp;

static uint32_t seconds_since(uint32_t tick) {
    return (furi_get_tick() - tick) / furi_kernel_get_tick_frequency();
}

/* Callbacks. They only wake the app thread, or run from the GUI thread for drawing. */

static void draw_callback(Canvas* canvas, void* context) {
    QuotaApp* app = context;
    furi_mutex_acquire(app->view_mutex, FuriWaitForever);
    quota_view_draw(canvas, &app->view);
    furi_mutex_release(app->view_mutex);
}

static void input_callback(InputEvent* input, void* context) {
    QuotaApp* app = context;
    uint32_t event = 0;
    if(input->type == InputTypeShort) {
        switch(input->key) {
        case InputKeyOk:
            event = QuotaEventDetails;
            break;
        case InputKeyLeft:
            event = QuotaEventPrevious;
            break;
        case InputKeyRight:
            event = QuotaEventNext;
            break;
        case InputKeyUp:
            event = QuotaEventTransport;
            break;
        case InputKeyDown:
            event = QuotaEventRefresh;
            break;
        case InputKeyBack:
            event = QuotaEventExit;
            break;
        default:
            break;
        }
    } else if(input->type == InputTypeLong && input->key == InputKeyOk) {
        event = QuotaEventLanguage;
    }
    if(event) furi_thread_flags_set(app->thread, event);
}

static void usb_rx_callback(void* context) {
    QuotaApp* app = context;
    furi_thread_flags_set(app->thread, QuotaEventRx);
}

static void usb_state_callback(void* context, CdcState state) {
    UNUSED(state);
    QuotaApp* app = context;
    furi_thread_flags_set(app->thread, QuotaEventUsbState);
}

static void usb_control_callback(void* context, CdcCtrlLine state) {
    UNUSED(state);
    QuotaApp* app = context;
    furi_thread_flags_set(app->thread, QuotaEventUsbState);
}

static CdcCallbacks usb_callbacks = {
    .rx_ep_callback = usb_rx_callback,
    .state_callback = usb_state_callback,
    .ctrl_line_callback = usb_control_callback,
};

static void
    uart_rx_callback(FuriHalSerialHandle* handle, FuriHalSerialRxEvent event, void* context) {
    if(!(event & FuriHalSerialRxEventData)) return;
    QuotaApp* app = context;
    const uint8_t byte = furi_hal_serial_async_rx(handle);
    furi_stream_buffer_send(app->uart_stream, &byte, 1, 0);
    if(byte == '\n') furi_thread_flags_set(app->thread, QuotaEventRx);
}

/* Transport: USB relay or Wi-Fi Devboard on the GPIO UART. */

static void transport_try_open(QuotaApp* app) {
    app->open_attempt_at = furi_get_tick();
    if(app->state.wifi) {
        app->uart = furi_hal_serial_control_acquire(FuriHalSerialIdUsart);
        if(!app->uart) return;
        furi_hal_serial_init(app->uart, UART_BAUD_RATE);
        furi_hal_serial_async_rx_start(app->uart, uart_rx_callback, app, false);
    } else {
        // Refused while another program, such as qFlipper, holds the USB port.
        if(!furi_hal_usb_set_config(&usb_cdc_dual, NULL)) return;
        furi_hal_cdc_set_callbacks(USB_DATA_PORT, &usb_callbacks, app);
    }
    app->state.port_open = true;
    app->opened_at = furi_get_tick();
}

static void transport_start(QuotaApp* app) {
    if(app->state.wifi) {
        expansion_disable(app->expansion);
    } else {
        // Closing the console lets its RPC session release the USB port.
        cli_vcp_disable(app->cli);
    }
    transport_try_open(app);
}

static void transport_stop(QuotaApp* app) {
    if(app->state.wifi) {
        if(app->uart) {
            furi_hal_serial_async_rx_stop(app->uart);
            furi_hal_serial_deinit(app->uart);
            furi_hal_serial_control_release(app->uart);
            app->uart = NULL;
        }
        expansion_enable(app->expansion);
    } else {
        if(app->state.port_open) {
            furi_hal_cdc_set_callbacks(USB_DATA_PORT, NULL, NULL);
            furi_hal_usb_set_config(&usb_cdc_single, NULL);
        }
        cli_vcp_enable(app->cli);
    }

    furi_stream_buffer_reset(app->uart_stream);
    quota_parser_reset(&app->parser);
    app->state.port_open = false;
    app->state.linked = false;
    app->state.has_reading = false;
    app->state.error = QuotaErrorNone;
    app->state.waiting = false;
    app->requested = false;
    app->answered = false;
}

static void transport_send(QuotaApp* app, const char* line) {
    if(app->state.wifi) {
        furi_hal_serial_tx(app->uart, (const uint8_t*)line, strlen(line));
    } else {
        // The USB driver copies the data but its prototype is not const.
        furi_hal_cdc_send(USB_DATA_PORT, (uint8_t*)line, strlen(line));
    }
}

static size_t transport_receive(QuotaApp* app, uint8_t* data, size_t size) {
    if(app->state.wifi) return furi_stream_buffer_receive(app->uart_stream, data, size, 0);
    return furi_hal_cdc_receive(USB_DATA_PORT, data, size);
}

/* App logic. */

static void handle_message(QuotaApp* app, QuotaMessage message) {
    if(message == QuotaMessageNone) return;

    const uint32_t now = furi_get_tick();
    if(message == QuotaMessageProbe) {
        // A Devboard never probes. A USB relay sends a reading right after this answer.
        if(app->state.wifi) return;
        transport_send(app, QUOTA_READY);
        app->requested_at = now;
        app->requested = true;
        app->state.error = QuotaErrorNone;
    } else if(message == QuotaMessageWait) {
        app->state.error = QuotaErrorNone;
    } else if(message == QuotaMessageReading) {
        app->state.reading = app->parser.reading;
        app->state.has_reading = true;
        app->state.error = QuotaErrorNone;
        app->received_at = now;
    } else if(message == QuotaMessageError) {
        app->state.error = app->parser.error;
    }
    app->state.waiting = message == QuotaMessageWait || message == QuotaMessageProbe;
    app->answered_at = now;
    app->answered = true;
}

static void receive(QuotaApp* app) {
    uint8_t data[CDC_DATA_SZ];
    size_t count;
    do {
        count = transport_receive(app, data, sizeof(data));
        for(size_t i = 0; i < count; i++) {
            handle_message(app, quota_parser_feed(&app->parser, data[i]));
        }
        // A USB packet raises its own event. The UART buffer can hold more than one read.
    } while(app->state.wifi && count == sizeof(data));
}

static void update_link(QuotaApp* app) {
    if(app->state.wifi) {
        app->state.linked = app->answered ? seconds_since(app->answered_at) < LINK_SECONDS :
                                            seconds_since(app->opened_at) < GRACE_SECONDS;
        return;
    }

    const bool relay_open = (furi_hal_cdc_get_ctrl_line_state(USB_DATA_PORT) & CdcCtrlLineDTR) !=
                            0;
    if(!relay_open) {
        // The next relay starts from a clean line and gets a request at once.
        quota_parser_reset(&app->parser);
        app->answered = false;
        app->requested = false;
        app->state.waiting = false;
        app->state.error = QuotaErrorNone;
    }
    app->state.linked = relay_open && app->answered &&
                        seconds_since(app->answered_at) < LINK_SECONDS;
}

static void request_reading(QuotaApp* app, bool now) {
    // Over USB the relay speaks first, so nothing is written to an unread port.
    if(!app->state.wifi && !app->state.linked) return;

    const bool settled = app->state.linked && app->state.has_reading && !app->state.waiting &&
                         app->state.error == QuotaErrorNone;
    const uint32_t interval = settled && !now ? POLL_SECONDS : RETRY_SECONDS;
    if(app->requested && seconds_since(app->requested_at) < interval) return;

    transport_send(app, QUOTA_REQUEST);
    app->requested_at = furi_get_tick();
    app->requested = true;
}

static void refresh_view(QuotaApp* app) {
    if(app->state.has_reading) app->state.elapsed = seconds_since(app->received_at);

    QuotaView view;
    quota_view_build(&view, &app->state);
    // The LCD needs an update only when its visible text or bars change.
    if(memcmp(&view, &app->view, sizeof(view)) == 0) return;

    furi_mutex_acquire(app->view_mutex, FuriWaitForever);
    app->view = view;
    furi_mutex_release(app->view_mutex);
    view_port_update(app->view_port);
}

static void next_view(QuotaState* state) {
    // OK goes through the remaining part, the used part, then the time until reset.
    if(state->details) {
        state->details = false;
        state->show_used = false;
    } else if(state->show_used) {
        state->details = true;
    } else {
        state->show_used = true;
    }
}

static void change_page(QuotaState* state, bool forward) {
    const uint8_t pages = quota_view_pages(state);
    if(pages > 1) {
        // The page on screen, in case the last reading has fewer of them.
        const uint8_t page = state->page < pages ? state->page : 0;
        state->page = (page + (forward ? 1 : pages - 1)) % pages;
    } else if(state->details) {
        // A single page: Left and Right change the percentage, as in version 1.0.
        state->details = false;
    } else {
        state->show_used = !state->show_used;
    }
}

static void quota_app_run(QuotaApp* app) {
    uint32_t events = 0;
    transport_start(app);

    while(!(events & QuotaEventExit)) {
        if(events & QuotaEventDetails) next_view(&app->state);
        if(events & QuotaEventLanguage) app->state.french = !app->state.french;
        if(events & QuotaEventPrevious) change_page(&app->state, false);
        if(events & QuotaEventNext) change_page(&app->state, true);
        if(events & QuotaEventTransport) {
            transport_stop(app);
            app->state.wifi = !app->state.wifi;
            transport_start(app);
        }

        if(!app->state.port_open && seconds_since(app->open_attempt_at) >= 1) {
            transport_try_open(app);
        }
        if(app->state.port_open) {
            if(app->state.wifi || (events & QuotaEventRx)) receive(app);
            update_link(app);
            request_reading(app, events & QuotaEventRefresh);
        }
        refresh_view(app);

        events = furi_thread_flags_wait(
            QuotaEventAll, FuriFlagWaitAny, furi_kernel_get_tick_frequency());
        if(events & FuriFlagError) events = 0; // One second without any event.
    }

    transport_stop(app);
}

static QuotaApp* quota_app_alloc(void) {
    QuotaApp* app = malloc(sizeof(QuotaApp));
    app->thread = furi_thread_get_current_id();
    app->view_mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    app->uart_stream = furi_stream_buffer_alloc(RX_BUFFER_SIZE, 1);

    QuotaSettings settings = {0};
    if(saved_struct_load(
           SETTINGS_PATH, &settings, sizeof(settings), SETTINGS_MAGIC, SETTINGS_VERSION)) {
        app->state.wifi = settings.wifi;
        app->state.french = settings.french;
        app->state.show_used = settings.show_used;
    }
    quota_view_build(&app->view, &app->state);

    app->cli = furi_record_open(RECORD_CLI_VCP);
    app->expansion = furi_record_open(RECORD_EXPANSION);
    app->gui = furi_record_open(RECORD_GUI);
    app->view_port = view_port_alloc();
    view_port_draw_callback_set(app->view_port, draw_callback, app);
    view_port_input_callback_set(app->view_port, input_callback, app);
    gui_add_view_port(app->gui, app->view_port, GuiLayerFullscreen);
    return app;
}

static void quota_app_free(QuotaApp* app) {
    gui_remove_view_port(app->gui, app->view_port);
    view_port_free(app->view_port);
    furi_record_close(RECORD_GUI);
    furi_record_close(RECORD_EXPANSION);
    furi_record_close(RECORD_CLI_VCP);

    QuotaSettings saved = {0};
    const QuotaSettings settings = {
        .wifi = app->state.wifi,
        .french = app->state.french,
        .show_used = app->state.show_used,
    };
    const bool found =
        saved_struct_load(SETTINGS_PATH, &saved, sizeof(saved), SETTINGS_MAGIC, SETTINGS_VERSION);
    if(!found || memcmp(&saved, &settings, sizeof(settings)) != 0) {
        saved_struct_save(
            SETTINGS_PATH, &settings, sizeof(settings), SETTINGS_MAGIC, SETTINGS_VERSION);
    }

    furi_stream_buffer_free(app->uart_stream);
    furi_mutex_free(app->view_mutex);
    free(app);
}

int32_t claude_quotas_app(void* context) {
    UNUSED(context);
    QuotaApp* app = quota_app_alloc();
    quota_app_run(app);
    quota_app_free(app);
    return 0;
}
