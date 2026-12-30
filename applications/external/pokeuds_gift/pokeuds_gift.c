/* PokeUDS Gift: sends a gift pack (.udsp) to the Wi-Fi board, which broadcasts it as a 3DS Mystery Gift. */
#include <dialogs/dialogs.h>
#include <expansion/expansion.h>
#include <furi.h>
#include <furi_hal_serial.h>
#include <furi_hal_serial_control.h>
#include <gui/elements.h>
#include <gui/gui.h>
#include <input/input.h>
#include <notification/notification_messages.h>
#include <power/power_service/power.h>
#include <storage/storage.h>

#include "dex.h"
#include "gift_pack.h"
#include "link_proto.h"

#define PACK_DIR       EXT_PATH("apps_data/pokeuds_gift")
#define PING_MS        1000
#define MISSED_PINGS   4
#define REPLY_MS       500
#define HELLO_TRIES    8
#define HELLO_REPLY_MS 400
#define POWERED_TRIES  12 /* a board that was just switched on has to start first */
#define GATE_SECONDS   5
#define GATE_READ      PACK_DIR "/.warning_read" /* exists once the warning was accepted */

typedef enum {
    ScreenGate,
    ScreenDex,
    ScreenEntry,
    ScreenLoading,
    ScreenSending,
    ScreenError
} Screen;

typedef struct {
    Screen screen;
    PackHeader pack;
    char way[32];
    const char* board; /* the one that answered; NULL while looking for it */
    uint8_t uploaded;
    uint8_t fragment;
    uint32_t sent;
    uint32_t failed;
    uint32_t seconds; /* on the air */
    uint32_t tick; /* animation */
    uint8_t gate_seconds;
    const char* error1;
    const char* error2;
} Model;

typedef struct {
    Model model; /* this and dex are guarded by mutex: the GUI thread draws from them */
    Dex* dex;
    FuriMutex* mutex;
    FuriMessageQueue* input;
    ViewPort* view_port;
    FuriStreamBuffer* rx;
    FuriHalSerialHandle* serial;
    bool powered; /* this app switched the 5V pin on */
    LinkParser parser;
    uint8_t tx[LINK_MAX_PAYLOAD + LINK_OVERHEAD];
    uint8_t mpdu[PACK_MAX_MPDU + 1]; /* index byte, then the frame */
} App;

/* A wrapped present, 19 pixels wide, around this point. */
static void draw_present(Canvas* canvas, int x, int y) {
    canvas_draw_circle(canvas, x - 4, y - 7, 2); /* the bow */
    canvas_draw_circle(canvas, x + 4, y - 7, 2);
    canvas_draw_box(canvas, x - 9, y - 4, 19, 5); /* the lid */
    canvas_draw_box(canvas, x - 8, y + 2, 17, 8);
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_box(canvas, x - 1, y - 4, 3, 14); /* the ribbon */
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_line(canvas, x, y - 6, x, y + 9);
}

/* Radio waves leaving the present to the right. */
static void draw_waves(Canvas* canvas, int x, int y, uint32_t tick) {
    const int shown = (tick / 3) % 4;
    for(int wave = 0; wave < shown; wave++) {
        const int radius = 14 + wave * 5, reach = 5 + wave * 2;
        for(int dy = -reach; dy <= reach; dy++) {
            int dx = radius;
            while(dx * dx + dy * dy > radius * radius)
                dx--;
            canvas_draw_box(canvas, x + dx, y + dy, 2, 1);
        }
    }
}

static void draw_gate(Canvas* canvas, const Model* m) {
    draw_title(canvas, "READ THIS FIRST", 0, false);
    canvas_draw_str(canvas, 3, 23, "Sun, Moon + Ultra need");
    canvas_draw_str(canvas, 3, 33, "v1.2 and the patch in Luma.");
    canvas_draw_str(canvas, 3, 43, "X, Y, Omega + Alpha: no patch");
    if(m->gate_seconds) {
        char line[24];
        snprintf(line, sizeof(line), "Please read... %u", m->gate_seconds);
        canvas_draw_str_aligned(canvas, 64, 61, AlignCenter, AlignBottom, line);
    } else {
        elements_button_left(canvas, "Exit");
        elements_button_center(canvas, "Hold: ready");
    }
}

static void draw_screen(Canvas* canvas, const App* app) {
    const Model* m = &app->model;
    char line[40];

    switch(m->screen) {
    case ScreenGate:
        draw_gate(canvas, m);
        return;
    case ScreenDex:
        dex_draw(canvas, app->dex, m->tick);
        return;
    case ScreenError:
        draw_title(canvas, "Can't send", 0, false);
        canvas_draw_str(canvas, 3, 27, m->error1 ? m->error1 : "");
        canvas_draw_str(canvas, 3, 39, m->error2 ? m->error2 : "");
        elements_button_left(canvas, "Gifts");
        elements_button_center(canvas, "Retry");
        return;
    case ScreenLoading:
        draw_title(canvas, m->pack.title, m->tick, false);
        draw_present(canvas, 15, 31);
        if(m->board) {
            snprintf(line, sizeof(line), "Loading the %s", m->board);
            canvas_draw_str(canvas, 34, 28, line);
        } else {
            canvas_draw_str(canvas, 34, 28, "Finding the board");
        }
        elements_progress_bar(
            canvas, 34, 33, 88, m->pack.frame_count ? (float)m->uploaded / m->pack.frame_count : 0);
        return;
    case ScreenSending: {
        draw_title(canvas, m->pack.title, m->tick, false);
        draw_present(canvas, 11, 31);
        draw_waves(canvas, 11, 31, m->tick);
        canvas_draw_str(canvas, 46, 24, "Mystery Gift");
        canvas_draw_str(canvas, 46, 34, "> Receive Gift");
        if(m->failed) {
            snprintf(line, sizeof(line), "Radio errors: %lu", m->failed);
            canvas_draw_str(canvas, 46, 44, line);
        } else {
            canvas_draw_str(canvas, 46, 44, "> Local Wireless");
        }
        elements_button_left(canvas, "Gifts");
        elements_button_center(canvas, "Stop");
        snprintf(line, sizeof(line), "%lu:%02lu", m->seconds / 60, m->seconds % 60);
        canvas_draw_str_aligned(canvas, 126, 62, AlignRight, AlignBottom, line);
        return;
    }
    case ScreenEntry:
        draw_title(canvas, m->pack.title, m->tick, false);
        draw_present(canvas, 13, 26);
        if(m->pack.species) {
            snprintf(line, sizeof(line), "No. %03u   Card %04u", m->pack.species, m->pack.card);
        } else {
            snprintf(line, sizeof(line), m->pack.card ? "Card %04u" : "No card", m->pack.card);
        }
        canvas_draw_str(canvas, 28, 24, line);
        draw_text(canvas, 28, 34, 98, m->way, m->tick);
        draw_text(canvas, 3, 46, 122, m->pack.where[0] ? m->pack.where : m->pack.game, m->tick);
        elements_button_left(canvas, "Gifts");
        elements_button_center(canvas, "Send");
        return;
    }
}

static void draw(Canvas* canvas, void* context) {
    App* app = context;
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    draw_screen(canvas, app);
    furi_mutex_release(app->mutex);
}

static void on_input(InputEvent* event, void* context) {
    App* app = context;
    furi_message_queue_put(app->input, event, 0);
}

static void on_rx(FuriHalSerialHandle* handle, FuriHalSerialRxEvent event, void* context) {
    App* app = context;
    if(event == FuriHalSerialRxEventData) {
        const uint8_t byte = furi_hal_serial_async_rx(handle);
        furi_stream_buffer_send(app->rx, &byte, 1, 0);
    }
}

#define UPDATE(app, code)                                  \
    do {                                                   \
        furi_mutex_acquire((app)->mutex, FuriWaitForever); \
        Model* m = &(app)->model;                          \
        code;                                              \
        furi_mutex_release((app)->mutex);                  \
        view_port_update((app)->view_port);                \
    } while(0)

static void fail(App* app, const char* one, const char* two) {
    UPDATE(app, m->screen = ScreenError; m->error1 = one; m->error2 = two);
}

static void send(App* app, uint8_t type, const uint8_t* payload, size_t length) {
    const size_t size = link_encode(app->tx, type, payload, length);
    furi_hal_serial_tx(app->serial, app->tx, size);
    furi_hal_serial_tx_wait_complete(app->serial);
}

/* Waits for a message of this type; other messages (and the ESP32's boot text) are skipped. */
static bool wait_for(App* app, uint8_t type, uint32_t timeout_ms) {
    const uint32_t start = furi_get_tick();
    uint8_t byte;
    for(;;) {
        const uint32_t elapsed = furi_get_tick() - start;
        if(elapsed >= furi_ms_to_ticks(timeout_ms)) return false;
        if(furi_stream_buffer_receive(app->rx, &byte, 1, furi_ms_to_ticks(timeout_ms) - elapsed) &&
           link_feed(&app->parser, byte) && app->parser.type == type)
            return true;
    }
}

static bool command(App* app, uint8_t type, const uint8_t* payload, size_t length) {
    for(int i = 0; i < 3; i++) {
        send(app, type, payload, length);
        while(wait_for(app, LINK_ACK, REPLY_MS)) {
            if(app->parser.length < 2 || app->parser.payload[0] != type)
                continue; /* a late answer */
            return app->parser.payload[1] == LINK_OK;
        }
    }
    return false;
}

static bool read_exact(File* file, void* to, size_t length) {
    return storage_file_read(file, to, length) == length;
}

/* Reads the header and checks the whole file's CRC. Leaves the file at the first frame. */
static bool check_pack(App* app, File* file, PackHeader* pack) {
    const uint64_t size = storage_file_size(file);
    if(size < PACK_HEADER_SIZE + 4) return false;
    uint32_t crc = 0;
    uint64_t left = size - 4;
    bool first = true;
    while(left) {
        const size_t want = left < PACK_MAX_MPDU ? (size_t)left : PACK_MAX_MPDU;
        if(!read_exact(file, app->mpdu, want)) return false;
        if(first && !pack_parse_header(app->mpdu, want, pack)) return false;
        first = false;
        crc = pack_crc32(crc, app->mpdu, want);
        left -= want;
    }
    uint8_t stored[4];
    return read_exact(file, stored, 4) && link_get_u32(stored) == crc &&
           storage_file_seek(file, PACK_HEADER_SIZE, true);
}

/* Shows the gift's details; false: an error instead. */
static bool show_entry(App* app, Storage* storage, const char* path) {
    File* file = storage_file_alloc(storage);
    PackHeader pack;
    const bool ok = storage_file_open(file, path, FSAM_READ, FSOM_OPEN_EXISTING) &&
                    check_pack(app, file, &pack);
    storage_file_close(file);
    storage_file_free(file);
    if(ok) {
        UPDATE(app, m->pack = pack; m->tick = 0; m->screen = ScreenEntry);
    } else {
        fail(app, "Not a valid gift pack.", "Make it again on the PC.");
    }
    return ok;
}

static bool hello(App* app, int tries) {
    for(int i = 0; i < tries; i++) {
        send(app, LINK_HELLO, NULL, 0);
        if(wait_for(app, LINK_INFO, HELLO_REPLY_MS)) return true;
    }
    return false;
}

/* Finds the board on pins 13/14, whichever it is; its INFO is left in the parser. */
static bool find_board(App* app) {
    if(hello(app, HELLO_TRIES)) return true;
    if(app->powered) return false;
    /* Many BW16 boards run on the 5V pin, which is off unless USB or an app powers it. */
    Power* power = furi_record_open(RECORD_POWER);
    if(!power_is_otg_enabled(power)) {
        power_enable_otg(power, true);
        app->powered = true;
    }
    furi_record_close(RECORD_POWER);
    return app->powered && hello(app, POWERED_TRIES);
}

/* Loads the pack into the board and starts the broadcast. */
static bool start_gift(App* app, Storage* storage, const char* path) {
    UPDATE(app, m->board = NULL; m->uploaded = 0; m->fragment = 0;
           m->sent = m->failed = m->seconds = 0;
           m->screen = ScreenLoading);
    bool ok = false;
    File* file = storage_file_alloc(storage);
    do {
        PackHeader pack;
        if(!storage_file_open(file, path, FSAM_READ, FSOM_OPEN_EXISTING) ||
           !check_pack(app, file, &pack)) {
            fail(app, "Not a valid gift pack.", "Make it again on the PC.");
            break;
        }
        UPDATE(app, m->pack = pack);

        if(!find_board(app)) {
            fail(app, "Wi-Fi board not answering.", "Unplug it, plug it in, retry.");
            break;
        }
        if(app->parser.length < 1 || app->parser.payload[0] != LINK_PROTO) {
            fail(app, "Board firmware is a", "different version.");
            break;
        }
        const bool bw16 = app->parser.length >= 4 && app->parser.payload[3] == LINK_BOARD_BW16;
        UPDATE(app, m->board = bw16 ? "BW16" : "ESP32");

        uint8_t begin[10] = {pack.channel, pack.frame_count};
        link_put_u32(begin + 2, pack.interval_us);
        link_put_u32(begin + 6, pack.dwell_us);
        if(!command(app, LINK_BEGIN, begin, sizeof(begin))) {
            fail(app, "Board refused the pack.", NULL);
            break;
        }
        bool loaded = true;
        for(uint8_t i = 0; i < pack.frame_count && loaded; i++) {
            uint8_t head[2];
            loaded = read_exact(file, head, 2);
            const size_t length = head[0] | (head[1] << 8);
            loaded = loaded && length >= PACK_MIN_MPDU && length <= PACK_MAX_MPDU;
            app->mpdu[0] = i;
            loaded = loaded && read_exact(file, app->mpdu + 1, length) &&
                     command(app, LINK_FRAME, app->mpdu, length + 1);
            UPDATE(app, m->uploaded = i + 1);
        }
        if(!loaded) {
            fail(app, "Loading the board failed.", "Reseat it and retry.");
            break;
        }
        if(!command(app, LINK_START, NULL, 0)) {
            fail(app, "The radio did not start.", "Press RESET on the board.");
            break;
        }
        UPDATE(app, m->screen = ScreenSending);
        ok = true;
    } while(false);
    storage_file_close(file);
    storage_file_free(file);
    return ok;
}

/* The requirements, until they were accepted once. Only holding OK after the countdown gets past it; false: leave the app. */
static bool run_gate(App* app) {
    const uint32_t start = furi_get_tick();
    furi_message_queue_reset(app->input);
    bool armed = false; /* OK was pressed after the countdown, not held since before it */
    for(;;) {
        const uint32_t passed = (furi_get_tick() - start) / furi_ms_to_ticks(1000);
        const uint8_t left = passed < GATE_SECONDS ? GATE_SECONDS - passed : 0;
        UPDATE(app, m->screen = ScreenGate; m->gate_seconds = left);
        InputEvent event;
        if(furi_message_queue_get(app->input, &event, 100) != FuriStatusOk) continue;
        if((event.key == InputKeyBack || event.key == InputKeyLeft) &&
           event.type == InputTypeShort)
            return false;
        if(event.key != InputKeyOk || left) continue;
        if(event.type == InputTypePress) armed = true;
        if(event.type == InputTypeLong && armed) return true;
    }
}

/* One gift, from its details, until Back is pressed. */
static void
    run_gift(App* app, Storage* storage, NotificationApp* notifications, const char* path) {
    furi_message_queue_reset(app->input);
    show_entry(app, storage, path);
    bool sending = false;
    uint32_t last_ping = 0, began = 0;
    int missed = 0;
    for(;;) {
        InputEvent event;
        UPDATE(app, m->tick++;
               if(sending) m->seconds = (furi_get_tick() - began) / furi_ms_to_ticks(1000));
        if(furi_message_queue_get(app->input, &event, 100) == FuriStatusOk &&
           event.type == InputTypeShort) {
            if(event.key == InputKeyBack || event.key == InputKeyLeft) break;
            if(event.key == InputKeyOk) {
                if(sending) {
                    command(app, LINK_STOP, NULL, 0);
                    sending = false;
                    UPDATE(app, m->screen = ScreenEntry);
                } else {
                    sending = start_gift(app, storage, path);
                    began = furi_get_tick();
                    if(sending) notification_message(notifications, &sequence_success);
                }
                missed = 0;
                furi_message_queue_reset(app->input);
            }
        }
        if(sending && furi_get_tick() - last_ping >= furi_ms_to_ticks(PING_MS)) {
            last_ping = furi_get_tick();
            send(app, LINK_PING, NULL, 0);
            if(wait_for(app, LINK_STATUS, REPLY_MS) && app->parser.length >= 10) {
                const uint8_t* p = app->parser.payload;
                missed = 0;
                if(p[0]) {
                    UPDATE(app, m->fragment = p[1]; m->sent = link_get_u32(p + 2);
                           m->failed = link_get_u32(p + 6));
                    notification_message(notifications, &sequence_blink_cyan_10);
                } else {
                    sending = false;
                    fail(app, "The board restarted.", NULL);
                }
            } else if(++missed >= MISSED_PINGS) {
                sending = false;
                fail(app, "Lost the Wi-Fi board.", NULL);
            }
        }
    }
    if(sending) command(app, LINK_STOP, NULL, 0);
}

/* The browser, until the user leaves it. */
static void run_dex(App* app, Storage* storage, NotificationApp* notifications) {
    FuriString* path = furi_string_alloc();
    furi_message_queue_reset(app->input);
    for(;;) {
        InputEvent event;
        UPDATE(app, m->screen = ScreenDex; m->tick++);
        if(furi_message_queue_get(app->input, &event, 100) != FuriStatusOk) continue;
        DexAction action;
        UPDATE(app, action = dex_input(app->dex, &event);
               if(event.type == InputTypeShort) m->tick = 3);
        if(action == DexExit) break;
        if(action != DexOpen) continue;
        UPDATE(app, dex_path(app->dex, path); strlcpy(m->way, dex_way(app->dex), sizeof(m->way)));
        notification_message(notifications, &sequence_display_backlight_enforce_on);
        run_gift(app, storage, notifications, furi_string_get_cstr(path));
        notification_message(notifications, &sequence_display_backlight_enforce_auto);
        furi_message_queue_reset(app->input);
    }
    furi_string_free(path);
}

static void add_view(App* app, Gui* gui) {
    app->view_port = view_port_alloc();
    view_port_draw_callback_set(app->view_port, draw, app);
    view_port_input_callback_set(app->view_port, on_input, app);
    gui_add_view_port(gui, app->view_port, GuiLayerFullscreen);
}

static void remove_view(App* app, Gui* gui) {
    gui_remove_view_port(gui, app->view_port);
    view_port_free(app->view_port);
}

int32_t pokeuds_gift_app(void* unused) {
    UNUSED(unused);
    Expansion* expansion = furi_record_open(RECORD_EXPANSION);
    expansion_disable(expansion); /* it listens on the same pins */
    DialogsApp* dialogs = furi_record_open(RECORD_DIALOGS);
    FuriHalSerialHandle* serial = furi_hal_serial_control_acquire(FuriHalSerialIdUsart);
    if(serial) {
        App* app = malloc(sizeof(App));
        memset(app, 0, sizeof(*app));
        app->serial = serial;
        app->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
        app->input = furi_message_queue_alloc(8, sizeof(InputEvent));
        app->rx = furi_stream_buffer_alloc(1024, 1);
        furi_hal_serial_init(serial, LINK_BAUD);
        furi_hal_serial_async_rx_start(serial, on_rx, app, false);

        Gui* gui = furi_record_open(RECORD_GUI);
        Storage* storage = furi_record_open(RECORD_STORAGE);
        NotificationApp* notifications = furi_record_open(RECORD_NOTIFICATION);
        storage_simply_mkdir(storage, EXT_PATH("apps_data"));
        storage_simply_mkdir(storage, PACK_DIR);

        app->dex = dex_alloc(storage, PACK_DIR);
        bool ready = storage_file_exists(storage, GATE_READ);
        app->model.screen = ready ? ScreenDex : ScreenGate;
        app->model.gate_seconds = GATE_SECONDS;
        add_view(app, gui);
        if(!ready && run_gate(app)) {
            ready = true;
            File* file = storage_file_alloc(storage);
            storage_file_open(file, GATE_READ, FSAM_WRITE, FSOM_CREATE_ALWAYS);
            storage_file_close(file);
            storage_file_free(file);
        }
        if(ready) run_dex(app, storage, notifications);
        remove_view(app, gui);
        dex_free(app->dex);

        furi_record_close(RECORD_NOTIFICATION);
        furi_record_close(RECORD_STORAGE);
        furi_record_close(RECORD_GUI);
        furi_hal_serial_async_rx_stop(serial);
        furi_hal_serial_deinit(serial);
        furi_hal_serial_control_release(serial);
        if(app->powered) {
            Power* power = furi_record_open(RECORD_POWER);
            power_enable_otg(power, false);
            furi_record_close(RECORD_POWER);
        }
        furi_stream_buffer_free(app->rx);
        furi_message_queue_free(app->input);
        furi_mutex_free(app->mutex);
        free(app);
    } else {
        dialog_message_show_storage_error(dialogs, "The GPIO serial port\nis in use.");
    }
    furi_record_close(RECORD_DIALOGS);
    expansion_enable(expansion);
    furi_record_close(RECORD_EXPANSION);
    return 0;
}
