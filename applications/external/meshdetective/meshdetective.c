/* Mesh Detective: receive-only MeshCore monitor for EU 869.618 MHz / SF8 / BW 62.5. */
#include "app.h"
#include "channels.h"
#include "keyboard.h"
#include "lora.h"
#include "mesh.h"
#include "radio.h"
#include "sdlog.h"
#include "splash.h"
#include "ui.h"

#include <furi_hal.h>
#include <gui/gui.h>
#include <storage/storage.h>

/* the rest of a preamble, sync word and header */
#define FIRST_LOOK_US (42 * LORA_SYMBOL_US)

/* Leave this much memory for the rest of the system, but always keep a few messages. */
#define MEMORY_RESERVE (16 * 1024)
#define CHAT_KEEP      20

/* ---- lists ---- */

/* Make room at the front of a list; returns the new count. */
static size_t push_front(void* list, size_t item, size_t count, size_t max) {
    if(count < max) count++;
    memmove((uint8_t*)list + item, list, item * (count - 1));
    memset(list, 0, item);
    return count;
}

static void add_node(App* app, const MeshPacket* mesh, int8_t rssi) {
    size_t i = 0;
    while(i < app->node_count && memcmp(app->nodes[i].key, mesh->key, sizeof(mesh->key)))
        i++;
    if(i < app->node_count) { /* known: remove, then add again as the newest */
        app->node_count--;
        memmove(&app->nodes[i], &app->nodes[i + 1], sizeof(Node) * (app->node_count - i));
    }
    app->node_count = push_front(app->nodes, sizeof(Node), app->node_count, NODES_MAX);
    Node* n = &app->nodes[0];
    memcpy(n->key, mesh->key, sizeof(n->key));
    n->type = mesh->node_type;
    n->hops = mesh->hops;
    n->rssi = rssi;
    n->tick = furi_get_tick();
    if(mesh->text[0]) {
        mesh_ascii(mesh->text, n->name, sizeof(n->name));
    } else {
        const uint8_t* k = n->key;
        snprintf(n->name, sizeof(n->name), "%02x%02x%02x%02x", k[0], k[1], k[2], k[3]);
    }
}

/* Called with the mutex held. */
static void add_message(App* app, const MeshPacket* mesh, int8_t rssi, const DateTime* now) {
    /* long messages can use up the memory before the list is full */
    while(app->chat.count > CHAT_KEEP && memmgr_heap_get_max_free_block() < MEMORY_RESERVE)
        chat_drop(&app->chat);
    chat_add(&app->chat, mesh, rssi, now->hour, now->minute);
}

/* ---- receiving ---- */

static void handle_packet(
    App* app,
    Storage* storage,
    LoraStatus status,
    const LoraPacket* lora,
    int8_t rssi) {
    DateTime now;
    furi_hal_rtc_get_datetime(&now);
    MeshPacket* mesh = malloc(sizeof(MeshPacket));
    bool parsed = status == LoraOk &&
                  mesh_parse(lora->data, lora->len, app->channels, app->channel_count, mesh);
    bool logged = sdlog_packet(storage, &now, rssi, status, lora, parsed ? mesh : NULL);

    furi_mutex_acquire(app->mutex, FuriWaitForever);
    app->log_ok = logged;
    if(status == LoraOk) app->total_ok++;
    if(status == LoraBadCrc) app->total_bad++;
    if(status == LoraNone) app->total_none++;
    if(status != LoraNone) {
        app->packet_count =
            push_front(app->packets, sizeof(PacketRow), app->packet_count, PACKETS_MAX);
        PacketRow* row = &app->packets[0];
        row->hour = now.hour;
        row->minute = now.minute;
        row->rssi = rssi;
        if(parsed) {
            row->hops = mesh->hops;
            char* label = row->label;
            if(mesh->type == MeshAdvert && mesh->text[0]) {
                *label++ = '*'; /* an advert shows the node name */
                mesh_ascii(mesh->text, label, sizeof(row->label) - 1);
            } else if(mesh->channel) { /* a message we could read shows its channel */
                mesh_ascii(mesh->channel->name, label, sizeof(row->label));
            } else {
                snprintf(label, sizeof(row->label), "%s", mesh_type_name(mesh->type));
            }
        } else {
            snprintf(
                row->label, sizeof(row->label), status == LoraOk ? "Not MeshCore" : "Bad CRC");
        }
        if(app->scroll[PagePackets] && app->scroll[PagePackets] + UI_ROWS < app->packet_count)
            app->scroll[PagePackets]++;
    }
    if(parsed && mesh->type == MeshAdvert && mesh->has_key) add_node(app, mesh, rssi);
    if(parsed && mesh->channel && mesh->text[0]) add_message(app, mesh, rssi, &now);
    furi_mutex_release(app->mutex);
    free(mesh);
}

/* Look at the running capture; returns true while a packet is coming in. */
static bool
    poll_capture(App* app, Storage* storage, Radio* radio, LoraPacket* lora, uint32_t* need_us) {
    RadioCapture cap;
    if(!radio_capture_get(radio, &cap)) return false;
    if(cap.duration_us < *need_us && !cap.full) return true;

    LoraStatus status = lora_decode(cap.pulses, cap.count, lora);
    if(status == LoraNeedMore) {
        *need_us = lora->need_us;
        if(!cap.full) return true;
        status = LoraNone;
        lora->len = 0;
    }
    if(app->save_raw) {
        DateTime now;
        furi_hal_rtc_get_datetime(&now);
        bool ok = sdlog_capture(storage, &now, cap.pulses, cap.count);
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        if(ok) app->saved++;
        furi_mutex_release(app->mutex);
    }
    radio_capture_release(radio); /* listen again before the slow SD write */
    *need_us = FIRST_LOOK_US;
    handle_packet(app, storage, status, lora, (int8_t)cap.rssi);
    return false;
}

/* ---- app ---- */

/* Close the keyboard and add what was typed. Call without the mutex. */
static void finish_typing(App* app, Storage* storage, Keyboard* keyboard) {
    const char* name = keyboard_close(keyboard);
    if(!name) return; /* cancelled */
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    if(channels_add(app, name)) {
        app->channel_row = app->channel_count; /* select the new one */
        app->channels_ok = channels_save(app, storage);
    }
    furi_mutex_release(app->mutex);
}

static void remove_channel(App* app, Storage* storage) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    if(!strcmp(app->chat.view, app->channels[app->channel_row - 1].name))
        chat_open(&app->chat, "");
    channels_remove(app, app->channel_row - 1);
    if(app->channel_row > app->channel_count) app->channel_row = app->channel_count;
    app->channels_ok = channels_save(app, storage);
    furi_mutex_release(app->mutex);
}

static void input_callback(InputEvent* event, void* context) {
    furi_message_queue_put(context, event, 0);
}

int32_t meshdetective_app(void* p) {
    UNUSED(p);
    App* app = malloc(sizeof(App));
    memset(app, 0, sizeof(App));
    app->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    app->rssi = -127.0f;
    app->log_ok = true;
    app->channels_ok = true;
    app->splash = true;
    app->splash_start = furi_get_tick();

    FuriMessageQueue* input = furi_message_queue_alloc(8, sizeof(InputEvent));
    ViewPort* view_port = view_port_alloc();
    view_port_draw_callback_set(view_port, ui_draw, app);
    view_port_input_callback_set(view_port, input_callback, input);
    Gui* gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(gui, view_port, GuiLayerFullscreen);
    Storage* storage = furi_record_open(RECORD_STORAGE);
    storage_simply_mkdir(storage, STORAGE_APP_DATA_PATH_PREFIX);
    channels_load(app, storage);
    Keyboard* keyboard = keyboard_alloc(app, gui);

    LoraPacket* lora = malloc(sizeof(LoraPacket));
    uint32_t need_us = FIRST_LOOK_US;
    Radio* radio = radio_start();

    bool running = true;
    while(running) {
        /* The radio already listens during the start-up animation; any key skips it. */
        if(app->splash && furi_get_tick() - app->splash_start >= furi_ms_to_ticks(SPLASH_MS))
            app->splash = false;
        InputEvent event;
        uint32_t wait = furi_ms_to_ticks(app->splash ? 30 : 50);
        bool pressed = furi_message_queue_get(input, &event, wait) == FuriStatusOk;
        if(app->splash) {
            if(pressed && event.type == InputTypeShort) app->splash = false;
        } else if(pressed) {
            bool scroll = event.key == InputKeyUp || event.key == InputKeyDown;
            bool held = event.key == InputKeyOk && event.type == InputTypeLong;
            if(event.type == InputTypeShort || held || (scroll && event.type == InputTypeRepeat)) {
                if(event.key == InputKeyBack) running = false;
                furi_mutex_acquire(app->mutex, FuriWaitForever);
                UiAction action = ui_handle_key(app, event.key, held);
                furi_mutex_release(app->mutex);
                if(action == UiAddChannel) keyboard_open(keyboard);
                if(action == UiRemoveChannel) remove_channel(app, storage);
            }
        }
        if(keyboard_finished(keyboard)) finish_typing(app, storage, keyboard);
        bool receiving = poll_capture(app, storage, radio, lora, &need_us);

        furi_mutex_acquire(app->mutex, FuriWaitForever);
        app->receiving = receiving;
        app->rssi = radio_rssi(radio);
        app->overruns = radio_overruns(radio);
        app->sf7 = radio_preambles(radio, 7);
        app->sf8 = radio_preambles(radio, 8);
        furi_mutex_release(app->mutex);
        view_port_update(view_port);
    }

    radio_stop(radio);
    keyboard_free(keyboard);
    free(lora);
    furi_record_close(RECORD_STORAGE);
    gui_remove_view_port(gui, view_port);
    furi_record_close(RECORD_GUI);
    view_port_free(view_port);
    furi_message_queue_free(input);
    furi_mutex_free(app->mutex);
    chat_clear(&app->chat);
    free(app);
    return 0;
}
