#include "quota_protocol.h"

#include <cli/cli_vcp.h>
#include <expansion/expansion.h>
#include <furi.h>
#include <furi_hal_serial.h>
#include <furi_hal_serial_control.h>
#include <furi_hal_usb.h>
#include <furi_hal_usb_cdc.h>
#include <gui/gui.h>
#include <gui/view_port.h>
#include <stdio.h>
#include <string.h>

#define USB_DATA_PORT      1
#define STALE_SECONDS      45
#define WIFI_POLL_SECONDS  30
#define WIFI_RETRY_SECONDS 5
#define WIFI_LINK_SECONDS  65

enum {
    QuotaEventExit = 1U << 0,
    QuotaEventToggle = 1U << 1,
    QuotaEventUsbRx = 1U << 2,
    QuotaEventUsbDown = 1U << 3,
    QuotaEventPercent = 1U << 4,
    QuotaEventLanguage = 1U << 5,
    QuotaEventTransport = 1U << 6,
    QuotaEventUartRx = 1U << 7,
    QuotaEventRefresh = 1U << 8,
};

typedef struct {
    QuotaWindow windows[2];
    uint32_t age_seconds;
    bool details;
    bool show_used;
    bool french;
    bool transport_enabled;
    bool wifi;
    bool linked;
    bool has_data;
    bool demo;
    bool source_error;
} QuotaScreen;

typedef struct {
    FuriThreadId thread;
    FuriMutex* screen_mutex;
    FuriStreamBuffer* uart_stream;
    QuotaScreen screen;
} QuotaApp;

static const char* localized(bool french, const char* english, const char* francais) {
    return french ? francais : english;
}

static void
    format_reset(char* buffer, size_t size, QuotaWindow window, const QuotaScreen* screen) {
    const int32_t reset = window.reset_seconds;
    const uint32_t age = screen->age_seconds;
    if(reset < 0) {
        snprintf(buffer, size, "--");
    } else if(age >= (uint32_t)reset) {
        snprintf(buffer, size, "%s", localized(screen->french, "Checking", "A verifier"));
    } else {
        const unsigned minutes = ((unsigned)reset - age + 59) / 60;
        if(minutes >= 1440) {
            snprintf(
                buffer,
                size,
                "%u%c %uh",
                minutes / 1440,
                screen->french ? 'j' : 'd',
                (minutes / 60) % 24);
        } else if(minutes >= 60) {
            snprintf(buffer, size, "%uh %02u", minutes / 60, minutes % 60);
        } else {
            snprintf(buffer, size, "%u min", minutes);
        }
    }
}

static void draw_quota(
    Canvas* canvas,
    const char* label,
    QuotaWindow window,
    const QuotaScreen* screen,
    uint8_t y) {
    char value[16];
    canvas_draw_str(canvas, 4, y, label);
    const int percent = screen->show_used ? window.used_percent :
                                            quota_remaining_percent(window.used_percent);

    if(screen->details) {
        format_reset(value, sizeof(value), window, screen);
    } else if(percent < 0) {
        snprintf(value, sizeof(value), "--");
    } else {
        snprintf(value, sizeof(value), "%d%%", percent);
    }
    canvas_draw_str_aligned(canvas, 124, y, AlignRight, AlignBottom, value);

    if(screen->details) {
        canvas_draw_line(canvas, 4, y + 3, 123, y + 3);
    } else {
        const int bar_percent = CLAMP(percent, 100, 0);
        const unsigned fill = (116U * (unsigned)bar_percent + 50) / 100;
        canvas_draw_frame(canvas, 4, y + 1, 120, 7);
        if(fill > 0) canvas_draw_box(canvas, 6, y + 3, fill, 3);
    }
}

static const char* link_status(const QuotaScreen* screen, char* age_label, size_t size) {
    const bool french = screen->french;
    const char* last_reading = localized(french, "Last reading", "Derniere lecture");
    if(screen->has_data &&
       (screen->source_error || screen->age_seconds > STALE_SECONDS || !screen->linked) &&
       !screen->demo) {
        const unsigned minutes = screen->age_seconds / 60;
        const unsigned hours = minutes / 60;
        if(hours) {
            snprintf(age_label, size, french ? "Lu il y a %uh" : "Read %uh ago", hours);
        } else if(minutes) {
            snprintf(age_label, size, french ? "Lu il y a %um" : "Read %um ago", minutes);
        } else {
            snprintf(age_label, size, "%s", last_reading);
        }
        return age_label;
    }
    if(!screen->transport_enabled) {
        return screen->wifi ? localized(french, "UART busy", "UART occupe") :
                              localized(french, "Waiting for USB", "Attente USB");
    }
    if(screen->has_data && screen->demo) {
        if(screen->linked && screen->age_seconds <= STALE_SECONDS) {
            return localized(french, "Demo mode", "Mode demo");
        }
        return localized(french, "Demo offline", "Demo hors ligne");
    }
    if(!screen->linked) {
        if(screen->wifi) return localized(french, "Waiting for Wi-Fi", "Attente Wi-Fi");
        return screen->has_data ? localized(french, "Offline", "Hors ligne") :
                                  localized(french, "Connect to PC", "Branche le PC");
    }
    if(screen->source_error) {
        if(screen->has_data) return last_reading;
        return screen->wifi ? localized(french, "Check relay", "Voir relais") :
                              localized(french, "Check PC", "Voir le PC");
    }
    if(!screen->has_data) return localized(french, "Waiting for relay", "Attente du relais");
    if(screen->age_seconds > STALE_SECONDS) return last_reading;
    if(screen->windows[0].used_percent < 0 && screen->windows[1].used_percent < 0) {
        return localized(french, "Quotas unavailable", "Quotas absents");
    }
    return screen->wifi ? localized(french, "Live via Wi-Fi", "Direct Wi-Fi") :
                          localized(french, "Live", "En direct");
}

static void draw_screen(Canvas* canvas, void* context) {
    QuotaApp* app = context;
    furi_mutex_acquire(app->screen_mutex, FuriWaitForever);
    const QuotaScreen screen = app->screen;
    furi_mutex_release(app->screen_mutex);

    canvas_clear(canvas);
    canvas_draw_box(canvas, 0, 0, 128, 13);
    canvas_set_color(canvas, ColorWhite);
    canvas_set_font(canvas, screen.details ? FontPrimary : FontSecondary);
    canvas_draw_str(
        canvas,
        4,
        10,
        screen.details ? localized(screen.french, "Time to reset", "Avant le reset") :
                         "ChatGPT+Codex");
    if(!screen.details) {
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(
            canvas,
            124,
            10,
            AlignRight,
            AlignBottom,
            screen.show_used ? localized(screen.french, "Used", "Utilise") :
                               localized(screen.french, "Remaining", "Restant"));
    }
    canvas_set_color(canvas, ColorBlack);

    canvas_set_font(canvas, FontSecondary);
    draw_quota(
        canvas, localized(screen.french, "5 h quota", "Quota 5 h"), screen.windows[0], &screen, 22);
    draw_quota(
        canvas,
        localized(screen.french, "Weekly quota", "Quota semaine"),
        screen.windows[1],
        &screen,
        43);

    canvas_draw_line(canvas, 0, 53, 127, 53);
    char age[24];
    canvas_draw_str(canvas, 4, 63, link_status(&screen, age, sizeof(age)));
    canvas_draw_str_aligned(
        canvas, 124, 63, AlignRight, AlignBottom, screen.details ? "OK Quotas" : "OK Reset");
}

static void input_callback(InputEvent* event, void* context) {
    QuotaApp* app = context;
    if(event->type == InputTypeShort && event->key == InputKeyOk) {
        furi_thread_flags_set(app->thread, QuotaEventToggle);
    } else if(event->type == InputTypeLong && event->key == InputKeyOk) {
        furi_thread_flags_set(app->thread, QuotaEventLanguage);
    } else if(event->type == InputTypeShort && event->key == InputKeyDown) {
        furi_thread_flags_set(app->thread, QuotaEventRefresh);
    } else if(event->type == InputTypeShort && event->key == InputKeyUp) {
        furi_thread_flags_set(app->thread, QuotaEventTransport);
    } else if(
        event->type == InputTypeShort &&
        (event->key == InputKeyLeft || event->key == InputKeyRight)) {
        furi_thread_flags_set(app->thread, QuotaEventPercent);
    } else if(event->type == InputTypePress && event->key == InputKeyBack) {
        furi_thread_flags_set(app->thread, QuotaEventExit);
    }
}

static void usb_rx(void* context) {
    QuotaApp* app = context;
    furi_thread_flags_set(app->thread, QuotaEventUsbRx);
}

static void usb_state(void* context, CdcState state) {
    QuotaApp* app = context;
    if(state == CdcStateDisconnected) furi_thread_flags_set(app->thread, QuotaEventUsbDown);
}

static void usb_control(void* context, CdcCtrlLine state) {
    if(!(state & CdcCtrlLineDTR)) usb_state(context, CdcStateDisconnected);
}

static CdcCallbacks usb_callbacks = {
    .rx_ep_callback = usb_rx,
    .state_callback = usb_state,
    .ctrl_line_callback = usb_control,
};

static void uart_rx(FuriHalSerialHandle* serial, FuriHalSerialRxEvent event, void* context) {
    if(event & FuriHalSerialRxEventData) {
        const uint8_t byte = furi_hal_serial_async_rx(serial);
        QuotaApp* app = context;
        furi_stream_buffer_send(app->uart_stream, &byte, 1, 0);
        if(byte == '\n') furi_thread_flags_set(app->thread, QuotaEventUartRx);
    }
}

static void stop_usb(CliVcp* cli, bool callbacks_registered) {
    if(callbacks_registered) furi_hal_cdc_set_callbacks(USB_DATA_PORT, NULL, NULL);
    furi_hal_usb_set_config(&usb_cdc_single, NULL);
    cli_vcp_enable(cli);
}

static void stop_uart(FuriHalSerialHandle* serial, Expansion* expansion) {
    if(!serial) return;
    furi_hal_serial_async_rx_stop(serial);
    furi_hal_serial_deinit(serial);
    furi_hal_serial_control_release(serial);
    expansion_enable(expansion);
}

int32_t codex_quotas_app(void* context) {
    UNUSED(context);
    QuotaApp app = {
        .thread = furi_thread_get_current_id(),
        .screen_mutex = furi_mutex_alloc(FuriMutexTypeNormal),
    };
    QuotaScreen screen = {.windows = {{-1, -1}, {-1, -1}}};
    CliVcp* cli = furi_record_open(RECORD_CLI_VCP);
    Expansion* expansion = furi_record_open(RECORD_EXPANSION);
    app.uart_stream = furi_stream_buffer_alloc(128, 1);
    FuriHalSerialHandle* uart = NULL;
    app.screen = screen;

    Gui* gui = furi_record_open(RECORD_GUI);
    ViewPort* view = view_port_alloc();
    view_port_draw_callback_set(view, draw_screen, &app);
    view_port_input_callback_set(view, input_callback, &app);
    gui_add_view_port(gui, view, GuiLayerFullscreen);
    // Closing the console lets its RPC session release the USB mode lock.
    cli_vcp_disable(cli);

    QuotaParser parser = {0};
    uint32_t received_at = 0;
    const uint32_t started = furi_get_tick();
    const uint32_t second = furi_kernel_get_tick_frequency();
    uint32_t last_attempt = started - second;
    uint32_t last_wifi_frame = 0;
    bool has_wifi_frame = false;
    bool attempted_wifi = false;
    const uint32_t events = QuotaEventExit | QuotaEventToggle | QuotaEventUsbRx |
                            QuotaEventUsbDown | QuotaEventPercent | QuotaEventLanguage |
                            QuotaEventTransport | QuotaEventUartRx | QuotaEventRefresh;

    bool initial = true;
    while(true) {
        const uint32_t result = initial ? 0 :
                                          furi_thread_flags_wait(events, FuriFlagWaitAny, second);
        initial = false;
        const uint32_t flags = (result & FuriFlagError) ? 0 : result;
        if(flags & QuotaEventExit) break;
        if(flags & QuotaEventToggle) screen.details = !screen.details;
        if(flags & QuotaEventLanguage) screen.french = !screen.french;
        if(flags & QuotaEventPercent) {
            screen.show_used = !screen.show_used;
            screen.details = false;
        }

        bool repaint = (flags & (QuotaEventToggle | QuotaEventPercent | QuotaEventLanguage)) != 0;
        const uint32_t tick = furi_get_tick();
        if(flags & QuotaEventTransport) {
            if(screen.wifi) {
                stop_uart(uart, expansion);
                uart = NULL;
                cli_vcp_disable(cli);
            } else {
                stop_usb(cli, screen.transport_enabled);
            }
            screen.wifi = !screen.wifi;
            screen.transport_enabled = false;
            screen.linked = false;
            screen.has_data = false;
            screen.source_error = false;
            screen.windows[0] = (QuotaWindow){-1, -1};
            screen.windows[1] = (QuotaWindow){-1, -1};
            has_wifi_frame = false;
            attempted_wifi = false;
            parser = (QuotaParser){0};
            furi_stream_buffer_reset(app.uart_stream);
            last_attempt = tick - WIFI_POLL_SECONDS * second;
            repaint = true;
        }

        if(screen.wifi && !uart && tick - last_attempt >= second) {
            expansion_disable(expansion);
            uart = furi_hal_serial_control_acquire(FuriHalSerialIdUsart);
            if(uart) {
                furi_hal_serial_init(uart, 115200);
                furi_hal_serial_async_rx_start(uart, uart_rx, &app, false);
                last_attempt = tick - WIFI_POLL_SECONDS * second;
                screen.transport_enabled = true;
                repaint = true;
            } else {
                expansion_enable(expansion);
                last_attempt = tick;
            }
        }
        const bool wifi_fresh = screen.has_data && !screen.source_error &&
                                screen.age_seconds <= STALE_SECONDS;
        const uint32_t wifi_interval =
            wifi_fresh && !(flags & QuotaEventRefresh) ? WIFI_POLL_SECONDS : WIFI_RETRY_SECONDS;
        if(uart && (!attempted_wifi || tick - last_attempt >= wifi_interval * second)) {
            const uint8_t request[] = "CQ1?\n";
            furi_hal_serial_tx(uart, request, sizeof(request) - 1);
            last_attempt = tick;
            attempted_wifi = true;
        }
        if(!screen.wifi && !screen.transport_enabled && tick - last_attempt >= second) {
            last_attempt = tick;
            if(furi_hal_usb_set_config(&usb_cdc_dual, NULL)) {
                furi_hal_cdc_set_callbacks(USB_DATA_PORT, &usb_callbacks, &app);
                screen.transport_enabled = true;
                repaint = true;
            }
        }

        const bool linked =
            screen.wifi ? (has_wifi_frame && tick - last_wifi_frame < WIFI_LINK_SECONDS * second) :
                          (screen.transport_enabled &&
                           (furi_hal_cdc_get_ctrl_line_state(USB_DATA_PORT) & CdcCtrlLineDTR));
        repaint = repaint || screen.linked != linked;
        if((!screen.wifi && (flags & QuotaEventUsbDown)) || (screen.linked && !linked)) {
            parser = (QuotaParser){0};
            screen.source_error = screen.has_data;
        }
        screen.linked = linked;

        if(uart || (!screen.wifi && screen.transport_enabled && (flags & QuotaEventUsbRx))) {
            uint8_t data[128];
            const size_t count =
                uart ? furi_stream_buffer_receive(app.uart_stream, data, sizeof(data), 0) :
                       (size_t)furi_hal_cdc_receive(USB_DATA_PORT, data, CDC_DATA_SZ);
            for(size_t i = 0; i < count && (uart || linked); i++) {
                const QuotaMessage message = quota_parse_byte(&parser, data[i], screen.windows);
                if(uart && (message == QuotaMessageError || message == QuotaMessageRead ||
                            message == QuotaMessageDemo)) {
                    has_wifi_frame = true;
                    last_wifi_frame = furi_get_tick();
                    screen.linked = true;
                }
                if(!uart && message == QuotaMessageProbe) {
                    uint8_t reply[] = "CQ1 READY\n";
                    furi_hal_cdc_send(USB_DATA_PORT, reply, sizeof(reply) - 1);
                } else if(message == QuotaMessageError) {
                    screen.source_error = true;
                    repaint = true;
                } else if(message == QuotaMessageRead || message == QuotaMessageDemo) {
                    received_at = furi_get_tick();
                    screen.age_seconds = 0;
                    screen.has_data = true;
                    screen.demo = (message == QuotaMessageDemo);
                    screen.source_error = false;
                    repaint = true;
                }
            }
        }

        const uint32_t now = furi_get_tick();
        if(screen.has_data) {
            const uint32_t age = (now - received_at) / second;
            if(age > screen.age_seconds) screen.age_seconds = age;
        }
        // The LCD needs an update only when its visible text or bars change.
        if(!repaint) {
            char before[24], after[24];
            const char* old_status = link_status(&app.screen, before, sizeof(before));
            const char* new_status = link_status(&screen, after, sizeof(after));
            repaint = strcmp(old_status, new_status) != 0;
            if(screen.details && screen.has_data) {
                for(size_t i = 0; i < 2 && !repaint; ++i) {
                    format_reset(before, sizeof(before), app.screen.windows[i], &app.screen);
                    format_reset(after, sizeof(after), screen.windows[i], &screen);
                    repaint = strcmp(before, after) != 0;
                }
            }
        }
        if(repaint) {
            furi_mutex_acquire(app.screen_mutex, FuriWaitForever);
            app.screen = screen;
            furi_mutex_release(app.screen_mutex);
            view_port_update(view);
        }
    }

    gui_remove_view_port(gui, view);
    view_port_free(view);
    furi_record_close(RECORD_GUI);
    if(screen.wifi)
        stop_uart(uart, expansion);
    else
        stop_usb(cli, screen.transport_enabled);
    furi_stream_buffer_free(app.uart_stream);
    furi_record_close(RECORD_EXPANSION);
    furi_record_close(RECORD_CLI_VCP);
    furi_mutex_free(app.screen_mutex);
    return 0;
}
