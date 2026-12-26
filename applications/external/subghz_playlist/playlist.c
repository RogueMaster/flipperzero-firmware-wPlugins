#include <furi.h>

#include <gui/gui.h>
#include <input/input.h>
#include <dialogs/dialogs.h>
#include <storage/storage.h>

#include <lib/toolbox/path.h>
#include <subghz_playlist_icons.h>

#include <lib/subghz/protocols/protocol_items.h>
#include <flipper_format/flipper_format_i.h>

#include "helpers/subghz_txrx.h"
#include <lib/subghz/blocks/custom_btn.h>
#include <lib/subghz/blocks/generic.h>
#include <lib/subghz/protocols/raw.h>

#include "flipper_format_stream.h"
#include "flipper_format_stream_i.h"

#include "playlist_file.h"
#include "playlist_draw.h"
#include "playlist_save.h"

#define PLAYLIST_FOLDER EXT_PATH("subghz/playlist")
#define PLAYLIST_EXT    ".txt"

// All but RAW files are loaded whole, and one that does not fit in the memory crashes the Flipper
#define KEY_FILE_SIZE_MAX (16 * 1024)
#define TAG               "Playlist"

// Protocols are sent like a button held for this long, then they finish with their own repeats
#define PLAYLIST_TX_HOLD_MS 2000

// How long a file that can't be sent stays on the screen
#define PLAYLIST_FAIL_MS 1000

#define PLAYLIST_MAX_REPETITIONS 999

// Below zero is an error, see playlist_worker_process
typedef enum {
    PlaylistTxOk = 0,
    PlaylistTxPaused = 1, // send the file again
    PlaylistTxExit = 2,
    PlaylistTxPrev = 3,
    PlaylistTxSkipped = 4,
} PlaylistTxStatus;

typedef struct {
    int current_count; // 1-based number of the current file, 0 before the first
    int total_count; // number of items in the playlist

    int playlist_repetitions; // times to play the whole playlist, 0 is forever
    int current_playlist_repetition;

    int sent_count; // over all repetitions
    int failed_count;
    bool file_failed; // the current file can't be sent
    bool incomplete; // the playlist couldn't be read to its end

    bool paused; // set by the user, the worker waits

    FuriString* playlist_name;
    FuriString* file_name; // current file
    FuriString* failed_name; // last file that failed
    FuriString* unsaved_name; // last file whose new rolling code could not be saved

    PlaylistState state;

    ViewPort* view_port;
    FuriMutex* mutex;
} DisplayMeta;

typedef struct {
    FuriThread* thread;
    Storage* storage;
    FlipperFormat* format;

    DisplayMeta* meta;

    FuriString* file_path; // path to the playlist file

    SubGhzTxRx* txrx; // subghz txrx instance

    bool ctl_request_exit; // can be set to true if the worker should exit
    bool ctl_request_skip; // can be set to true if the worker should skip the current file
    bool ctl_request_prev; // can be set to true if the worker should go to the previous file
} PlaylistWorker;

typedef struct {
    FuriMutex* mutex;
    FuriMessageQueue* input_queue;
    ViewPort* view_port;
    Gui* gui;

    DisplayMeta* meta;
    PlaylistWorker* worker;

    FuriString* file_path; // Path to the playlist file
} Playlist;

////////////////////////////////////////////////////////////////////////////////

void meta_set_state(DisplayMeta* meta, PlaylistState state) {
    meta->state = state;
    view_port_update(meta->view_port);
}

typedef struct SubGhzNeedSaveContext {
    PlaylistWorker* worker;
    const char* file_path;
} SubGhzNeedSaveContext;

static void playlist_subghz_need_save_callback(void* context) {
    FURI_LOG_I(TAG, "Saving updated subghz signal");
    SubGhzNeedSaveContext* savectx = (SubGhzNeedSaveContext*)context;

    FlipperFormat* ff = subghz_txrx_get_fff_data(savectx->worker->txrx);

    Stream* ff_stream = flipper_format_get_raw_stream(ff);
    flipper_format_delete_key(ff, "Repeat");

    if(!playlist_save(savectx->worker->storage, savectx->file_path, ff_stream)) {
        DisplayMeta* meta = savectx->worker->meta;
        furi_check(furi_mutex_acquire(meta->mutex, FuriWaitForever) == FuriStatusOk);
        furi_string_set(meta->unsaved_name, meta->file_name);
        furi_mutex_release(meta->mutex);
    }
}

// Exit, or a waiting Prev or Next, which is cleared. PlaylistTxOk if there is none
static PlaylistTxStatus playlist_worker_take_request(PlaylistWorker* worker) {
    if(worker->ctl_request_exit) return PlaylistTxExit;
    if(worker->ctl_request_skip) {
        worker->ctl_request_skip = false;
        return PlaylistTxSkipped;
    }
    if(worker->ctl_request_prev) {
        worker->ctl_request_prev = false;
        return PlaylistTxPrev;
    }
    return PlaylistTxOk;
}

// -6: the card was removed while sending
// -5: failed to start sending
// -4: missing protocol
// -3: missing or wrong preset
// -2: unknown protocol or bad key data
// -1: can't read or restore the file, or a bad header, frequency or custom preset
// 0 and above: PlaylistTxStatus
static int playlist_worker_process(PlaylistWorker* worker, const char* file_name) {
    if(!playlist_save_recover(worker->storage, file_name)) return -1;

    // actual sending of .sub file

    FuriString* preset_name = furi_string_alloc();
    FuriString* protocol_name = furi_string_alloc();
    FuriString* temp_str = furi_string_alloc();

    int status = PlaylistTxOk;

    do {
        FlipperFormat* fff_head_copy = flipper_format_string_alloc();

        SubGhzNeedSaveContext save_context = {worker, file_name};
        subghz_txrx_set_need_save_callback(
            worker->txrx, playlist_subghz_need_save_callback, &save_context);

        Stream* fff_data_stream =
            flipper_format_get_raw_stream(subghz_txrx_get_fff_data(worker->txrx));
        stream_clean(fff_data_stream);

        furi_string_reset(temp_str);
        furi_string_reset(preset_name);
        furi_string_reset(protocol_name);

        subghz_custom_btns_reset();

        uint32_t temp_data32;

        uint32_t frequency = 0;

        size_t file_size;
        if(!playlist_read_head(worker->storage, file_name, fff_head_copy, &file_size)) {
            FURI_LOG_E(TAG, "Error reading %s", file_name);
            flipper_format_free(fff_head_copy);

            furi_string_free(preset_name);
            furi_string_free(protocol_name);
            furi_string_free(temp_str);

            return -1;
        }

        if(!flipper_format_read_header(fff_head_copy, temp_str, &temp_data32)) {
            FURI_LOG_E(TAG, "Missing or incorrect header");
            flipper_format_free(fff_head_copy);

            furi_string_free(preset_name);
            furi_string_free(protocol_name);
            furi_string_free(temp_str);

            return -1;
        }

        if(((!strcmp(furi_string_get_cstr(temp_str), SUBGHZ_KEY_FILE_TYPE)) ||
            (!strcmp(furi_string_get_cstr(temp_str), SUBGHZ_RAW_FILE_TYPE))) &&
           temp_data32 == SUBGHZ_KEY_FILE_VERSION) {
        } else {
            FURI_LOG_E(TAG, "Type or version mismatch");
            flipper_format_free(fff_head_copy);

            furi_string_free(preset_name);
            furi_string_free(protocol_name);
            furi_string_free(temp_str);

            return -1;
        }

        SubGhzSetting* setting = subghz_txrx_get_setting(worker->txrx);
        if(!flipper_format_read_uint32(fff_head_copy, "Frequency", &frequency, 1)) {
            FURI_LOG_W(TAG, "Missing Frequency. Setting default frequency");
            frequency = subghz_setting_get_default_frequency(setting);
        } else if(!subghz_txrx_radio_device_is_frequecy_valid(worker->txrx, frequency)) {
            FURI_LOG_E(TAG, "Frequency not supported on the chosen radio module");
            flipper_format_free(fff_head_copy);

            furi_string_free(preset_name);
            furi_string_free(protocol_name);
            furi_string_free(temp_str);

            return -1;
        }

        if(!flipper_format_read_string(fff_head_copy, "Preset", temp_str)) {
            FURI_LOG_E(TAG, "Missing Preset");
            flipper_format_free(fff_head_copy);

            furi_string_free(preset_name);
            furi_string_free(protocol_name);
            furi_string_free(temp_str);

            return -3;
        }

        furi_string_set_str(
            temp_str, subghz_txrx_get_preset_name(worker->txrx, furi_string_get_cstr(temp_str)));
        if(!strcmp(furi_string_get_cstr(temp_str), "")) {
            FURI_LOG_E(TAG, "Unknown preset");
            flipper_format_free(fff_head_copy);

            furi_string_free(preset_name);
            furi_string_free(protocol_name);
            furi_string_free(temp_str);

            return -3;
        }

        if(!strcmp(furi_string_get_cstr(temp_str), "CUSTOM")) {
            subghz_setting_delete_custom_preset(setting, furi_string_get_cstr(temp_str));
            if(!subghz_setting_load_custom_preset(
                   setting, furi_string_get_cstr(temp_str), fff_head_copy)) {
                FURI_LOG_E(TAG, "Missing Custom preset");
                flipper_format_free(fff_head_copy);

                furi_string_free(preset_name);
                furi_string_free(protocol_name);
                furi_string_free(temp_str);

                return -1;
            }
        }
        furi_string_set(preset_name, temp_str);
        size_t preset_index =
            subghz_setting_get_inx_preset_by_name(setting, furi_string_get_cstr(preset_name));
        subghz_txrx_set_preset(
            worker->txrx,
            furi_string_get_cstr(preset_name),
            frequency,
            subghz_setting_get_preset_data(setting, preset_index),
            subghz_setting_get_preset_data_size(setting, preset_index));

        // Load Protocol
        if(!flipper_format_read_string(fff_head_copy, "Protocol", protocol_name)) {
            FURI_LOG_E(TAG, "Missing protocol");
            flipper_format_free(fff_head_copy);

            furi_string_free(preset_name);
            furi_string_free(protocol_name);
            furi_string_free(temp_str);

            return -4;
        }

        FlipperFormat* fff_data = subghz_txrx_get_fff_data(worker->txrx);
        if(!strcmp(furi_string_get_cstr(protocol_name), "RAW")) {
            subghz_protocol_raw_gen_fff_data(
                fff_data, file_name, subghz_txrx_radio_device_get_name(worker->txrx));
        } else {
            // A part of the file must not be sent, and later saved over the whole one
            if(file_size > KEY_FILE_SIZE_MAX ||
               stream_load_from_file(fff_data_stream, worker->storage, file_name) != file_size) {
                FURI_LOG_E(TAG, "Error reading %s, or it is too big", file_name);
                flipper_format_free(fff_head_copy);

                furi_string_free(preset_name);
                furi_string_free(protocol_name);
                furi_string_free(temp_str);

                return -1;
            }
        }

        if(subghz_txrx_load_decoder_by_name_protocol(
               worker->txrx, furi_string_get_cstr(protocol_name))) {
            SubGhzProtocolStatus status = subghz_protocol_decoder_base_deserialize(
                subghz_txrx_get_decoder(worker->txrx), fff_data);
            if(status != SubGhzProtocolStatusOk) {
                FURI_LOG_E(TAG, "Bad key data");
                flipper_format_free(fff_head_copy);

                furi_string_free(preset_name);
                furi_string_free(protocol_name);
                furi_string_free(temp_str);

                return -2;
            }
        } else {
            FURI_LOG_E(TAG, "Protocol not found: %s", furi_string_get_cstr(protocol_name));
            flipper_format_free(fff_head_copy);

            furi_string_free(preset_name);
            furi_string_free(protocol_name);
            furi_string_free(temp_str);

            return -2;
        }

        flipper_format_free(fff_head_copy);

        FURI_LOG_I(TAG, "Starting TX");

        // Send like a single button press in Sub-GHz app: protocols TX as if the button
        // was held for PLAYLIST_TX_HOLD_MS and then finish with their own repeats,
        // RAW is sent once to the end of file
        const bool is_raw = !strcmp(furi_string_get_cstr(protocol_name), "RAW");
        subghz_block_generic_global.endless_tx = !is_raw;
        if(subghz_txrx_tx_start(worker->txrx, subghz_txrx_get_fff_data(worker->txrx)) !=
           SubGhzTxRxStartTxStateOk) {
            subghz_block_generic_global.endless_tx = false;
            FURI_LOG_E(TAG, "Failed to start TX");
            status = -5;
            break;
        }

        const uint32_t hold_start = furi_get_tick();
        while(!subghz_txrx_tx_is_complete(worker->txrx)) {
            status = playlist_worker_take_request(worker);
            if(status == PlaylistTxOk && worker->meta->paused) status = PlaylistTxPaused;
            if(status != PlaylistTxOk) {
                FURI_LOG_D(TAG, "    (TX) Cancelling, status %d", status);
                break;
            }
            if(subghz_block_generic_global.endless_tx &&
               furi_get_tick() - hold_start >= furi_ms_to_ticks(PLAYLIST_TX_HOLD_MS)) {
                // "Release" the button
                subghz_block_generic_global.endless_tx = false;
            }
            furi_delay_ms(1);
        }
        subghz_block_generic_global.endless_tx = false;

        // This will call need_save_callback, if necessary
        subghz_txrx_stop(worker->txrx);
        // Next file may be another remote, reset rolling code state like Sub-GHz app does
        subghz_txrx_reset_dynamic_and_custom_btns(worker->txrx);

        // RAW is read from the card while it is sent, and without a card that looks like its end
        if(status == PlaylistTxOk && is_raw && !furi_hal_sd_is_present()) {
            FURI_LOG_E(TAG, "Card removed while sending");
            status = -6;
        }

    } while(false);

    FURI_LOG_D(TAG, "TX Finished");
    subghz_custom_btns_reset();

    furi_string_free(preset_name);
    furi_string_free(protocol_name);
    furi_string_free(temp_str);

    return status;
}

// Read the next file's path into data and show its name. False at the end or on a read error
static bool
    playlist_worker_next_file(PlaylistWorker* worker, FlipperFormat* fff_head, FuriString* data) {
    if(!playlist_read_item(fff_head, data)) return false;

    DisplayMeta* meta = worker->meta;
    furi_check(furi_mutex_acquire(meta->mutex, FuriWaitForever) == FuriStatusOk);
    ++meta->current_count;
    meta->file_failed = false;
    path_extract_filename(data, meta->file_name, true);
    furi_mutex_release(meta->mutex);

    view_port_update(meta->view_port);
    return true;
}

// Go back so that the next file read is the one before the current, or the first again
static bool
    playlist_worker_rewind_one(PlaylistWorker* worker, FlipperFormat* fff_head, FuriString* data) {
    if(!flipper_format_rewind(fff_head)) {
        FURI_LOG_E(TAG, "Failed to rewind file");
        return false;
    }
    worker->meta->current_count = MAX(0, worker->meta->current_count - 2);
    for(int i = 0; i < worker->meta->current_count; i++) {
        playlist_read_item(fff_head, data);
    }
    return true;
}

// Count the file and leave it on the screen for a moment. Prev, Next or Back ends that early
static PlaylistTxStatus playlist_worker_show_failed(PlaylistWorker* worker) {
    DisplayMeta* meta = worker->meta;
    furi_check(furi_mutex_acquire(meta->mutex, FuriWaitForever) == FuriStatusOk);
    ++meta->failed_count;
    meta->file_failed = true;
    furi_string_set(meta->failed_name, meta->file_name);
    furi_mutex_release(meta->mutex);
    view_port_update(meta->view_port);

    PlaylistTxStatus request = PlaylistTxOk;
    for(int i = 0; i < PLAYLIST_FAIL_MS / 50 && request == PlaylistTxOk; i++) {
        furi_delay_ms(50);
        request = playlist_worker_take_request(worker);
    }
    return request;
}

// False if the worker should stop: the user asked, or the playlist can't be read
static bool playlist_worker_play_playlist_once(
    PlaylistWorker* worker,
    FlipperFormat* fff_head,
    FuriString* data) {
    if(!flipper_format_rewind(fff_head)) {
        FURI_LOG_E(TAG, "Failed to rewind file");
        worker->meta->incomplete = true;
        return false;
    }

    while(playlist_worker_next_file(worker, fff_head, data)) {
        int status;
        do {
            // Prev and Next also work while paused, without sending anything
            status = playlist_worker_take_request(worker);
            while(status == PlaylistTxOk && worker->meta->paused) {
                furi_delay_ms(50);
                status = playlist_worker_take_request(worker);
            }
            if(status == PlaylistTxOk) {
                FURI_LOG_D(TAG, "(worker) Sending %s", furi_string_get_cstr(data));
                status = playlist_worker_process(worker, furi_string_get_cstr(data));
                FURI_LOG_D(TAG, "Finished file, status %d", status);
                if(status == PlaylistTxOk) {
                    ++worker->meta->sent_count;
                    // A Next that came too late was for this file, not for the one after it
                    worker->ctl_request_skip = false;
                }
            }
        } while(status == PlaylistTxPaused);

        if(status < 0) status = playlist_worker_show_failed(worker);
        if(status == PlaylistTxExit) return false;
        if(status == PlaylistTxPrev && !playlist_worker_rewind_one(worker, fff_head, data)) {
            worker->meta->incomplete = true;
            return false;
        }
    }

    // A read error looks like the end of the playlist
    if(worker->meta->current_count < worker->meta->total_count) {
        FURI_LOG_E(TAG, "Playlist ended early");
        worker->meta->incomplete = true;
        return false;
    }
    return true;
}

static int32_t playlist_worker_thread(void* ctx) {
    PlaylistWorker* worker = ctx;

    FlipperFormat* fff_head = flipper_format_file_alloc(worker->storage);

    if(!flipper_format_file_open_existing(fff_head, furi_string_get_cstr(worker->file_path))) {
        FURI_LOG_E(TAG, "Failed to open %s", furi_string_get_cstr(worker->file_path));
        flipper_format_free(fff_head);
        worker->meta->incomplete = true;
        meta_set_state(worker->meta, PlaylistStateResult);
        return 0;
    }

    FuriString* data = furi_string_alloc();

    for(int i = 0; i < MAX(1, worker->meta->playlist_repetitions); i++) {
        // infinite repetitions if playlist_repetitions is 0
        if(worker->meta->playlist_repetitions <= 0) {
            --i;
        }
        ++worker->meta->current_playlist_repetition;
        worker->meta->current_count = 0;
        if(worker->ctl_request_exit) {
            break;
        }

        FURI_LOG_D(
            TAG,
            "Sending playlist (i %d rep %d b %d)",
            i,
            worker->meta->current_playlist_repetition,
            worker->meta->playlist_repetitions);

        if(!playlist_worker_play_playlist_once(worker, fff_head, data)) {
            break;
        }
    }

    flipper_format_free(fff_head);

    furi_string_free(data);

    FURI_LOG_D(TAG, "Done reading. Read %d data lines.", worker->meta->current_count);

    // stopped by the user: show the overview, unless a new rolling code could not be saved
    meta_set_state(
        worker->meta,
        worker->ctl_request_exit && furi_string_empty(worker->meta->unsaved_name) ?
            PlaylistStateOverview :
            PlaylistStateResult);

    return 0;
}

////////////////////////////////////////////////////////////////////////////////

void playlist_meta_reset(DisplayMeta* instance) {
    instance->current_count = 0;
    instance->current_playlist_repetition = 0;

    instance->sent_count = 0;
    instance->failed_count = 0;
    instance->file_failed = false;
    instance->incomplete = false;
    instance->paused = false;

    furi_string_reset(instance->file_name);
    furi_string_reset(instance->failed_name);
    furi_string_reset(instance->unsaved_name);
}

DisplayMeta* playlist_meta_alloc() {
    DisplayMeta* instance = malloc(sizeof(DisplayMeta));
    instance->playlist_name = furi_string_alloc();
    instance->file_name = furi_string_alloc();
    instance->failed_name = furi_string_alloc();
    instance->unsaved_name = furi_string_alloc();
    playlist_meta_reset(instance);
    instance->state = PlaylistStateNone;
    instance->playlist_repetitions = 1;
    return instance;
}

void playlist_meta_free(DisplayMeta* instance) {
    furi_string_free(instance->playlist_name);
    furi_string_free(instance->file_name);
    furi_string_free(instance->failed_name);
    furi_string_free(instance->unsaved_name);
    free(instance);
}

////////////////////////////////////////////////////////////////////////////////

PlaylistWorker* playlist_worker_alloc(DisplayMeta* meta) {
    PlaylistWorker* instance = malloc(sizeof(PlaylistWorker));

    instance->thread = furi_thread_alloc();
    furi_thread_set_name(instance->thread, "PlaylistWorker");
    furi_thread_set_stack_size(instance->thread, 6 * 1024);
    furi_thread_set_context(instance->thread, instance);
    furi_thread_set_callback(instance->thread, playlist_worker_thread);

    instance->storage = furi_record_open(RECORD_STORAGE);

    instance->meta = meta;

    instance->file_path = furi_string_alloc();

    instance->txrx = subghz_txrx_alloc();

    return instance;
}

void playlist_worker_free(PlaylistWorker* instance) {
    furi_assert(instance);
    // It may still be ending after its last run
    furi_thread_join(instance->thread);
    furi_thread_free(instance->thread);
    furi_string_free(instance->file_path);

    subghz_txrx_free(instance->txrx);

    furi_record_close(RECORD_STORAGE);

    free(instance);
}

void playlist_worker_stop(PlaylistWorker* worker) {
    furi_assert(worker);

    worker->ctl_request_exit = true;
    furi_thread_join(worker->thread);
}

void playlist_worker_start(PlaylistWorker* instance, const char* file_path) {
    furi_assert(instance);

    // It may still be ending after its last run
    furi_thread_join(instance->thread);

    furi_string_set(instance->file_path, file_path);
    instance->ctl_request_exit = false;
    instance->ctl_request_skip = false;
    instance->ctl_request_prev = false;

    // Clear the last run's progress and result, the total and the repeats stay
    furi_check(furi_mutex_acquire(instance->meta->mutex, FuriWaitForever) == FuriStatusOk);
    playlist_meta_reset(instance->meta);
    furi_mutex_release(instance->meta->mutex);
    meta_set_state(instance->meta, PlaylistStateSending);

    FURI_LOG_D(TAG, "Starting thread...");
    furi_thread_start(instance->thread);
}

////////////////////////////////////////////////////////////////////////////////

static void render_callback(Canvas* canvas, void* ctx) {
    Playlist* app = ctx;
    furi_check(furi_mutex_acquire(app->mutex, FuriWaitForever) == FuriStatusOk);

    const DisplayMeta* meta = app->meta;
    const PlaylistScreen screen = {
        .state = meta->state,
        .playlist = furi_string_get_cstr(meta->playlist_name),
        .file = furi_string_get_cstr(meta->file_name),
        .failed_file = furi_string_get_cstr(meta->failed_name),
        .unsaved_file = furi_string_get_cstr(meta->unsaved_name),
        .total = meta->total_count,
        .current = meta->current_count,
        .repetitions = meta->playlist_repetitions,
        .round = meta->current_playlist_repetition,
        .sent = meta->sent_count,
        .failed = meta->failed_count,
        .file_failed = meta->file_failed,
        .incomplete = meta->incomplete,
        .paused = meta->paused,
    };
    playlist_draw(canvas, &screen);

    furi_mutex_release(app->mutex);
}

static void input_callback(InputEvent* event, void* ctx) {
    Playlist* app = ctx;
    if(event->type == InputTypePress || event->type == InputTypeRelease) return;
    furi_message_queue_put(app->input_queue, event, 0);
}

////////////////////////////////////////////////////////////////////////////////

Playlist* playlist_alloc(DisplayMeta* meta) {
    Playlist* app = malloc(sizeof(Playlist));
    app->file_path = furi_string_alloc();
    furi_string_set(app->file_path, PLAYLIST_FOLDER);

    app->meta = meta;
    app->worker = NULL;

    app->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    app->input_queue = furi_message_queue_alloc(32, sizeof(InputEvent));

    // view port
    app->view_port = view_port_alloc();
    view_port_draw_callback_set(app->view_port, render_callback, app);
    view_port_input_callback_set(app->view_port, input_callback, app);

    // gui
    app->gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(app->gui, app->view_port, GuiLayerFullscreen);

    return app;
}

void playlist_load(Playlist* app, DisplayMeta* meta) {
    app->worker = playlist_worker_alloc(meta);
    path_extract_filename(app->file_path, meta->playlist_name, true);

    // count playlist items
    app->meta->total_count =
        playlist_count_playlist_items(app->worker->storage, furi_string_get_cstr(app->file_path));
}

// Back stops one thing at a time: the sending, the result, then the app. False to leave the app
static bool playlist_back(Playlist* app) {
    switch(app->meta->state) {
    case PlaylistStateSending:
        // Not under the mutex: the worker needs it to finish
        playlist_worker_stop(app->worker);
        return true;
    case PlaylistStateResult:
        meta_set_state(app->meta, PlaylistStateOverview);
        return true;
    default:
        return false;
    }
}

static void playlist_change_repetitions(DisplayMeta* meta, int delta) {
    meta->playlist_repetitions =
        CLAMP(meta->playlist_repetitions + delta, PLAYLIST_MAX_REPETITIONS, 0);
}

// False to leave the app
static bool playlist_handle_input(Playlist* app, const InputEvent* input) {
    DisplayMeta* meta = app->meta;
    PlaylistWorker* worker = app->worker;
    const bool overview = meta->state == PlaylistStateOverview;

    // Holding Left or Right changes the repeats faster
    if(input->type == InputTypeRepeat && overview) {
        if(input->key == InputKeyLeft) playlist_change_repetitions(meta, -1);
        if(input->key == InputKeyRight) playlist_change_repetitions(meta, 1);
        return true;
    }
    if(input->key == InputKeyBack && input->type == InputTypeLong) return playlist_back(app);
    if(input->type != InputTypeShort) return true;

    switch(input->key) {
    case InputKeyLeft:
        if(meta->state == PlaylistStateSending) {
            worker->ctl_request_prev = true;
        } else if(overview && meta->total_count > 0) {
            playlist_change_repetitions(meta, -1);
        } else {
            return playlist_back(app); // labelled Back or Exit
        }
        break;
    case InputKeyRight:
        if(meta->state == PlaylistStateSending) {
            worker->ctl_request_skip = true;
        } else if(overview) {
            playlist_change_repetitions(meta, 1);
        }
        break;
    case InputKeyOk:
        if(meta->state == PlaylistStateSending) {
            meta->paused = !meta->paused;
        } else if(meta->total_count > 0) {
            playlist_worker_start(worker, furi_string_get_cstr(app->file_path));
        }
        break;
    case InputKeyBack:
        return playlist_back(app);
    default:
        break;
    }
    return true;
}

void playlist_free(Playlist* app) {
    furi_string_free(app->file_path);

    gui_remove_view_port(app->gui, app->view_port);
    furi_record_close(RECORD_GUI);
    view_port_free(app->view_port);

    furi_message_queue_free(app->input_queue);
    furi_mutex_free(app->mutex);

    playlist_meta_free(app->meta);

    free(app);
}

int32_t playlist_app(char* p) {
    // create playlist folder
    {
        Storage* storage = furi_record_open(RECORD_STORAGE);
        if(!storage_simply_mkdir(storage, PLAYLIST_FOLDER)) {
            FURI_LOG_E(TAG, "Could not create folder %s", PLAYLIST_FOLDER);
        }
        furi_record_close(RECORD_STORAGE);
    }

    // create app
    DisplayMeta* meta = playlist_meta_alloc();
    Playlist* app = playlist_alloc(meta);
    meta->view_port = app->view_port;
    meta->mutex = app->mutex;

    furi_hal_power_suppress_charge_enter();

    // select playlist file
    if(p && strlen(p)) {
        furi_string_set(app->file_path, p);
    } else {
        DialogsApp* dialogs = furi_record_open(RECORD_DIALOGS);
        DialogsFileBrowserOptions browser_options;
        dialog_file_browser_set_basic_options(&browser_options, PLAYLIST_EXT, &I_sub1_10px);
        browser_options.hide_ext = false;

        const bool res =
            dialog_file_browser_show(dialogs, app->file_path, app->file_path, &browser_options);
        furi_record_close(RECORD_DIALOGS);
        // check if a file was selected
        if(!res) {
            FURI_LOG_E(TAG, "No file selected");
            goto exit_cleanup;
        }
    }

    ////////////////////////////////////////////////////////////////////////////////

    playlist_load(app, meta);
    meta_set_state(app->meta, PlaylistStateOverview);

    InputEvent input;
    do {
        view_port_update(app->view_port);
        furi_check(
            furi_message_queue_get(app->input_queue, &input, FuriWaitForever) == FuriStatusOk);
    } while(playlist_handle_input(app, &input));

exit_cleanup:

    furi_hal_power_suppress_charge_exit();

    if(app->worker != NULL) {
        FURI_LOG_D(TAG, "Freeing Worker ...");
        playlist_worker_free(app->worker);
    }

    FURI_LOG_D(TAG, "Freeing Playlist ...");
    playlist_free(app);
    return 0;
}
