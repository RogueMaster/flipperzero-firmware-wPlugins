#include "fliptok_live_chat.h"
#include "helpers/ble_serial.h"
#include <furi_hal_usb_cdc.h>

static const NotificationSequence sequence_new_message = {
    &message_green_255,
    &message_note_a4,
    &message_delay_50,
    &message_sound_off,
    &message_do_not_reset,
    NULL,
};

static const NotificationSequence sequence_new_gift = {
    &message_red_255,
    &message_do_not_reset,
    NULL,
};

static const NotificationSequence sequence_new_follow = {
    &message_blue_255,
    &message_do_not_reset,
    NULL,
};

static const NotificationSequence sequence_new_like = {
    &message_blue_255,
    &message_do_not_reset,
    NULL,
};

static void msg_buffer_push(MessageBuffer* buf, const TikTokMessage* msg) {
    buf->items[buf->head] = *msg;
    buf->head = (buf->head + 1) % MAX_MESSAGES;
    if(buf->count < MAX_MESSAGES) {
        buf->count++;
    }
    if(buf->follow_live) {
        buf->scroll = 0;
        buf->page = 0;
        buf->unread = 0;
    } else {
        if(buf->scroll < (int8_t)(buf->count - 1))
            buf->scroll++;
        else
            buf->page = 0;
        if(buf->unread < 99) buf->unread++;
    }
}

static const TikTokMessage* msg_buffer_get(const MessageBuffer* buf, uint8_t from_newest) {
    if(from_newest >= buf->count) return NULL;
    int8_t idx = (int8_t)buf->head - 1 - (int8_t)from_newest;
    while(idx < 0)
        idx += MAX_MESSAGES;
    return &buf->items[idx % MAX_MESSAGES];
}

// Pixel widths come from the actual font, so wide letters never cross the edge.
#define CHAT_WIDTH 120
#define BODY_LINES 3

typedef struct {
    uint8_t start[MESSAGE_LEN];
    uint8_t length[MESSAGE_LEN];
    uint8_t count;
} TextLayout;

static void layout_text(Canvas* canvas, const char* text, TextLayout* layout) {
    memset(layout, 0, sizeof(*layout));
    size_t pos = 0;
    while(text[pos] && layout->count < MESSAGE_LEN) {
        while(text[pos] == ' ')
            pos++;
        if(!text[pos]) break;
        size_t start = pos;
        size_t end = pos;
        size_t last_space = pos;
        size_t width = 0;
        while(text[end]) {
            size_t glyph = canvas_glyph_width(canvas, text[end]);
            if(width + glyph > CHAT_WIDTH) break;
            if(text[end] == ' ') last_space = end;
            width += glyph;
            end++;
        }
        if(end == start) end++;
        if(text[end] && last_space > start) end = last_space;
        layout->start[layout->count] = start;
        layout->length[layout->count++] = end - start;
        pos = end;
    }
    if(layout->count == 0) layout->count = 1;
}

static void draw_header(Canvas* canvas, const TikTokApp* app, const char* status) {
    canvas_clear(canvas);
    canvas_draw_box(canvas, 0, 0, 128, 10);
    canvas_set_color(canvas, ColorWhite);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, 3, 8, "FLIPTOK");
    canvas_draw_str(canvas, 51, 8, app->use_usb ? "USB" : "BT");
    canvas_draw_str_aligned(canvas, 125, 8, AlignRight, AlignBottom, status);
    canvas_set_color(canvas, ColorBlack);
}

static void draw_splash_screen(Canvas* canvas) {
    canvas_clear(canvas);
    canvas_draw_rframe(canvas, 7, 17, 31, 24, 4);
    canvas_draw_line(canvas, 13, 41, 13, 46);
    canvas_draw_line(canvas, 13, 46, 20, 41);
    for(uint8_t x = 15; x <= 31; x += 8)
        canvas_draw_box(canvas, x, 27, 3, 3);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 47, 28, "FlipTok Live");
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, 48, 40, "Czat pod reka");
    canvas_draw_str_aligned(canvas, 64, 60, AlignCenter, AlignBottom, "Dr.Mosfet");
}

static void draw_waiting_screen(Canvas* canvas, const TikTokApp* app) {
    draw_header(canvas, app, "GOTOWY");
    canvas_draw_rframe(canvas, 53, 17, 22, 15, 3);
    canvas_draw_line(canvas, 59, 32, 59, 36);
    canvas_draw_line(canvas, 59, 36, 65, 32);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 64, 46, AlignCenter, AlignBottom, "Czekam na czat");
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 64, 61, AlignCenter, AlignBottom, "Wybierz START na PC");
}

static void draw_lost_screen(Canvas* canvas, const TikTokApp* app) {
    draw_header(canvas, app, "BRAK PC");
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 64, 32, AlignCenter, AlignBottom, "Brak polaczenia");
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(
        canvas, 64, 47, AlignCenter, AlignBottom, "Sprawdz kabel i program PC");
    canvas_draw_str_aligned(
        canvas, 64, 61, AlignCenter, AlignBottom, "Czekam na ponowne polaczenie");
}

static void draw_transport_menu(Canvas* canvas, const TikTokApp* app) {
    draw_header(canvas, app, "POLACZ");
    for(uint8_t i = 0; i < 2; ++i) {
        uint8_t y = 14 + i * 18;
        bool selected = app->use_usb == (i == 0);
        if(selected) {
            canvas_draw_rbox(canvas, 3, y, 122, 16, 3);
            canvas_set_color(canvas, ColorWhite);
        } else {
            canvas_draw_rframe(canvas, 3, y, 122, 16, 3);
        }
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str(canvas, 9, y + 11, i == 0 ? "USB" : "Bluetooth");
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(
            canvas, 118, y + 11, AlignRight, AlignBottom, i == 0 ? "kabel" : "bez kabla");
        canvas_set_color(canvas, ColorBlack);
    }
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, 4, 62, "GORA/DOL");
    canvas_draw_str_aligned(canvas, 124, 62, AlignRight, AlignBottom, "OK: WYBIERZ");
}

static void draw_chat_view(Canvas* canvas, TikTokApp* app) {
    furi_mutex_acquire(app->messages_mutex, FuriWaitForever);
    MessageBuffer* buf = &app->msgs;
    char status[20];
    if(buf->follow_live) {
        snprintf(status, sizeof(status), "LIVE");
    } else {
        snprintf(status, sizeof(status), "HIST %u/%u", buf->count - buf->scroll, buf->count);
    }
    draw_header(canvas, app, status);
    if(buf->count == 0) {
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(canvas, 64, 34, AlignCenter, AlignBottom, "Polaczono z PC");
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, 64, 48, AlignCenter, AlignBottom, "Czekam na wiadomosc");
        furi_mutex_release(app->messages_mutex);
        return;
    }

    const TikTokMessage* msg = msg_buffer_get(buf, buf->scroll);
    furi_assert(msg);
    canvas_set_font(canvas, FontPrimary);
    char username[USERNAME_LEN + 5];
    snprintf(username, sizeof(username), "@%s", msg->username);
    // Ellipsis applies only to a long nickname. Message content is always paged.
    if(canvas_string_width(canvas, username) > CHAT_WIDTH) {
        size_t length = strlen(username);
        while(length > 1) {
            username[--length] = 0;
            if(canvas_string_width(canvas, username) + canvas_string_width(canvas, "...") <=
               CHAT_WIDTH)
                break;
        }
        memcpy(username + length, "...", 4);
    }
    canvas_draw_str(canvas, 4, 21, username);
    canvas_draw_line(canvas, 4, 24, 123, 24);

    TextLayout layout;
    layout_text(canvas, msg->message, &layout);
    uint8_t pages = (layout.count + BODY_LINES - 1) / BODY_LINES;
    if(buf->page >= pages) buf->page = pages - 1;
    for(uint8_t row = 0; row < BODY_LINES; ++row) {
        uint8_t index = buf->page * BODY_LINES + row;
        if(index >= layout.count) break;
        char line[MESSAGE_LEN];
        memcpy(line, msg->message + layout.start[index], layout.length[index]);
        line[layout.length[index]] = 0;
        canvas_draw_str(canvas, 4, 34 + row * 10, line);
    }
    canvas_draw_line(canvas, 4, 57, 123, 57);
    canvas_set_font(canvas, FontSecondary);
    char footer[24];
    if(buf->unread)
        snprintf(footer, sizeof(footer), "OK: LIVE +%u", buf->unread);
    else
        snprintf(footer, sizeof(footer), "OK: LIVE");
    canvas_draw_str(canvas, 4, 64, footer);
    if(pages > 1)
        snprintf(
            footer,
            sizeof(footer),
            "%s %u/%u %s",
            buf->page ? "<" : " ",
            buf->page + 1,
            pages,
            buf->page + 1 < pages ? ">" : " ");
    else
        snprintf(footer, sizeof(footer), "GORA/DOL");
    canvas_draw_str_aligned(canvas, 124, 64, AlignRight, AlignBottom, footer);
    furi_mutex_release(app->messages_mutex);
}

static void render_callback(Canvas* canvas, void* ctx) {
    furi_assert(ctx);
    TikTokApp* app = ctx;

    if(app->show_splash) {
        draw_splash_screen(canvas);
        return;
    }

    if(app->choosing_transport) {
        draw_transport_menu(canvas, app);
        return;
    }

    switch(app->bt_state) {
    case BtStateWaiting:
        draw_waiting_screen(canvas, app);
        break;
    case BtStateLost:
        draw_lost_screen(canvas, app);
        break;
    case BtStateReceiving:
        draw_chat_view(canvas, app);
        break;
    default:
        draw_waiting_screen(canvas, app);
        break;
    }
}

static void input_callback(InputEvent* input_event, void* ctx) {
    furi_assert(ctx);
    FuriMessageQueue* event_queue = ctx;
    furi_message_queue_put(event_queue, input_event, FuriWaitForever);
}

static uint16_t bt_serial_callback(SerialServiceEvent event, void* ctx) {
    furi_assert(ctx);
    TikTokApp* app = ctx;

    if(event.event == SerialServiceEventTypeDataReceived) {
        FURI_LOG_D(
            TAG, "Data received. Size: %u (expected: %u)", event.data.size, sizeof(TikTokMessage));

        if(event.data.size == sizeof(TikTokMessage)) {
            TikTokMessage msg;
            memcpy(&msg, event.data.buffer, sizeof(TikTokMessage));

            msg.username[USERNAME_LEN - 1] = '\0';
            msg.message[MESSAGE_LEN - 1] = '\0';

            for(char* p = msg.username; *p; p++) {
                if((unsigned char)*p < 0x20 || (unsigned char)*p > 0x7E) *p = '?';
            }
            for(char* p = msg.message; *p; p++) {
                if((unsigned char)*p < 0x20 || (unsigned char)*p > 0x7E) *p = '?';
            }

            app->bt_state = BtStateReceiving;
            app->last_packet = furi_hal_rtc_get_timestamp();

            notification_message(app->notification, &sequence_display_backlight_on);

            furi_mutex_acquire(app->messages_mutex, FuriWaitForever);
            switch(msg.type) {
            case TikTokMsgTypeGift:
                notification_message(app->notification, &sequence_new_gift);
                break;
            case TikTokMsgTypeLike:
                notification_message(app->notification, &sequence_new_like);
                break;
            case TikTokMsgTypeFollow:
                notification_message(app->notification, &sequence_new_follow);
                msg_buffer_push(&app->msgs, &msg);
                break;
            default:
            case TikTokMsgTypeChat:
                notification_message(app->notification, &sequence_new_message);
                msg_buffer_push(&app->msgs, &msg);
                break;
            }

            furi_mutex_release(app->messages_mutex);
            FURI_LOG_I(TAG, "Msg [%u] %s: %s", msg.type, msg.username, msg.message);
        }
    }

    return 0;
}

// CDC callbacks never touch the GUI or perform blocking work.
static void usb_rx_ready(void* context) {
    UNUSED(context);
}

static CdcCallbacks fliptok_cdc_callbacks = {.rx_ep_callback = usb_rx_ready};

static int hex_digit(char c) {
    if(c >= '0' && c <= '9') return c - '0';
    if(c >= 'a' && c <= 'f') return c - 'a' + 10;
    if(c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static void usb_handle_line(TikTokApp* app, const char* line, size_t length) {
    if(length == 3 && memcmp(line, "FT?", 3) == 0) {
        app->bt_state = BtStateReceiving;
        app->last_packet = furi_hal_rtc_get_timestamp();
        furi_hal_cdc_send(1, (uint8_t*)"FTOK\n", 5);
        return;
    }
#ifdef FLIPTOK_SCREENSHOT_QA
    if(length == 7 && memcmp(line, "FTKEY:", 6) == 0 && line[6] >= '0' && line[6] <= '5') {
        InputEvent event = {.key = (InputKey)(line[6] - '0'), .type = InputTypeShort};
        furi_message_queue_put(app->event_queue, &event, 0);
        furi_hal_cdc_send(1, (uint8_t*)"FTOK\n", 5);
        return;
    }
    if(length == 7 && memcmp(line, "FTSTATE", 7) == 0) {
        char state[64];
        int count = snprintf(
            state,
            sizeof(state),
            "page=%u scroll=%d live=%u\n",
            app->msgs.page,
            app->msgs.scroll,
            app->msgs.follow_live);
        furi_hal_cdc_send(1, (uint8_t*)state, count);
        return;
    }
#endif
    if(length == 6 && memcmp(line, "FTEXIT", 6) == 0) {
        InputEvent event = {.key = InputKeyBack, .type = InputTypeShort};
        furi_message_queue_put(app->event_queue, &event, 0);
        return;
    }
    if(length != 3 + TIKTOK_PACKET_SIZE * 2 || memcmp(line, "FT:", 3) != 0) return;
    TikTokMessage msg;
    uint8_t* data = (uint8_t*)&msg;
    for(size_t i = 0; i < sizeof(msg); ++i) {
        int hi = hex_digit(line[3 + 2 * i]);
        int lo = hex_digit(line[4 + 2 * i]);
        if(hi < 0 || lo < 0) return;
        data[i] = (hi << 4) | lo;
    }
    if(msg.type > TikTokMsgTypeFollow) return;
    SerialServiceEvent event = {.event = SerialServiceEventTypeDataReceived};
    event.data.buffer = data;
    event.data.size = sizeof(msg);
    bt_serial_callback(event, app);
    furi_hal_cdc_send(1, (uint8_t*)"FTOK\n", 5);
}

#ifdef FLIPTOK_SCREENSHOT_QA
static void
    qa_capture_frame(uint8_t* data, size_t size, CanvasOrientation orientation, void* context) {
    UNUSED(orientation);
    TikTokApp* app = context;
    memcpy(app->qa_frame, data, MIN(size, sizeof(app->qa_frame)));
}
#endif

static TikTokApp* fliptok_live_chat_alloc() {
    TikTokApp* app = malloc(sizeof(TikTokApp));

    app->view_port = view_port_alloc();
    app->event_queue = furi_message_queue_alloc(8, sizeof(InputEvent));
    app->notification = furi_record_open(RECORD_NOTIFICATION);
    app->gui = furi_record_open(RECORD_GUI);
    app->bt = NULL;
    app->use_usb = true;
    app->choosing_transport = true;

    memset(&app->msgs, 0, sizeof(MessageBuffer));
    app->msgs.follow_live = true;
    app->messages_mutex = furi_mutex_alloc(FuriMutexTypeNormal);

    app->bt_state = BtStateWaiting;
    app->scene = SceneSplash;
    app->show_splash = true;
    app->last_packet = 0;
    app->ble_serial_profile = NULL;

    gui_add_view_port(app->gui, app->view_port, GuiLayerFullscreen);
    view_port_draw_callback_set(app->view_port, render_callback, app);
    view_port_input_callback_set(app->view_port, input_callback, app->event_queue);
#ifdef FLIPTOK_SCREENSHOT_QA
    gui_add_framebuffer_callback(app->gui, qa_capture_frame, app);
#endif

    return app;
}

static void fliptok_live_chat_free(TikTokApp* app) {
#ifdef FLIPTOK_SCREENSHOT_QA
    gui_remove_framebuffer_callback(app->gui, qa_capture_frame, app);
    Storage* storage = furi_record_open(RECORD_STORAGE);
    storage_common_mkdir(storage, APP_DATA_PATH(""));
    File* file = storage_file_alloc(storage);
    if(storage_file_open(file, APP_DATA_PATH("screen.bin"), FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        storage_file_write(file, app->qa_frame, sizeof(app->qa_frame));
    }
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
#endif
    gui_remove_view_port(app->gui, app->view_port);
    view_port_free(app->view_port);
    furi_message_queue_free(app->event_queue);
    furi_mutex_free(app->messages_mutex);
    furi_record_close(RECORD_NOTIFICATION);
    furi_record_close(RECORD_GUI);
    if(app->bt) furi_record_close(RECORD_BT);
    free(app);
}

int32_t fliptok_live_chat_app(void* p) {
    UNUSED(p);
    TikTokApp* app = fliptok_live_chat_alloc();

    view_port_update(app->view_port);
    furi_delay_ms(2500);
    app->show_splash = false;
    app->scene = SceneChat;

    InputEvent choice;
    while(app->choosing_transport) {
        view_port_update(app->view_port);
        if(furi_message_queue_get(app->event_queue, &choice, 100) != FuriStatusOk) continue;
        if(choice.type != InputTypeShort) continue;
        if(choice.key == InputKeyBack) {
            fliptok_live_chat_free(app);
            return 0;
        }
        if(choice.key == InputKeyUp || choice.key == InputKeyDown) app->use_usb = !app->use_usb;
        if(choice.key == InputKeyOk) app->choosing_transport = false;
    }
    FuriHalUsbInterface* previous_usb = NULL;
    if(app->use_usb) {
        previous_usb = furi_hal_usb_get_config();
        if(!furi_hal_usb_set_config(&usb_cdc_dual, NULL)) {
            fliptok_live_chat_free(app);
            return 1;
        }
        furi_hal_cdc_set_callbacks(1, &fliptok_cdc_callbacks, app);
    } else {
        app->bt = furi_record_open(RECORD_BT);
        bt_disconnect(app->bt);
        furi_delay_ms(200);
        bt_keys_storage_set_storage_path(app->bt, APP_DATA_PATH(".bt_fliptok.keys"));

        BleProfileSerialParams params = {
            .device_name_prefix = "FlipTok",
            .mac_xor = 0x0007,
        };

        app->ble_serial_profile = bt_profile_start(app->bt, ble_profile_serial, &params);
        furi_check(app->ble_serial_profile);

        ble_profile_serial_set_event_callback(
            app->ble_serial_profile, BT_SERIAL_BUFFER_SIZE, bt_serial_callback, app);

        furi_hal_bt_start_advertising();
        app->bt_state = BtStateWaiting;

        FURI_LOG_I(TAG, "BLE advertising started, device name prefix: FlipTok");
    }
    char usb_line[3 + TIKTOK_PACKET_SIZE * 2 + 1];
    size_t usb_used = 0;
    bool usb_discard = false;

    InputEvent event;
    uint32_t last_render = 0;

    while(true) {
        if(app->use_usb) {
            uint8_t bytes[CDC_DATA_SZ];
            int32_t count = furi_hal_cdc_receive(1, bytes, sizeof(bytes));
            for(int32_t i = 0; i < count; ++i) {
                if(bytes[i] == '\n') {
                    usb_line[usb_used] = 0;
                    if(!usb_discard) usb_handle_line(app, usb_line, usb_used);
                    usb_used = 0;
                    usb_discard = false;
                } else if(bytes[i] != '\r') {
                    if(usb_used < sizeof(usb_line) - 1)
                        usb_line[usb_used++] = bytes[i];
                    else
                        usb_discard = true;
                }
            }
        }
        if(furi_message_queue_get(app->event_queue, &event, 20) == FuriStatusOk) {
            if(event.type == InputTypeShort || event.type == InputTypeRepeat) {
                if(event.key == InputKeyBack) {
                    break;
                }

                if(app->bt_state == BtStateReceiving && app->msgs.count > 0) {
                    furi_mutex_acquire(app->messages_mutex, FuriWaitForever);
                    if(event.key == InputKeyUp) {
                        app->msgs.follow_live = false;
                        if(app->msgs.scroll < (int8_t)(app->msgs.count - 1)) app->msgs.scroll++;
                        app->msgs.page = 0;
                    } else if(event.key == InputKeyDown) {
                        app->msgs.follow_live = false;
                        if(app->msgs.scroll > 0) app->msgs.scroll--;
                        app->msgs.page = 0;
                    } else if(event.key == InputKeyLeft || event.key == InputKeyRight) {
                        app->msgs.follow_live = false;
                        if(event.key == InputKeyLeft && app->msgs.page > 0) app->msgs.page--;
                        if(event.key == InputKeyRight && app->msgs.page < MESSAGE_LEN - 1)
                            app->msgs.page++;
                    } else if(event.key == InputKeyOk) {
                        app->msgs.follow_live = true;
                        app->msgs.scroll = 0;
                        app->msgs.page = 0;
                        app->msgs.unread = 0;
                    }
                    furi_mutex_release(app->messages_mutex);
                }
            }
        }

        if(app->bt_state == BtStateReceiving) {
            if((furi_hal_rtc_get_timestamp() - app->last_packet) > 90) {
                app->bt_state = BtStateLost;
                FURI_LOG_W(TAG, "No data for 90s, connection probably lost");
            }
        }

        uint32_t now = furi_get_tick();
        if(now - last_render >= 100) {
            view_port_update(app->view_port);
            last_render = now;
        }
    }

    if(app->use_usb) {
        furi_hal_cdc_set_callbacks(1, NULL, NULL);
        furi_hal_usb_set_config(previous_usb, NULL);
    } else {
        ble_profile_serial_set_event_callback(app->ble_serial_profile, 0, NULL, NULL);
        bt_disconnect(app->bt);
        furi_delay_ms(200);
        bt_keys_storage_set_default_path(app->bt);
        furi_check(bt_profile_restore_default(app->bt));
    }
    fliptok_live_chat_free(app);

    FURI_LOG_I(TAG, "FlipTok Live closed");
    return 0;
}
