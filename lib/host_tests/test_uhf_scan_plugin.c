#ifndef _DARWIN_C_SOURCE
#define _DARWIN_C_SOURCE 1
#endif

/* Drives the whole scan plugin on the host: the real radio, file and store code run against a
   simulated M100 on a virtual clock and a POSIX directory standing in for the SD card. The
   worker runs synchronously; a script presses keys whenever the worker waits for input. */
#include <assert.h>
#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <furi.h>
#include <furi_hal.h>
#include <gui/view.h>
#include <notification/notification_messages.h>
#include <storage/storage.h>

#include "uhf_frame.h"
#include "uhf_radio_profile.h"
#include "uhf_scan_file.h"

/* ---- virtual clock and simulated module ---- */

static uint32_t tick;
static struct FuriHalSerialHandle {
    uint8_t unused;
} serial_handle;
static FuriHalSerialRxCallback rx_callback;
static void* rx_context;
static uint8_t rx_byte;
static void (*delay_hook)(void);
static size_t largest_free_block = 1U << 20;
size_t memmgr_heap_get_max_free_block(void) {
    return largest_free_block;
}

static struct {
    bool dead; /* answers nothing */
    bool rf_off_silent; /* never acknowledges carrier off */
    uint8_t silent_command; /* one command it never answers */
    bool running;
    bool select_on;
    uint8_t select_epc[32];
    uint8_t select_len;
    uint32_t population;
    uint32_t cursor;
    uint32_t period_ms;
    uint32_t next_tag;
    uint32_t corrupt_every;
    bool corrupt_all;
    bool tid_fails;
    uint64_t frames; /* valid sightings sent with no select set */
    uint32_t hunt_frames;
    unsigned starts;
    unsigned rf_off_acks;
} module;

static void inject(uint8_t byte) {
    if(!rx_callback) return;
    rx_byte = byte;
    rx_callback(&serial_handle, FuriHalSerialRxEventData, rx_context);
}

static void send_frame(uint8_t type, uint8_t command, const uint8_t* payload, size_t len, bool bad) {
    uint8_t frame[64] = {0xBB, type, command, 0, (uint8_t)len};
    assert(len + 7U <= sizeof(frame));
    memcpy(frame + 5U, payload, len);
    frame[5U + len] = seader_uhf_frame_checksum(frame + 1U, 4U + len) ^ (bad ? 1U : 0U);
    frame[6U + len] = 0x7E;
    for(size_t i = 0; i < len + 7U; i++)
        inject(frame[i]);
}

static void tag_epc(uint32_t id, uint8_t epc[12]) {
    static const uint8_t prefix[8] = {0xE2, 0x80, 0x68, 0x94, 0x00, 0x00, 0x40, 0x00};
    memcpy(epc, prefix, 8);
    epc[8] = (uint8_t)(id >> 24);
    epc[9] = (uint8_t)(id >> 16);
    epc[10] = (uint8_t)(id >> 8);
    epc[11] = (uint8_t)id;
}

static void emit_tag(void) {
    uint8_t payload[17] = {0};
    uint32_t id = module.cursor++ % module.population;
    if(module.select_on) {
        if(module.select_len != 12U) return;
        memcpy(payload + 3, module.select_epc, 12);
    } else {
        tag_epc(id, payload + 3);
    }
    payload[0] = (uint8_t)(-40 - (int)(id % 30U));
    payload[1] = 6U << 3U; /* PC: six EPC words */
    bool bad = module.corrupt_all ||
               (module.corrupt_every && module.cursor % module.corrupt_every == 0U);
    send_frame(0x02, 0x22, payload, sizeof(payload), bad);
    if(bad) return;
    if(module.select_on)
        module.hunt_frames++;
    else
        module.frames++;
}

uint32_t furi_get_tick(void) {
    return tick;
}

void furi_delay_ms(uint32_t ms) {
    while(ms--) {
        tick++;
        if(module.running && !module.dead && tick >= module.next_tag) {
            module.next_tag = tick + module.period_ms;
            emit_tag();
        }
        if(delay_hook) delay_hook();
    }
}

uint32_t __get_PRIMASK(void) {
    return 0;
}
void __disable_irq(void) {
}
void __enable_irq(void) {
}

bool furi_hal_serial_control_is_busy(int id) {
    (void)id;
    return false;
}
FuriHalSerialHandle* furi_hal_serial_control_acquire(int id) {
    (void)id;
    return &serial_handle;
}
void furi_hal_serial_control_release(FuriHalSerialHandle* serial) {
    assert(serial == &serial_handle);
}
bool furi_hal_bus_is_enabled(int bus) {
    (void)bus;
    return false;
}
void furi_hal_serial_init(FuriHalSerialHandle* serial, uint32_t baud) {
    (void)serial;
    (void)baud;
}
void furi_hal_serial_set_br(FuriHalSerialHandle* serial, uint32_t baud) {
    (void)serial;
    (void)baud;
}
void furi_hal_serial_deinit(FuriHalSerialHandle* serial) {
    (void)serial;
}
void furi_hal_serial_async_rx_start(
    FuriHalSerialHandle* serial,
    FuriHalSerialRxCallback callback,
    void* context,
    bool report_errors) {
    (void)serial;
    (void)report_errors;
    rx_callback = callback;
    rx_context = context;
}
void furi_hal_serial_async_rx_stop(FuriHalSerialHandle* serial) {
    (void)serial;
    rx_callback = NULL;
}
uint8_t furi_hal_serial_async_rx(FuriHalSerialHandle* serial) {
    (void)serial;
    return rx_byte;
}
void furi_hal_serial_tx_wait_complete(FuriHalSerialHandle* serial) {
    (void)serial;
}
uint32_t furi_hal_rtc_get_timestamp(void) {
    return 1766188800U + tick / 1000U;
}

void furi_hal_serial_tx(FuriHalSerialHandle* serial, const uint8_t* frame, size_t len) {
    assert(serial == &serial_handle && len >= 7U && frame[0] == 0xBB);
    uint8_t command = frame[2];
    const uint8_t* payload = frame + 5;
    const uint8_t zero = 0;
    if(module.dead || command == module.silent_command) return;
    switch(command) {
    case 0x27:
        module.running = true;
        module.next_tag = tick + module.period_ms;
        module.starts++;
        return;
    case 0x28:
        module.running = false;
        send_frame(0x01, 0x28, &zero, 1, false);
        return;
    case 0xB0:
        if(payload[0] == 0U) {
            if(module.rf_off_silent) return;
            module.rf_off_acks++;
        }
        break;
    case 0x0C:
        module.select_len = payload[5] / 8U;
        memcpy(module.select_epc, payload + 7, module.select_len);
        break;
    case 0x12:
        module.select_on = payload[0] != 1U;
        break;
    case 0xF1: {
        const uint8_t demod[] = {0x02, 0x06, 0x00, 0xB0};
        send_frame(0x01, command, demod, sizeof(demod), false);
        return;
    }
    case 0x0D: {
        const uint8_t query[] = {0x10, 0x20};
        send_frame(0x01, command, query, sizeof(query), false);
        return;
    }
    case 0x39: {
        if(module.tid_fails) {
            const uint8_t no_tag = 0x09;
            send_frame(0x01, 0xFF, &no_tag, 1, false);
            return;
        }
        uint8_t reply[3 + 12 + 12] = {14, 6U << 3U, 0};
        memcpy(reply + 3, module.select_epc, 12);
        for(uint8_t i = 0; i < 12; i++)
            reply[15 + i] = (uint8_t)(0xE2 + i);
        send_frame(0x01, command, reply, sizeof(reply), false);
        return;
    }
    default:
        break;
    }
    send_frame(0x01, command, &zero, 1, false);
}

bool seader_uhf_radio_configure(
    const SeaderUhfSettings* settings,
    SeaderUhfRadioExchange exchange,
    void* context) {
    assert(settings && exchange && context);
    return true;
}

/* ---- furi, view and notification stand-ins ---- */

static void idle(void);

struct FuriMessageQueue {
    uint8_t items[16][8];
    uint32_t size;
    uint32_t count;
};

FuriMessageQueue* furi_message_queue_alloc(uint32_t count, uint32_t size) {
    assert(count <= 16U && size <= 8U);
    FuriMessageQueue* queue = calloc(1, sizeof(*queue));
    queue->size = size;
    return queue;
}
void furi_message_queue_free(FuriMessageQueue* queue) {
    free(queue);
}
FuriStatus furi_message_queue_put(FuriMessageQueue* queue, const void* item, uint32_t timeout) {
    (void)timeout;
    if(queue->count == 12U) return FuriStatusErrorTimeout;
    memcpy(queue->items[queue->count++], item, queue->size);
    return FuriStatusOk;
}
FuriStatus furi_message_queue_get(FuriMessageQueue* queue, void* item, uint32_t timeout) {
    if(!queue->count) {
        furi_delay_ms(timeout);
        idle();
    }
    if(!queue->count) return FuriStatusErrorTimeout;
    memcpy(item, queue->items[0], queue->size);
    queue->count--;
    memmove(queue->items[0], queue->items[1], sizeof(queue->items[0]) * queue->count);
    return FuriStatusOk;
}
FuriStatus furi_message_queue_reset(FuriMessageQueue* queue) {
    queue->count = 0;
    return FuriStatusOk;
}

struct FuriThread {
    FuriThreadCallback callback;
    void* context;
};
FuriThread* furi_thread_alloc_ex(
    const char* name,
    uint32_t stack_size,
    FuriThreadCallback callback,
    void* context) {
    (void)name;
    (void)stack_size;
    FuriThread* thread = calloc(1, sizeof(*thread));
    thread->callback = callback;
    thread->context = context;
    return thread;
}
void furi_thread_start(FuriThread* thread) {
    thread->callback(thread->context);
}
bool furi_thread_join(FuriThread* thread) {
    (void)thread;
    return true;
}
void furi_thread_free(FuriThread* thread) {
    free(thread);
}

static Storage sd_card;
static struct NotificationApp {
    unsigned beeps;
} notifications;
const NotificationMessage message_note_c4, message_note_c5, message_note_g5;
const NotificationMessage message_delay_25, message_sound_off;
const NotificationSequence sequence_empty = {NULL};

void* furi_record_open(const char* name) {
    return strcmp(name, RECORD_STORAGE) == 0 ? (void*)&sd_card : (void*)&notifications;
}
void furi_record_close(const char* name) {
    (void)name;
}
void notification_message(NotificationApp* app, const NotificationSequence* sequence) {
    (void)sequence;
    app->beeps++;
}
void notification_message_block(NotificationApp* app, const NotificationSequence* sequence) {
    (void)app;
    (void)sequence;
}

struct View {
    void* model;
    void* context;
    ViewDrawCallback draw;
    ViewInputCallback input;
};
static View* the_view;
View* view_alloc(void) {
    the_view = calloc(1, sizeof(View));
    return the_view;
}
void view_free(View* view) {
    free(view->model);
    free(view);
    the_view = NULL;
}
void view_allocate_model(View* view, ViewModelType type, size_t size) {
    (void)type;
    view->model = calloc(1, size);
}
void view_set_context(View* view, void* context) {
    view->context = context;
}
void view_set_draw_callback(View* view, ViewDrawCallback callback) {
    view->draw = callback;
}
void view_set_input_callback(View* view, ViewInputCallback callback) {
    view->input = callback;
}
void* view_get_model(View* view) {
    return view->model;
}
void view_commit_model(View* view, bool update) {
    (void)view;
    (void)update;
}

struct Canvas {
    char text[512];
    size_t used;
    size_t box_width;
};
void canvas_clear(Canvas* canvas) {
    canvas->used = 0;
    canvas->text[0] = '\0';
}
void canvas_set_font(Canvas* canvas, Font font) {
    (void)canvas;
    (void)font;
}
void canvas_draw_str(Canvas* canvas, int32_t x, int32_t y, const char* text) {
    assert(x >= 0 && x < 128 && y > 0 && y < 64);
    int n = snprintf(
        canvas->text + canvas->used, sizeof(canvas->text) - canvas->used, "%s\n", text);
    assert(n > 0 && canvas->used + (size_t)n < sizeof(canvas->text));
    canvas->used += (size_t)n;
}
void canvas_draw_frame(Canvas* canvas, int32_t x, int32_t y, size_t width, size_t height) {
    (void)canvas;
    assert(x >= 0 && y >= 0 && x + width <= 128U && y + height <= 64U);
}
void canvas_draw_box(Canvas* canvas, int32_t x, int32_t y, size_t width, size_t height) {
    assert(x >= 0 && y >= 0 && x + width <= 128U && y + height <= 64U);
    canvas->box_width = width;
}

static Canvas canvas;
static const char* screen(void) {
    the_view->draw(&canvas, the_view->model);
    return canvas.text;
}

static void press(InputKey key) {
    InputEvent event = {.type = InputTypeShort, .key = key};
    the_view->input(&event, the_view->context);
}

#include "uhf_scan_fal/scan.c"

/* ---- scripted runs ---- */

#define KEY_NONE (-1)

typedef struct {
    const char* until; /* screen text to wait for, or NULL */
    uint32_t hold_ms; /* then wait this long */
    int key; /* then press this, unless KEY_NONE */
    void (*then)(void); /* and run this */
} Step;

static Scan* scan;
static const Step* script;
static size_t script_steps;
static size_t script_at;
static uint32_t step_began;
static bool step_seen;
static bool exited;
static unsigned rf_faults;
static bool rf_confirmed;
static bool model_incomplete_at_end;
static bool early_exit_expected; /* the plugin leaves by itself before the script ends */
static char sd_root[96];

static void leave(void) {
    /* What the app does when the scan scene is left. */
    scan->shutting_down = true;
    scan_request_stop(scan);
}

static void idle(void) {
    if(scan->shutting_down) return;
    if(exited || script_at == script_steps) {
        leave();
        return;
    }
    const Step* step = &script[script_at];
    if(!step_seen) {
        if(step->until && !strstr(screen(), step->until)) {
            if(tick - step_began > 900000U) {
                fprintf(stderr, "step %zu: no \"%s\" on:\n%s", script_at, step->until, screen());
                abort();
            }
            return;
        }
        step_seen = true;
        step_began = tick;
    }
    if(tick - step_began < step->hold_ms) return;
    if(step->key != KEY_NONE) press((InputKey)step->key);
    if(step->then) step->then();
    script_at++;
    step_seen = false;
    step_began = tick;
}

static void on_exit_request(void* context) {
    (void)context;
    exited = true;
}

static void on_rf_fault(void* context) {
    (void)context;
    rf_faults++;
}

static void reset_world(void) {
    memset(&module, 0, sizeof(module));
    module.population = 20;
    module.period_ms = 5;
    tick = 10000; /* A device has been up for a while before a scan starts. */
    rx_callback = NULL;
    delay_hook = NULL;
    exited = false;
    rf_faults = 0;
    memset(&sd_card, 0, sizeof(sd_card));
    sd_card.free_bytes = 64u * 1024u * 1024u;
}

static void wipe_sd(void) {
    char command[240];
    snprintf(command, sizeof(command), "rm -rf '%s' && mkdir -p '%s/apps_data'", sd_root, sd_root);
    assert(system(command) == 0);
}

static void (*before_begin)(void);

static void run(const Step* steps, size_t count) {
    const SeaderUhfSettings settings = {
        .region = SeaderUhfRegionUs,
        .power_cdbm = 2600U,
        .scan_power_cdbm = 2200U,
        .channel = SeaderUhfChannelAuto,
    };
    script = steps;
    script_steps = count;
    script_at = 0;
    step_seen = false;
    step_began = tick;
    exited = false;
    const PluginUhfScan* plugin = plugin_uhf_scan_ep()->entry_point;
    scan = plugin->alloc(&settings, on_exit_request, on_rf_fault, NULL);
    assert(scan && plugin->get_view(scan) == the_view);
    if(before_begin) before_begin();
    before_begin = NULL;
    assert(plugin->begin(scan));
    /* An early exit must not pass for a finished script. */
    if(script_at != script_steps && !(early_exit_expected && exited)) {
        fprintf(stderr, "script stopped at step %zu of %zu\n", script_at, script_steps);
        abort();
    }
    model_incomplete_at_end = ((ScanModel*)the_view->model)->incomplete;
    rf_confirmed = plugin->free(scan);
    scan = NULL;
    assert(!rx_callback);
}
#define RUN(steps) run(steps, sizeof(steps) / sizeof(steps[0]))

static bool sd_has(const char* relative) {
    char path[200];
    snprintf(path, sizeof(path), "%s/%s", sd_root, relative);
    return access(path, F_OK) == 0;
}

static unsigned saved_lists(void) {
    char path[200];
    snprintf(path, sizeof(path), "%s/apps_data/seader/uhf_scans", sd_root);
    DIR* directory = opendir(path);
    if(!directory) return 0;
    unsigned count = 0;
    struct dirent* entry;
    while((entry = readdir(directory))) {
        size_t length = strlen(entry->d_name);
        if(length > 8U && strcmp(entry->d_name + length - 8U, ".uhflist") == 0) count++;
    }
    closedir(directory);
    return count;
}

static ScanModel* model(void) {
    return the_view->model;
}

/* The working scan on the card, read back the way the next session would. */
static void committed(uint64_t* reads, uint32_t* unique) {
    SeaderUhfScanFile* file =
        seader_uhf_scan_file_recover(&sd_card, "/ext/apps_data/seader/uhf_scan_current");
    assert(file);
    seader_uhf_scan_file_totals(file, reads, unique, NULL, NULL, NULL);
    seader_uhf_scan_file_close(file);
}

/* ---- cases ---- */

static uint64_t frames_at_check;

static void check_live_counts(void) {
    assert(model()->state == ScanUiLive);
    assert(model()->reads > 50U && model()->unique == 20U && !model()->unique_estimated);
    assert(model()->lost == 0U && notifications.beeps >= 1U);
}

static void check_list_matches_module(void) {
    assert(model()->state == ScanUiList);
    assert(model()->reads == module.frames && !model()->incomplete);
    assert(!module.running && !module.select_on && module.rf_off_acks >= 2U);
}

static void test_scan_stop_list_save(void) {
    reset_world();
    wipe_sd();
    static const Step steps[] = {
        {"Recent sightings", 2000, InputKeyOk, check_live_counts},
        {"1/20 tags", 0, InputKeyDown, check_list_matches_module},
        {"2/20 tags", 0, InputKeyOk, NULL},
        {"> Hunt", 0, InputKeyDown, NULL},
        {"> Read TID", 0, InputKeyDown, NULL},
        {"> Save list", 0, InputKeyOk, NULL},
        {"List saved", 0, InputKeyOk, NULL},
        {"2/20 tags", 0, InputKeyBack, NULL},
    };
    RUN(steps);
    assert(exited && rf_confirmed && rf_faults == 0U);
    assert(saved_lists() == 1U);
    /* The working scan moved into the saved list: nothing is offered next time. */
    assert(!sd_has("apps_data/seader/uhf_scan_current.manifest"));
    static const Step again[] = {{"Recent sightings", 200, InputKeyOk, NULL}};
    RUN(again);
}

static void press_ok_early(void) {
    press(InputKeyOk);
    press(InputKeyDown);
}

static void check_still_live(void) {
    assert(model()->state == ScanUiLive && model()->reads > 100U);
}

static void test_stale_keys_do_not_stop_scan(void) {
    reset_world();
    wipe_sd();
    before_begin = press_ok_early;
    static const Step steps[] = {{"Recent sightings", 1000, KEY_NONE, check_still_live}};
    RUN(steps);
}

static void test_dead_module_leaves_no_log(void) {
    reset_world();
    wipe_sd();
    module.dead = true;
    static const Step steps[] = {{"RF may be on", 0, InputKeyBack, NULL}};
    RUN(steps);
    /* RF-off was never acknowledged: the host is told at once and again on free. */
    assert(exited && rf_faults == 1U && !rf_confirmed);
    assert(!sd_has("apps_data/seader/uhf_scan_current.manifest"));
    assert(!sd_has("apps_data/seader/uhf_scan_current.0"));

    reset_world();
    module.silent_command = 0x1D;
    static const Step wake[] = {{"UHF wake", 0, InputKeyBack, NULL}};
    RUN(wake);
    assert(exited && rf_faults == 0U && rf_confirmed);
    assert(!sd_has("apps_data/seader/uhf_scan_current.manifest"));
}

static void back_while_starting(void) {
    if(tick == 10100U) {
        assert(model()->state == ScanUiStarting);
        press(InputKeyBack);
    }
}

static void test_back_cancels_starting(void) {
    reset_world();
    wipe_sd();
    module.silent_command = 0x1D;
    delay_hook = back_while_starting;
    early_exit_expected = true;
    RUN(((Step[]){{NULL, 0, KEY_NONE, NULL}}));
    early_exit_expected = false;
    /* Without the cancel, eight silent sends would hold this screen for over two seconds. */
    assert(exited && tick < 11200U && rf_confirmed && rf_faults == 0U);
    assert(!sd_has("apps_data/seader/uhf_scan_current.manifest"));
}

static uint8_t picked_epc[12];

static void check_pick_mode(void) {
    assert(scan->pick && model()->pick && model()->pick_row == 1U);
    assert(module.running);
    memcpy(picked_epc, scan->recent_epc[1], 12);
    frames_at_check = module.frames;
}

static void check_hunting(void) {
    assert(model()->state == ScanUiHunt);
    assert(module.running && module.select_on && module.select_len == 12U);
    assert(memcmp(module.select_epc, picked_epc, 12) == 0);
    assert(memcmp(model()->epc, picked_epc, 12) == 0 && model()->rssi != -127);
    assert(module.hunt_frames > 20U);
}

static void check_scan_resumed(void) {
    assert(model()->state == ScanUiLive && !scan->pick);
    assert(module.running && !module.select_on);
    assert(module.frames > frames_at_check + 50U);
}

static void test_pick_and_hunt_from_live(void) {
    reset_world();
    wipe_sd();
    static const Step steps[] = {
        {"Recent sightings", 1000, InputKeyDown, NULL},
        {"OK Hunt this tag", 0, InputKeyDown, NULL},
        {"OK Hunt this tag", 300, InputKeyOk, check_pick_mode},
        {"Hunt selected tag", 1000, InputKeyBack, check_hunting},
        {"v Pick", 1000, InputKeyDown, check_scan_resumed},
        /* Back leaves pick mode without stopping the scan. */
        {"OK Hunt this tag", 0, InputKeyBack, NULL},
        {"v Pick", 500, InputKeyOk, check_still_live},
        {"1/20 tags", 0, KEY_NONE, check_list_matches_module},
    };
    RUN(steps);
    assert(rf_confirmed && rf_faults == 0U);
}

static void check_long_scan(void) {
    uint32_t tags = 0, bytes = 0;
    seader_uhf_scan_file_base(scan->file, &tags, &bytes);
    assert(model()->state == ScanUiLive && model()->lost == 0U);
    /* Compaction has run many times: the log holds one run of the 600 tags. */
    assert(tags == 600U && bytes == 16U + 600U * 22U);
    assert(model()->unique >= 600U && model()->reads > 30000U);
    struct stat info;
    char path[200];
    for(char id = '0'; id <= '1'; id++) {
        snprintf(path, sizeof(path), "%s/apps_data/seader/uhf_scan_current.%c", sd_root, id);
        if(stat(path, &info) == 0)
            assert((uint64_t)info.st_size < bytes + 12U * (16U + 128U * 22U));
    }
}

static void check_long_list(void) {
    assert(model()->state == ScanUiList && model()->rows == 600U);
    assert(model()->reads == module.frames && !model()->incomplete);
    /* Stop left one bounded pass: the bar ran and finished. */
    assert(model()->permille == 1000U);
}

static void test_long_scan_stays_compact(void) {
    reset_world();
    wipe_sd();
    module.population = 600;
    module.period_ms = 2;
    static const Step steps[] = {
        {"Recent sightings", 120000, InputKeyOk, check_long_scan},
        {"1/600 tags", 0, KEY_NONE, check_long_list},
    };
    RUN(steps);
    assert(rf_confirmed);
}

static void check_limit_list(void) {
    assert(model()->state == ScanUiList && !model()->incomplete);
    assert(model()->rows > SEADER_UHF_SCAN_BASE_LIMIT / 22U && model()->rows <= 30000U);
    assert(model()->reads == module.frames);
}

static void test_tag_limit_keeps_everything(void) {
    reset_world();
    wipe_sd();
    module.population = 30000;
    module.period_ms = 2;
    static const Step steps[] = {
        {"Tag limit reached", 0, InputKeyOk, NULL},
        {"tags", 0, KEY_NONE, check_limit_list},
    };
    RUN(steps);
    assert(rf_confirmed);
}

static void flood_uart(void) {
    for(unsigned i = 0; i < 1500U; i++)
        inject(0x55);
}

static void check_faults_counted(void) {
    assert(model()->state == ScanUiLive && model()->lost > 20U);
    assert(strstr(screen(), "lost"));
}

static void test_bad_frames_and_overruns_tolerated(void) {
    reset_world();
    wipe_sd();
    module.corrupt_every = 7;
    static const Step steps[] = {
        {"Recent sightings", 1000, KEY_NONE, flood_uart},
        {NULL, 3000, InputKeyOk, check_faults_counted},
        {"1/20 tags", 0, KEY_NONE, check_list_matches_module},
    };
    RUN(steps);
    assert(rf_confirmed && rf_faults == 0U);
}

static void corrupt_everything(void) {
    module.corrupt_all = true;
    frames_at_check = module.frames;
}

static void check_prefix_kept(void) {
    assert(model()->state == ScanUiList && model()->incomplete);
    assert(model()->rows == 20U && model()->reads == frames_at_check);
}

static void test_link_lost_keeps_prefix(void) {
    reset_world();
    wipe_sd();
    static const Step steps[] = {
        {"Recent sightings", 1000, KEY_NONE, corrupt_everything},
        {"Incomplete scan", 0, InputKeyOk, NULL},
        {"1/20 tags", 0, KEY_NONE, check_prefix_kept},
    };
    RUN(steps);
    assert(rf_confirmed);
}

static void silence_rf_off(void) {
    module.rf_off_silent = true;
}

static void test_unconfirmed_rf_off_cuts_power_and_keeps_rows(void) {
    reset_world();
    wipe_sd();
    static const Step steps[] = {
        {"Recent sightings", 1000, InputKeyOk, silence_rf_off},
        {"RF may be on", 0, InputKeyBack, NULL},
    };
    RUN(steps);
    assert(exited && rf_faults == 1U && !rf_confirmed);
    uint64_t reads = 0;
    committed(&reads, NULL);
    assert(reads == module.frames && reads > 100U);
}

static void check_recovered_list(void) {
    assert(model()->state == ScanUiList && model()->rows == 20U);
    assert(model()->reads == frames_at_check && model()->incomplete);
}

static void test_interrupted_scan_is_offered_again(void) {
    reset_world();
    wipe_sd();
    /* The app is left mid-scan: rows in RAM are written on the way out. */
    static const Step interrupted[] = {{"Recent sightings", 1500, KEY_NONE, NULL}};
    RUN(interrupted);
    assert(rf_confirmed);
    uint64_t reads = 0;
    committed(&reads, NULL);
    assert(reads == module.frames);
    frames_at_check = module.frames;

    static const Step keep[] = {{"Previous scan found", 0, InputKeyBack, NULL}};
    RUN(keep);
    assert(exited);
    committed(&reads, NULL);
    assert(reads == frames_at_check);

    static const Step organize[] = {
        {"Previous scan found", 0, InputKeyOk, NULL},
        {"Incomplete scan", 0, InputKeyOk, NULL},
        {"1/20 tags", 0, KEY_NONE, check_recovered_list},
    };
    RUN(organize);

    static const Step discard[] = {
        {"Previous scan found", 0, InputKeyDown, NULL},
        {"Recent sightings", 1000, KEY_NONE, check_still_live},
    };
    module.frames = 0;
    RUN(discard);
}

static void test_orphan_manifest_is_not_offered(void) {
    reset_world();
    wipe_sd();
    static const Step first[] = {{"Recent sightings", 500, KEY_NONE, NULL}};
    RUN(first);
    char path[200];
    snprintf(path, sizeof(path), "%s/apps_data/seader/uhf_scan_current.0", sd_root);
    assert(remove(path) == 0);
    static const Step next[] = {{"Recent sightings", 1000, KEY_NONE, check_still_live}};
    module.frames = 0;
    RUN(next);
}

static void check_tid_shown(void) {
    assert(model()->state == ScanUiTid && model()->tid_len == 12U && model()->tid[0] == 0xE2);
    assert(!module.select_on && module.rf_off_acks >= 4U);
}

static void fail_tid(void) {
    module.tid_fails = true;
}

static void check_list_hunt(void) {
    assert(model()->state == ScanUiHunt && module.select_on && module.running);
    assert(memcmp(module.select_epc, model()->epc, 12) == 0);
}

static void test_list_tid_and_hunt(void) {
    reset_world();
    wipe_sd();
    static const Step steps[] = {
        {"Recent sightings", 1000, InputKeyOk, NULL},
        {"1/20 tags", 0, InputKeyOk, NULL},
        {"> Hunt", 0, InputKeyDown, NULL},
        {"> Read TID", 0, InputKeyOk, NULL},
        {"TID:", 0, InputKeyBack, check_tid_shown},
        {"1/20 tags", 0, InputKeyDown, fail_tid},
        {"2/20 tags", 0, InputKeyOk, NULL},
        {"> Hunt", 0, InputKeyDown, NULL},
        {"> Read TID", 0, InputKeyOk, NULL},
        {"TID read failed", 0, InputKeyBack, NULL},
        {"2/20 tags", 0, InputKeyOk, NULL},
        {"> Hunt", 0, InputKeyOk, NULL},
        {"Hunt selected tag", 500, InputKeyBack, check_list_hunt},
        {"2/20 tags", 0, KEY_NONE, check_list_matches_module},
    };
    RUN(steps);
    assert(rf_confirmed && rf_faults == 0U);
}

static void add_hunt_noise(void) {
    module.corrupt_every = 5;
}

static void check_hunt_held(void) {
    assert(model()->state == ScanUiHunt && module.hunt_frames > 300U);
    module.corrupt_every = 0;
}

/* Bad frames between good ones must not end a hunt, however long it lasts. */
static void test_hunt_holds_through_noise(void) {
    reset_world();
    wipe_sd();
    static const Step steps[] = {
        {"Recent sightings", 1000, InputKeyDown, NULL},
        {"OK Hunt this tag", 0, InputKeyOk, NULL},
        {"Hunt selected tag", 0, KEY_NONE, add_hunt_noise},
        {"Hunt selected tag", 20000, InputKeyBack, check_hunt_held},
        /* The footer now shows the bad frames as lost, so the title is the marker. */
        {"Recent sightings", 1000, InputKeyOk, check_still_live},
        {"1/20 tags", 0, KEY_NONE, NULL},
    };
    RUN(steps);
    assert(rf_confirmed && rf_faults == 0U && !model_incomplete_at_end);
}

static void ignore_select_commands(void) {
    module.silent_command = 0x12;
}

static void leave_with_select_stuck(void) {
    ignore_select_commands();
    leave();
}

/* A select mask left on the module would make the next Read UHF see one tag only, and that
   path never clears it. The host must be told so it cuts power. */
static void test_stuck_select_cuts_power(void) {
    reset_world();
    wipe_sd();
    static const Step from_live[] = {
        {"Recent sightings", 1000, InputKeyDown, NULL},
        {"OK Hunt this tag", 0, InputKeyOk, NULL},
        {"Hunt selected tag", 500, InputKeyBack, ignore_select_commands},
        {"RF may be on", 0, InputKeyBack, NULL},
    };
    RUN(from_live);
    assert(exited && rf_faults == 1U && !rf_confirmed && module.select_on);
    uint64_t reads = 0;
    committed(&reads, NULL);
    assert(reads == module.frames && reads > 100U);

    reset_world();
    wipe_sd();
    static const Step from_list[] = {
        {"Recent sightings", 1000, InputKeyOk, NULL},
        {"1/20 tags", 0, InputKeyOk, NULL},
        {"> Hunt", 0, InputKeyOk, NULL},
        {"Hunt selected tag", 500, KEY_NONE, leave_with_select_stuck},
    };
    RUN(from_list);
    assert(rf_faults == 1U && !rf_confirmed && module.select_on);
}

static uint32_t died_at;
static void lose_inventory_command(void) {
    /* The module is alive but no longer running a round: one restart recovers it. */
    module.running = false;
    frames_at_check = module.frames;
}

static void kill_module(void) {
    assert(model()->state == ScanUiLive && module.frames > frames_at_check + 100U);
    module.dead = true;
    died_at = tick;
    frames_at_check = module.frames;
}

static void check_death_noticed(void) {
    assert(tick - died_at < 30000U);
}

/* A module that stops answering ends the scan by itself, with the rows kept. */
static void test_dead_module_mid_scan_is_noticed(void) {
    reset_world();
    wipe_sd();
    static const Step steps[] = {
        {"Recent sightings", 1000, KEY_NONE, lose_inventory_command},
        {"Recent sightings", 3000, KEY_NONE, kill_module},
        {"RF may be on", 0, InputKeyBack, check_death_noticed},
    };
    RUN(steps);
    assert(exited && rf_faults == 1U && !rf_confirmed);
    uint64_t reads = 0;
    committed(&reads, NULL);
    assert(reads == frames_at_check);
}

static void press_back_early(void) {
    press(InputKeyBack);
}

/* Back pressed before the recovery prompt must not cancel the scan started from it. */
static void test_stale_back_does_not_cancel_after_prompt(void) {
    reset_world();
    wipe_sd();
    static const Step interrupted[] = {{"Recent sightings", 1500, KEY_NONE, NULL}};
    RUN(interrupted);
    before_begin = press_back_early;
    static const Step discard[] = {
        {"Previous scan found", 0, InputKeyDown, NULL},
        {"Recent sightings", 1000, InputKeyOk, check_still_live},
        {"1/20 tags", 0, KEY_NONE, NULL},
    };
    RUN(discard);
    assert(rf_confirmed && !exited);
}

/* Review of the scan list: a 12-byte value showed bytes 4-7 twice and a 32-byte value lost
   its middle. Every byte must appear once, in order. */
static void check_rows(bool tid, size_t length, const char* const* lines, size_t count) {
    ScanModel shown = {.state = tid ? ScanUiTid : ScanUiList, .rows = 1};
    uint8_t* bytes = tid ? shown.tid : shown.epc;
    for(size_t i = 0; i < length; i++) bytes[i] = (uint8_t)(0x10U + i);
    if(tid)
        shown.tid_len = (uint8_t)length;
    else
        shown.epc_len = (uint8_t)length;
    scan_draw(&canvas, &shown);
    const char* at = canvas.text;
    char joined[80] = "";
    for(size_t i = 0; i < count; i++) {
        char want[20];
        snprintf(want, sizeof(want), "\n%s\n", lines[i]);
        at = strstr(at, want);
        assert(at);
        at++;
        strcat(joined, lines[i]);
    }
    assert(strlen(joined) == length * 2U);
    for(size_t i = 0; i < length; i++) {
        unsigned byte = 0;
        assert(sscanf(joined + i * 2U, "%2X", &byte) == 1 && byte == 0x10U + i);
    }
}

static void test_list_rows_show_every_byte(void) {
    static const char* const twelve[] = {"1011121314151617", "18191A1B"};
    static const char* const nine[] = {"1011121314151617", "18"};
    static const char* const sixteen[] = {"1011121314151617", "18191A1B1C1D1E1F"};
    static const char* const twenty[] = {"1011121314151617", "18191A1B1C1D1E1F", "20212223"};
    static const char* const thirty_two[] = {
        "1011121314151617", "18191A1B1C1D1E1F", "2021222324252627", "28292A2B2C2D2E2F"};
    for(unsigned tid = 0; tid < 2U; tid++) {
        check_rows(tid, 9, nine, 2);
        check_rows(tid, 12, twelve, 2);
        check_rows(tid, 16, sixteen, 2);
        check_rows(tid, 20, twenty, 3);
        check_rows(tid, 32, thirty_two, 4);
    }
}

/* Flipper's allocator halts on an empty heap, so the plugin has to refuse first. */
static void test_low_heap_refuses_cleanly(void) {
    reset_world();
    wipe_sd();
    const SeaderUhfSettings settings = {
        .region = SeaderUhfRegionUs,
        .power_cdbm = 2600U,
        .scan_power_cdbm = 2200U,
        .channel = SeaderUhfChannelAuto,
    };
    const PluginUhfScan* plugin = plugin_uhf_scan_ep()->entry_point;
    largest_free_block = sizeof(Scan) - 1U;
    assert(!plugin->alloc(&settings, on_exit_request, on_rf_fault, NULL));

    /* Room for the plugin but not for its sighting table: a message, and nothing sent. */
    largest_free_block = sizeof(SeaderUhfScanTable) - 1U;
    assert(sizeof(Scan) < sizeof(SeaderUhfScanTable));
    static const Step steps[] = {{"Out of memory", 0, InputKeyBack, NULL}};
    RUN(steps);
    largest_free_block = 1U << 20;
    assert(module.starts == 0U && rf_faults == 0U && rf_confirmed);
    assert(!sd_has("apps_data/seader/uhf_scan_current.manifest"));
}

int main(void) {
    snprintf(sd_root, sizeof(sd_root), "/tmp/seader-scan-plugin-%ld", (long)getpid());
    storage_mock_root = sd_root;
    test_scan_stop_list_save();
    test_stale_keys_do_not_stop_scan();
    test_dead_module_leaves_no_log();
    test_back_cancels_starting();
    test_pick_and_hunt_from_live();
    test_long_scan_stays_compact();
    test_tag_limit_keeps_everything();
    test_bad_frames_and_overruns_tolerated();
    test_link_lost_keeps_prefix();
    test_unconfirmed_rf_off_cuts_power_and_keeps_rows();
    test_interrupted_scan_is_offered_again();
    test_orphan_manifest_is_not_offered();
    test_list_tid_and_hunt();
    test_hunt_holds_through_noise();
    test_stuck_select_cuts_power();
    test_dead_module_mid_scan_is_noticed();
    test_stale_back_does_not_cancel_after_prompt();
    test_list_rows_show_every_byte();
    test_low_heap_refuses_cleanly();
    char command[160];
    snprintf(command, sizeof(command), "rm -rf '%s'", sd_root);
    assert(system(command) == 0);
    puts("UHF scan plugin lifecycle gate passed");
    return 0;
}
