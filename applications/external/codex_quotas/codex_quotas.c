#include "quota_protocol.h"

#include <cli/cli_vcp.h>
#include <furi.h>
#include <furi_hal_usb.h>
#include <furi_hal_usb_cdc.h>
#include <gui/gui.h>
#include <gui/view_port.h>
#include <stdio.h>

#define USB_DATA_PORT 1
#define STALE_SECONDS 45

enum {
    QuotaEventExit = 1U << 0,
    QuotaEventToggle = 1U << 1,
    QuotaEventUsbRx = 1U << 2,
    QuotaEventUsbDown = 1U << 3,
    QuotaEventPercent = 1U << 4,
    QuotaEventLanguage = 1U << 5,
};

typedef struct {
    QuotaWindow windows[2];
    uint32_t age_seconds;
    bool details;
    bool show_used;
    bool french;
    bool usb_enabled;
    bool linked;
    bool has_data;
    bool demo;
    bool source_error;
} QuotaScreen;

typedef struct {
    FuriThreadId thread;
    FuriMutex* screen_mutex;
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

static const char* link_status(const QuotaScreen* screen) {
    const bool french = screen->french;
    const char* last_reading = localized(french, "Last reading", "Derniere lecture");
    if(!screen->usb_enabled) return localized(french, "Waiting for USB", "Attente USB");
    if(screen->has_data && screen->demo) {
        if(screen->linked && screen->age_seconds <= STALE_SECONDS) {
            return localized(french, "Demo mode", "Mode demo");
        }
        return localized(french, "Demo offline", "Demo hors ligne");
    }
    if(!screen->linked) {
        return screen->has_data ? localized(french, "Offline", "Hors ligne") :
                                  localized(french, "Connect to PC", "Branche le PC");
    }
    if(screen->source_error)
        return screen->has_data ? last_reading : localized(french, "Check PC", "Voir le PC");
    if(!screen->has_data) return localized(french, "Waiting for relay", "Attente du relais");
    if(screen->age_seconds > STALE_SECONDS) return last_reading;
    if(screen->windows[0].used_percent < 0 && screen->windows[1].used_percent < 0) {
        return localized(french, "Quotas unavailable", "Quotas absents");
    }
    return localized(french, "Live", "En direct");
}

static void draw_screen(Canvas* canvas, void* context) {
    QuotaApp* app = context;
    furi_mutex_acquire(app->screen_mutex, FuriWaitForever);
    const QuotaScreen screen = app->screen;
    furi_mutex_release(app->screen_mutex);

    canvas_clear(canvas);
    canvas_draw_box(canvas, 0, 0, 128, 13);
    canvas_set_color(canvas, ColorWhite);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(
        canvas,
        4,
        10,
        screen.details ? localized(screen.french, "Time to reset", "Avant le reset") :
                         "Codex / Work");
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
    canvas_draw_str(canvas, 4, 63, link_status(&screen));
    canvas_draw_str_aligned(
        canvas, 124, 63, AlignRight, AlignBottom, screen.details ? "OK Quotas" : "OK Reset");
}

static void input_callback(InputEvent* event, void* context) {
    QuotaApp* app = context;
    if(event->type == InputTypeShort && event->key == InputKeyOk) {
        furi_thread_flags_set(app->thread, QuotaEventToggle);
    } else if(event->type == InputTypeLong && event->key == InputKeyOk) {
        furi_thread_flags_set(app->thread, QuotaEventLanguage);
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

int32_t codex_quotas_app(void* context) {
    UNUSED(context);
    QuotaApp app = {
        .thread = furi_thread_get_current_id(),
        .screen_mutex = furi_mutex_alloc(FuriMutexTypeNormal),
    };
    QuotaScreen screen = {.windows = {{-1, -1}, {-1, -1}}};
    CliVcp* cli = furi_record_open(RECORD_CLI_VCP);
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
    uint32_t last_paint = furi_get_tick();
    const uint32_t second = furi_kernel_get_tick_frequency();
    uint32_t last_usb_attempt = last_paint - second;
    const uint32_t events = QuotaEventExit | QuotaEventToggle | QuotaEventUsbRx |
                            QuotaEventUsbDown | QuotaEventPercent | QuotaEventLanguage;

    while(true) {
        const uint32_t result =
            furi_thread_flags_wait(events, FuriFlagWaitAny, furi_ms_to_ticks(200));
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
        if(!screen.usb_enabled && tick - last_usb_attempt >= second) {
            last_usb_attempt = tick;
            if(furi_hal_usb_set_config(&usb_cdc_dual, NULL)) {
                furi_hal_cdc_set_callbacks(USB_DATA_PORT, &usb_callbacks, &app);
                screen.usb_enabled = true;
                repaint = true;
            }
        }

        const bool linked = screen.usb_enabled &&
                            (furi_hal_cdc_get_ctrl_line_state(USB_DATA_PORT) & CdcCtrlLineDTR);
        repaint = repaint || screen.linked != linked;
        if((flags & QuotaEventUsbDown) || (screen.linked && !linked)) {
            parser = (QuotaParser){0};
            screen.source_error = screen.has_data;
        }
        screen.linked = linked;

        if(screen.usb_enabled && (flags & QuotaEventUsbRx)) {
            uint8_t data[CDC_DATA_SZ];
            const size_t count = furi_hal_cdc_receive(USB_DATA_PORT, data, sizeof(data));
            for(size_t i = 0; i < count && linked; i++) {
                const QuotaMessage message = quota_parse_byte(&parser, data[i], screen.windows);
                if(message == QuotaMessageProbe) {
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
        if(repaint || now - last_paint >= second) {
            furi_mutex_acquire(app.screen_mutex, FuriWaitForever);
            app.screen = screen;
            furi_mutex_release(app.screen_mutex);
            view_port_update(view);
            last_paint = now;
        }
    }

    gui_remove_view_port(gui, view);
    view_port_free(view);
    furi_record_close(RECORD_GUI);
    if(screen.usb_enabled) {
        furi_hal_cdc_set_callbacks(USB_DATA_PORT, NULL, NULL);
    }
    furi_hal_usb_set_config(&usb_cdc_single, NULL);
    cli_vcp_enable(cli);
    furi_record_close(RECORD_CLI_VCP);
    furi_mutex_free(app.screen_mutex);
    return 0;
}
