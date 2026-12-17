#include <furi.h>
#include <furi/core/event_flag.h>
#include <furi/core/mutex.h>
#include <furi/core/stream_buffer.h>
#include <furi/core/thread.h>
#include <furi/core/timer.h>
#include <gui/gui.h>
#include <gui/elements.h>
#include <gui/view.h>
#include <gui/view_dispatcher.h>
#include <gui/scene_manager.h>
#include <gui/modules/submenu.h>
#include <gui/modules/text_input.h>
#include <input/input.h>
#include <dialogs/dialogs.h>
#include <storage/storage.h>
#include <notification/notification.h>
#include <notification/notification_messages.h>
#include <lib/subghz/devices/cc1101_int/cc1101_int_interconnect.h>
#include <lib/subghz/devices/devices.h>
#include <lib/toolbox/level_duration.h>
#include <lib/toolbox/path.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdatomic.h>
#include <string.h>
#include "signal.h"

#define VIEW_MENU                    0
#define VIEW_REMOTE                  1
#define VIEW_NAME                    2
#define MAX_REMOTES                  32
#define NAME_LEN                     24
#define REMOTE_EXTENSION              ".sub"
#define REMOTE_EXTENSION_LEN          (sizeof(REMOTE_EXTENSION) - 1U)
#define REMOTE_FILENAME_LEN           (NAME_LEN + REMOTE_EXTENSION_LEN + 1U)
#define REMOTE_PATH_LEN              160
#define TAG                          "SocketRemote"
#define SR_ANALYZE_FREQUENCY         433920000U
#define SENDER_STOP_FLAG             (1U << 0)
#define TRANSMIT_CANCEL_FLAG         (1U << 0)
#define REMOTE_BUTTON_RELEASED_FLAG  (1U << 1)
#define TRANSMIT_PAUSE_FLAG          (1U << 2)
#define TRANSMIT_STEP_FLAG           (1U << 3)
#define TRANSMIT_PAUSED_ACK_FLAG     (1U << 4)
#define SENDER_RESULT_LEN            128
#define UNIVERSAL_TRANSMISSION_COUNT 32U
#define ANALYZE_RECEIVER_UNKNOWN_CHANNEL SR_CHANNEL_COUNT
#define ANALYZE_RECEIVER_MAX_BATCH      32U
#define ANALYZE_RECEIVER_SETTLE_MS   750U
#define SENDER_MUTEX_TIMEOUT_MS      100U
#define CREATE_FROM_FILE_PATH        "/ext/subghz"
#define CREATE_FROM_FILE_KEY_BITS    24U
#define CREATE_FROM_FILE_ERROR_LEN   128U

static const char SR_CHANNELS[SR_CHANNEL_COUNT] = {'A', 'B', 'C', 'D', 'E'};
static const char* const SR_COMMANDS[] = {"ON", "OFF"};
static const uint8_t socket_remote_file_icon[] = {
    0x00, 0x02, 0x01, 0x49, 0x02, 0x85, 0x02, 0xb5, 0x02, 0xb5, 0x02,
    0x01, 0x02, 0x32, 0x01, 0x30, 0x00, 0x30, 0x00, 0x30, 0x00,
};
/* Keep these per-stage counts explicit to match the fixed five-step search. */
static const uint8_t receiver_possible_counts[SR_DIP_COUNT + 1U] = {32, 16, 8, 4, 2, 1};

typedef enum {
    CreateFromFileErrorNone,
    CreateFromFileErrorNulByte,
    CreateFromFileErrorCrLineEnding,
    CreateFromFileErrorMalformedUtf8,
    CreateFromFileErrorIncompleteUtf8,
    CreateFromFileErrorInvalidKeyFormat,
    CreateFromFileErrorKeyTooLarge,
    CreateFromFileErrorUnsupportedFiletype,
    CreateFromFileErrorDuplicateFrequency,
    CreateFromFileErrorInvalidFrequency,
    CreateFromFileErrorDuplicatePreset,
    CreateFromFileErrorInvalidPreset,
    CreateFromFileErrorDuplicateProtocol,
    CreateFromFileErrorInvalidProtocol,
    CreateFromFileErrorDuplicateBit,
    CreateFromFileErrorInvalidBit,
    CreateFromFileErrorDuplicateKey,
    CreateFromFileErrorEmptyKey,
    CreateFromFileErrorEmptyRawData,
    CreateFromFileErrorMissingFrequency,
    CreateFromFileErrorMissingPreset,
    CreateFromFileErrorMissingKeyProtocol,
    CreateFromFileErrorMissingRawProtocol,
    CreateFromFileErrorMissingBit,
    CreateFromFileErrorMissingKey,
    CreateFromFileErrorMissingRawData,
    CreateFromFileErrorNoSelection,
    CreateFromFileErrorStorageUnavailable,
    CreateFromFileErrorFileHandleUnavailable,
    CreateFromFileErrorFileOpenFailed,
    CreateFromFileErrorEmptyFile,
    CreateFromFileErrorFileTooLarge,
    CreateFromFileErrorOutOfMemory,
    CreateFromFileErrorIncompleteRead,
    CreateFromFileErrorNoDecodableSignal,
    CreateFromFileErrorUnknown,
} CreateFromFileError;

static const char* const create_from_file_error_texts[] = {
    [CreateFromFileErrorNone] = "",
    [CreateFromFileErrorNulByte] = "The file contains a NUL byte.",
    [CreateFromFileErrorCrLineEnding] =
        "The file uses CR line endings; Unix LF endings are required.",
    [CreateFromFileErrorMalformedUtf8] = "The file contains malformed UTF-8.",
    [CreateFromFileErrorIncompleteUtf8] =
        "The file ends with an incomplete UTF-8 sequence.",
    [CreateFromFileErrorInvalidKeyFormat] =
        "Key must contain eight 2-digit hexadecimal bytes separated by spaces.",
    [CreateFromFileErrorKeyTooLarge] =
        "Key exceeds 24 bits; the first five bytes must be 00.",
    [CreateFromFileErrorUnsupportedFiletype] =
        "The first line must be Filetype: Flipper SubGhz Key File or "
        "Filetype: Flipper SubGhz RAW File.",
    [CreateFromFileErrorDuplicateFrequency] = "Frequency must appear exactly once.",
    [CreateFromFileErrorInvalidFrequency] = "Frequency must be exactly 433920000.",
    [CreateFromFileErrorDuplicatePreset] = "Preset must appear exactly once.",
    [CreateFromFileErrorInvalidPreset] =
        "Preset must be exactly FuriHalSubGhzPresetOok650Async.",
    [CreateFromFileErrorDuplicateProtocol] = "Protocol must appear exactly once.",
    [CreateFromFileErrorInvalidProtocol] =
        "Protocol must be Princeton for Key files or RAW for RAW files.",
    [CreateFromFileErrorDuplicateBit] = "Bit must appear exactly once.",
    [CreateFromFileErrorInvalidBit] = "Bit must be exactly 24.",
    [CreateFromFileErrorDuplicateKey] = "Key must appear exactly once.",
    [CreateFromFileErrorEmptyKey] = "Key must not be empty.",
    [CreateFromFileErrorEmptyRawData] = "RAW_Data must not be empty.",
    [CreateFromFileErrorMissingFrequency] = "Frequency: 433920000 is missing.",
    [CreateFromFileErrorMissingPreset] =
        "Preset: FuriHalSubGhzPresetOok650Async is missing.",
    [CreateFromFileErrorMissingKeyProtocol] = "Protocol: Princeton is missing.",
    [CreateFromFileErrorMissingRawProtocol] = "Protocol: RAW is missing.",
    [CreateFromFileErrorMissingBit] = "Bit: 24 is missing.",
    [CreateFromFileErrorMissingKey] = "Key is missing.",
    [CreateFromFileErrorMissingRawData] = "RAW_Data is missing.",
    [CreateFromFileErrorNoSelection] = "No file was selected.",
    [CreateFromFileErrorStorageUnavailable] = "The storage service is unavailable.",
    [CreateFromFileErrorFileHandleUnavailable] =
        "A file handle could not be allocated.",
    [CreateFromFileErrorFileOpenFailed] = "The selected file could not be opened.",
    [CreateFromFileErrorEmptyFile] = "The selected file is empty.",
    [CreateFromFileErrorFileTooLarge] = "The selected file is too large to read.",
    [CreateFromFileErrorOutOfMemory] =
        "Not enough memory is available to read the file.",
    [CreateFromFileErrorIncompleteRead] = "The selected file could not be read completely.",
    [CreateFromFileErrorNoDecodableSignal] =
        "RAW data contains no decodable 24-bit Princeton signal.",
    [CreateFromFileErrorUnknown] = "The file could not be validated.",
};

typedef enum {
    SceneMainMenu,
    SceneCreateDipConfig,
    SceneCreateRemoteName,
    SceneRemoteControl,
    SceneUniversal,
    SceneAnalyzeSender,
    SceneAnalyzeReceiver,
    SceneNameError,
    SceneDipConfigError,
    SceneReadFromFileError,
    SceneCreateFromFile,
    SceneCount,
} SocketRemoteScene;

typedef enum {
    ReceiverStageSelectChannel,
    ReceiverStageSelectState,
    ReceiverStageSending,
    ReceiverStageChannelScanSending,
    ReceiverStageFeedback,
    ReceiverStageIterationConfirm,
    ReceiverStageChannelScanFeedback,
    ReceiverStageComplete,
    ReceiverStageFailed,
    ReceiverStageTransmitError,
} ReceiverStage;

typedef enum {
    EventMenuCreate = 1,
    EventMenuCreateFromFile,
    EventMenuUniversal,
    EventMenuAnalyzeSender,
    EventMenuAnalyzeReceiver,
    EventMenuSavedBase = 100,
    EventDipInputBase = 200,
    EventNameConfirmed = 300,
    EventNameErrorOk = 301,
    EventAnalyzeSenderStatus = 400,
    EventAnalyzeSenderResult = 401,
    EventAnalyzeSenderScan = 402,
    EventAnalyzeSenderSave = 403,
    EventAnalyzeSenderTransmit = 404,
    EventRemoteTransmitFinished = 500,
    EventUniversalProgressDismiss = 501,
    EventDipConfigErrorOk = 502,
    EventUniversalLeft = 503,
    EventUniversalCenter = 504,
    EventUniversalSelect = 505,
    EventUniversalPaused = 507,
    EventUniversalRight = 508,
    EventUniversalProgressBase = 600,
    EventReceiverProgressBase = 700,
    EventReceiverInputBase = 800,
} SocketRemoteEvent;

typedef enum {
    TransmitTypeNone,
    TransmitTypeRemote,
    TransmitTypeUniversal,
    TransmitTypeReceiver,
    TransmitTypeSender,
    TransmitTypeRemoteHold,
} TransmitType;

typedef enum {
    CreateFromFileTypeUnknown,
    CreateFromFileTypeKey,
    CreateFromFileTypeRaw,
} CreateFromFileType;

typedef struct RemoteTransmitRequest RemoteTransmitRequest;

typedef struct {
    ViewDispatcher* dispatcher;
    SceneManager* scene_manager;
    Submenu* menu;
    View* view;
    TextInput* text_input;
    DialogsApp* dialogs;
    FuriString* create_from_file_result;
    FuriString* create_from_file_contents;
    FuriString* create_from_file_name;
    FuriString* create_from_file_payload;
    CreateFromFileType create_from_file_type;
    char create_from_file_error[CREATE_FROM_FILE_ERROR_LEN];
    FuriThread* sender_thread;
    FuriThread* transmit_thread;
    RemoteTransmitRequest* transmit_request;
    FuriEventFlag* sender_flags;
    FuriEventFlag* transmit_flags;
    FuriMutex* sender_mutex;
    FuriTimer* universal_progress_timer;
    Gui* gui;
    /* Five DIP positions packed into the low bits; bit 0 is position 0. */
    uint8_t dips;
    char name[NAME_LEN + 1];
    char remote_filename[REMOTE_FILENAME_LEN];
    char remote_files[MAX_REMOTES][REMOTE_FILENAME_LEN];
    char saved[MAX_REMOTES][NAME_LEN + 1];
    char status[32];
    char sender_result[SENDER_RESULT_LEN];
    char sender_pending_result[SENDER_RESULT_LEN];
    char sender_pending_status[32];
    uint8_t sender_decoded_dips;
    uint8_t sender_pending_dips;
    uint8_t sender_decoded_channel;
    uint8_t sender_pending_channel;
    uint8_t sender_decoded_command;
    uint8_t sender_pending_command;
    bool sender_decoded_dips_valid;
    bool sender_pending_dips_valid;
    uint8_t saved_count;
    uint8_t dip_pos;
    uint8_t channel;
    uint8_t command;
    uint8_t creation_progress;
    atomic_uchar universal_progress;
    atomic_uchar universal_last_sent_dips;
    uint8_t receiver_channel;
    uint8_t receiver_scan_channel;
    uint8_t receiver_state_selection;
    uint8_t receiver_current_state;
    uint8_t receiver_command;
    uint8_t receiver_position;
    uint8_t receiver_retry_position;
    uint8_t receiver_retry_mask;
    uint8_t receiver_retry_dips;
    uint8_t receiver_retry_state;
    uint8_t receiver_known_mask;
    uint8_t receiver_known_dips;
    uint8_t receiver_batch_progress;
    uint8_t receiver_batch_total;
    ReceiverStage receiver_stage;
    uint32_t pending_input;
    bool universal;
    TransmitType transmit_type;
    bool sender_return_to_result;
    bool universal_transmit_in_progress;
    bool universal_transmit_paused;
    bool universal_back_guard;
    atomic_bool universal_has_last_sent;
    bool universal_save_requested;
    bool transmit_abort_requested;
    bool receiver_testing_upper;
    bool receiver_back_requested;
    bool receiver_channel_scan_mode;
    bool receiver_confirm_requested;
    bool receiver_skip_requested;
    bool receiver_return_upper_requested;
    bool create_from_file_requested;
    bool create_from_file_flow;
    bool duplicate_name;
    bool creation_in_progress;
} App;

static void set_create_from_file_error(App* a, CreateFromFileError error) {
    snprintf(
        a->create_from_file_error,
        sizeof(a->create_from_file_error),
        "%s",
        create_from_file_error_texts[error]);
}

struct RemoteTransmitRequest {
    App* app;
    /* Snapshot the DIP range so the worker is independent of UI state. */
    uint8_t dips_start;
    uint8_t dips_end;
    uint8_t channel_index;
    uint8_t command_index;
    bool use_dips_filter;
    bool receiver_channel_scan;
    bool repeat_while_held;
    bool controlled_dips;
    uint8_t dips_mask;
    uint8_t dips_value;
};

/* Magenta is the Flipper's purple LED color. Keep the sequence static because
   notification_message() processes it asynchronously. */
static const NotificationSequence sequence_purple_send_start = {
    &message_blink_start_10,
    &message_blink_set_color_magenta,
    &message_do_not_reset,
    NULL,
};

static const NotificationSequence sequence_purple_send_stop = {
    &message_blink_stop,
    NULL,
};

static const NotificationSequence sequence_turquoise_receive_start = {
    &message_blink_start_10,
    &message_blink_set_color_cyan,
    &message_do_not_reset,
    NULL,
};

static const NotificationSequence sequence_turquoise_receive_stop = {
    &message_blink_stop,
    NULL,
};

static void set_purple_send_strobe(bool enabled) {
    NotificationApp* notification = furi_record_open(RECORD_NOTIFICATION);
    if(!notification) {
        if(enabled) FURI_LOG_W(TAG, "Notification service unavailable; send strobe skipped");
        return;
    }
    if(enabled)
        notification_message(notification, &sequence_purple_send_start);
    else
        notification_message(notification, &sequence_purple_send_stop);
    furi_record_close(RECORD_NOTIFICATION);
}

static void set_turquoise_receive_strobe(bool enabled) {
    NotificationApp* notification = furi_record_open(RECORD_NOTIFICATION);
    if(!notification) {
        if(enabled) FURI_LOG_W(TAG, "Notification service unavailable; receive strobe skipped");
        return;
    }
    if(enabled)
        notification_message(notification, &sequence_turquoise_receive_start);
    else
        notification_message(notification, &sequence_turquoise_receive_stop);
    furi_record_close(RECORD_NOTIFICATION);
}

static void menu_callback(void* ctx, uint32_t index);
static void draw(Canvas* c, void* ctx);
static bool input(InputEvent* e, void* ctx);
static void name_input_callback(void* ctx);
static void sort_remotes(App* a);
static bool remote_filename_to_name(
    const char* filename,
    char* remote_name,
    size_t remote_name_size);
static bool is_valid_utf8(
    const char* text,
    size_t size,
    CreateFromFileError* failure_error);

static void refresh_view(App* a) {
    if(!a || !a->view) return;

    /* view_get_model() acquires the mutex for ViewModelTypeLocking.
       view_commit_model() then releases it and optionally requests redraw.
       Calling view_commit_model() without first acquiring the model caused
       the Create scene to crash when it tried to refresh the display. */
    App** model = view_get_model(a->view);
    if(model) {
        *model = a;
        view_commit_model(a->view, true);
    }
}

typedef struct {
    FuriStreamBuffer* stream;
    volatile bool overrun;
} SenderCapture;

typedef struct {
    uint32_t high_duration;
    uint8_t bit_count;
    char bits[25];
} SocketFrameDecoder;

static void sender_publish_status(App* a, const char* status) {
    if(!a || !a->sender_mutex || !a->dispatcher) return;
    if(furi_mutex_acquire(a->sender_mutex, furi_ms_to_ticks(SENDER_MUTEX_TIMEOUT_MS)) !=
       FuriStatusOk) {
        FURI_LOG_E(TAG, "Failed to lock Analyze Sender status");
        return;
    }
    snprintf(a->sender_pending_status, sizeof(a->sender_pending_status), "%s", status);
    furi_mutex_release(a->sender_mutex);
    view_dispatcher_send_custom_event(a->dispatcher, EventAnalyzeSenderStatus);
}

static void sender_publish_result(
    App* a,
    const char* result,
    uint8_t dips,
    uint8_t channel,
    uint8_t command) {
    if(!a || !result || !sr_validate_dips(dips) ||
       !sr_validate_channel_command(channel, command) || !a->sender_mutex ||
       !a->dispatcher)
        return;
    bool changed = false;
    if(furi_mutex_acquire(a->sender_mutex, furi_ms_to_ticks(SENDER_MUTEX_TIMEOUT_MS)) !=
       FuriStatusOk) {
        FURI_LOG_E(TAG, "Failed to lock Analyze Sender result");
        return;
    }
    if(strcmp(a->sender_result, result) && strcmp(a->sender_pending_result, result)) {
        snprintf(a->sender_pending_result, sizeof(a->sender_pending_result), "%s", result);
        a->sender_pending_dips = dips;
        a->sender_pending_channel = channel;
        a->sender_pending_command = command;
        a->sender_pending_dips_valid = true;
        changed = true;
    }
    furi_mutex_release(a->sender_mutex);
    if(changed) view_dispatcher_send_custom_event(a->dispatcher, EventAnalyzeSenderResult);
}

static void sender_capture_callback(bool level, uint32_t duration, void* context) {
    SenderCapture* capture = context;
    LevelDuration sample = level_duration_make(level, duration);
    if(capture->overrun) {
        capture->overrun = false;
        sample = level_duration_reset();
    }
    if(furi_stream_buffer_send(capture->stream, &sample, sizeof(sample), 0) != sizeof(sample))
        capture->overrun = true;
}

static void sender_decode_socket_frame(App* a, SocketFrameDecoder* frame) {
    if(frame->bit_count == 24) {
        uint8_t dips;
        char channel;
        uint8_t command_index;
        if(sr_decode_codeword(frame->bits, &dips, &channel, &command_index)) {
            uint8_t channel_index = 0;
            while(channel_index < SR_CHANNEL_COUNT &&
                  SR_CHANNELS[channel_index] != channel)
                channel_index++;
            if(channel_index == SR_CHANNEL_COUNT ||
               command_index >= SR_COMMAND_COUNT) {
                FURI_LOG_E(TAG, "Decoded Socket Remote frame has invalid channel or command");
                frame->bit_count = 0;
                frame->bits[0] = 0;
                return;
            }
            const char* command_label = command_index == 0U ? "On" : "Off";
            char decoded[SENDER_RESULT_LEN];
            char dips_text[SR_DIP_TEXT_SIZE];
            if(!sr_format_dips(dips, dips_text)) return;
            snprintf(
                decoded,
                sizeof(decoded),
                "DIP: %s\nCommand: %c-%s",
                dips_text,
                channel,
                command_label);
            sender_publish_result(a, decoded, dips, channel_index, command_index);
            FURI_LOG_I(
                TAG,
                "Decoded Socket Remote frame: channel %c, command %s",
                channel,
                SR_COMMANDS[command_index]);
            furi_event_flag_set(a->sender_flags, SENDER_STOP_FLAG);
        }
    }
    frame->bit_count = 0;
    frame->bits[0] = 0;
}

static void
    sender_feed_socket_frame(App* a, SocketFrameDecoder* frame, bool level, uint32_t duration) {
    if(level) {
        frame->high_duration = duration;
        return;
    }

    if(duration > 5000U) {
        sender_decode_socket_frame(a, frame);
        frame->high_duration = 0;
        return;
    }

    char bit = 0;
    bool valid_bit = sr_decode_princeton_symbol(frame->high_duration, duration, &bit);
    frame->high_duration = 0;

    if(!valid_bit || frame->bit_count >= 24) {
        frame->bit_count = 0;
        frame->bits[0] = 0;
        return;
    }
    frame->bits[frame->bit_count++] = bit;
    frame->bits[frame->bit_count] = 0;
}

static int32_t analyze_sender_worker(void* context) {
    App* a = context;
    SenderCapture capture = {0};
    SocketFrameDecoder socket_frame = {0};
    FuriStreamBuffer* stream =
        furi_stream_buffer_alloc(sizeof(LevelDuration) * 1024U, sizeof(LevelDuration));
    const SubGhzDevice* device = NULL;
    bool devices_initialized = false;
    bool rx_started = false;
    bool receive_strobe_active = false;
    bool charge_suppressed = false;

    if(!stream) {
        FURI_LOG_E(TAG, "Failed to allocate Analyze Sender capture buffer");
        sender_publish_status(a, "Capture buffer failed");
        return -1;
    }
    capture.stream = stream;

    subghz_devices_init();
    devices_initialized = true;
    device = subghz_devices_get_by_name(SUBGHZ_DEVICE_CC1101_INT_NAME);
    if(!device) {
        FURI_LOG_E(TAG, "Internal Sub-GHz radio device unavailable for analysis");
        sender_publish_status(a, "Radio unavailable");
        goto cleanup;
    }
    if(!subghz_devices_is_frequency_valid(device, SR_ANALYZE_FREQUENCY)) {
        FURI_LOG_E(TAG, "433.92 MHz is not valid for the internal radio");
        sender_publish_status(a, "Frequency unavailable");
        goto cleanup;
    }

    subghz_devices_reset(device);
    subghz_devices_load_preset(device, FuriHalSubGhzPresetOok650Async, NULL);
    if(!subghz_devices_set_frequency(device, SR_ANALYZE_FREQUENCY)) {
        FURI_LOG_E(TAG, "Failed to set Analyze Sender frequency");
        sender_publish_status(a, "Frequency setup failed");
        goto cleanup;
    }

    furi_hal_power_suppress_charge_enter();
    charge_suppressed = true;
    subghz_devices_start_async_rx(device, sender_capture_callback, &capture);
    rx_started = true;
    set_turquoise_receive_strobe(true);
    receive_strobe_active = true;
    sender_publish_status(a, "Listening: 433.92 MHz");
    FURI_LOG_I(TAG, "Analyze Sender listening at 433.92 MHz");

    while((furi_event_flag_get(a->sender_flags) & SENDER_STOP_FLAG) == 0U) {
        LevelDuration sample;
        if(furi_stream_buffer_receive(stream, &sample, sizeof(sample), 50U) != sizeof(sample)) {
            continue;
        }
        if(level_duration_is_reset(sample)) {
            socket_frame.bit_count = 0;
            socket_frame.high_duration = 0;
            continue;
        }

        bool level = level_duration_get_level(sample);
        uint32_t duration = level_duration_get_duration(sample);
        sender_feed_socket_frame(a, &socket_frame, level, duration);
    }

cleanup:
    if(rx_started) {
        subghz_devices_stop_async_rx(device);
        FURI_LOG_I(TAG, "Analyze Sender reception stopped");
    }
    if(receive_strobe_active) set_turquoise_receive_strobe(false);
    if(device) subghz_devices_sleep(device);
    if(devices_initialized) subghz_devices_deinit();
    if(charge_suppressed) furi_hal_power_suppress_charge_exit();
    furi_stream_buffer_free(stream);
    return 0;
}

static void stop_analyze_sender(App* a) {
    if(!a || !a->sender_thread) return;
    furi_event_flag_set(a->sender_flags, SENDER_STOP_FLAG);
    furi_thread_join(a->sender_thread);
    furi_thread_free(a->sender_thread);
    a->sender_thread = NULL;
}

static bool remote_name_is_valid(const char* remote_name) {
    if(!remote_name || !remote_name[0]) return false;

    size_t name_size = strlen(remote_name);
    if(name_size > NAME_LEN || strcmp(remote_name, ".") == 0 ||
       strcmp(remote_name, "..") == 0 || remote_name[name_size - 1U] == '.' ||
       remote_name[name_size - 1U] == ' ')
        return false;

    CreateFromFileError failure_error = CreateFromFileErrorUnknown;
    if(!is_valid_utf8(remote_name, name_size, &failure_error)) return false;
    for(size_t i = 0; i < name_size; i++) {
        unsigned char ch = (unsigned char)remote_name[i];
        if(ch < 0x20U || ch == 0x7FU || ch == '/' || ch == '\\' || ch == ':' ||
           ch == '*' || ch == '?' || ch == '"' || ch == '<' || ch == '>' || ch == '|')
            return false;
    }
    return true;
}

static bool remote_filename_to_name(
    const char* filename,
    char* remote_name,
    size_t remote_name_size) {
    if(!filename || !remote_name || remote_name_size == 0) return false;
    size_t filename_size = strlen(filename);
    if(filename_size <= REMOTE_EXTENSION_LEN ||
       strcasecmp(filename + filename_size - REMOTE_EXTENSION_LEN, REMOTE_EXTENSION) != 0)
        return false;

    size_t name_size = filename_size - REMOTE_EXTENSION_LEN;
    if(name_size > NAME_LEN || name_size >= remote_name_size) return false;
    memcpy(remote_name, filename, name_size);
    remote_name[name_size] = '\0';
    return remote_name_is_valid(remote_name);
}

static int8_t remote_name_exists(App* a, const char* name) {
    for(uint8_t i = 0; i < a->saved_count; i++)
        if(strcasecmp(a->saved[i], name) == 0) return 1;

    Storage* storage = furi_record_open(RECORD_STORAGE);
    if(!storage) {
        FURI_LOG_E(TAG, "Failed to open storage for duplicate-name check");
        return -1;
    }
    if(!storage_common_exists(storage, SR_REMOTE_ROOT)) {
        furi_record_close(RECORD_STORAGE);
        return 0;
    }

    File* dir = storage_file_alloc(storage);
    if(!dir) {
        FURI_LOG_E(TAG, "Failed to allocate remote directory handle");
        furi_record_close(RECORD_STORAGE);
        return -1;
    }
    if(!storage_dir_open(dir, SR_REMOTE_ROOT)) {
        FURI_LOG_E(TAG, "Failed to open remote directory for duplicate-name check");
        storage_file_free(dir);
        furi_record_close(RECORD_STORAGE);
        return -1;
    }

    int8_t result = 0;
    FileInfo info;
    char entry[REMOTE_FILENAME_LEN];
    while(result == 0 && storage_dir_read(dir, &info, entry, sizeof(entry))) {
        char display_name[NAME_LEN + 1];
        if(!(info.flags & FSF_DIRECTORY) &&
           remote_filename_to_name(entry, display_name, sizeof(display_name)) &&
           strcasecmp(display_name, name) == 0)
            result = 1;
    }
    storage_dir_close(dir);
    storage_file_free(dir);
    furi_record_close(RECORD_STORAGE);
    return result;
}

static bool ensure_remote_root(Storage* storage) {
    static const char* const directories[] = {
        "/ext/apps_data",
        SR_REMOTE_ROOT,
    };
    for(size_t i = 0; i < sizeof(directories) / sizeof(directories[0]); i++) {
        if(storage_common_exists(storage, directories[i])) continue;
        FS_Error error = storage_common_mkdir(storage, directories[i]);
        if(error != FSE_OK && !storage_common_exists(storage, directories[i])) {
            FURI_LOG_E(
                TAG,
                "Failed to create remote directory %s: %s",
                directories[i],
                storage_error_get_desc(error));
            return false;
        }
    }
    return true;
}

static bool create_remote(App* a) {
    FURI_LOG_I(TAG, "Starting remote creation");
    int8_t name_exists = remote_name_exists(a, a->name);
    if(name_exists < 0) {
        FURI_LOG_E(TAG, "Cannot check remote name because storage is unavailable");
        return false;
    }
    if(name_exists > 0) {
        a->duplicate_name = true;
        FURI_LOG_W(TAG, "Remote creation rejected because the name already exists");
        return false;
    }
    if(!remote_name_is_valid(a->name)) {
        FURI_LOG_E(TAG, "Remote name is not a valid UTF-8 filename");
        return false;
    }
    int filename_length = snprintf(
        a->remote_filename,
        sizeof(a->remote_filename),
        "%s%s",
        a->name,
        REMOTE_EXTENSION);
    if(filename_length <= 0 || (size_t)filename_length >= sizeof(a->remote_filename)) {
        FURI_LOG_E(TAG, "Remote filename exceeds supported size");
        return false;
    }

    char path[REMOTE_PATH_LEN];
    int path_length = snprintf(path, sizeof(path), "%s/%s", SR_REMOTE_ROOT, a->remote_filename);
    if(path_length <= 0 || (size_t)path_length >= sizeof(path)) {
        FURI_LOG_E(TAG, "Remote file path exceeds buffer capacity");
        return false;
    }

    Storage* storage = furi_record_open(RECORD_STORAGE);
    if(!storage) {
        FURI_LOG_E(TAG, "Failed to open storage for remote creation");
        return false;
    }
    bool ok = ensure_remote_root(storage);
    File* file = NULL;
    bool created = false;
    if(ok) {
        file = storage_file_alloc(storage);
        if(!file) {
            FURI_LOG_E(TAG, "Failed to allocate remote file handle");
            ok = false;
        }
    }
    if(ok) {
        if(!storage_file_open(file, path, FSAM_WRITE, FSOM_CREATE_NEW)) {
            FURI_LOG_E(TAG, "Failed to create remote file %s", path);
            ok = false;
        } else {
            created = true;
        }
    }
    if(ok) {
        uint64_t key_data;
        if(!sr_make_key_data(a->dips, 0U, 0U, &key_data)) {
            FURI_LOG_E(TAG, "Cannot encode invalid remote DIP configuration");
            ok = false;
        } else {
            uint8_t key_bytes[sizeof(uint64_t)];
            for(size_t i = 0; i < sizeof(key_bytes); i++)
                key_bytes[sizeof(key_bytes) - i - 1U] = (uint8_t)(key_data >> (i * 8U));
            char contents[192];
            int contents_length = snprintf(
                contents,
                sizeof(contents),
                "Filetype: Flipper SubGhz Key File\n"
                "Version: 1\n"
                "Frequency: 433920000\n"
                "Preset: FuriHalSubGhzPresetOok650Async\n"
                "Protocol: Princeton\n"
                "Bit: 24\n"
                "Key: %02X %02X %02X %02X %02X %02X %02X %02X\n"
                "TE: 330\n"
                "Guard_time: 31\n",
                key_bytes[0],
                key_bytes[1],
                key_bytes[2],
                key_bytes[3],
                key_bytes[4],
                key_bytes[5],
                key_bytes[6],
                key_bytes[7]);
            if(contents_length <= 0 || (size_t)contents_length >= sizeof(contents) ||
               storage_file_write(file, contents, (uint32_t)contents_length) !=
                   (uint32_t)contents_length) {
                FURI_LOG_E(TAG, "Failed to write Sub-GHz remote file %s", path);
                ok = false;
            }
        }
    }
    if(file) {
        if(created) storage_file_close(file);
        storage_file_free(file);
    }
    if(!ok && created) {
        FS_Error error = storage_common_remove(storage, path);
        if(error != FSE_OK)
            FURI_LOG_W(
                TAG, "Failed to remove incomplete remote file %s: %s", path,
                storage_error_get_desc(error));
    }
    furi_record_close(RECORD_STORAGE);
    if(!ok) return false;

    a->creation_progress = 100;
    if(a->saved_count < MAX_REMOTES) {
        uint8_t i = a->saved_count++;
        snprintf(a->saved[i], sizeof(a->saved[i]), "%s", a->name);
        snprintf(a->remote_files[i], sizeof(a->remote_files[i]), "%s", a->remote_filename);
    } else {
        FURI_LOG_W(TAG, "Remote saved on disk but menu list is full");
    }
    sort_remotes(a);
    FURI_LOG_I(TAG, "Remote creation completed");
    return true;
}

static void sort_remotes(App* a) {
    for(uint8_t i = 1; i < a->saved_count; i++) {
        char name[NAME_LEN + 1];
        char filename[REMOTE_FILENAME_LEN];
        snprintf(name, sizeof(name), "%s", a->saved[i]);
        snprintf(filename, sizeof(filename), "%s", a->remote_files[i]);

        int8_t j = i - 1;
        while(j >= 0 && strcasecmp(a->saved[j], name) > 0) {
            snprintf(a->saved[j + 1], sizeof(a->saved[j + 1]), "%s", a->saved[j]);
            snprintf(
                a->remote_files[j + 1],
                sizeof(a->remote_files[j + 1]),
                "%s",
                a->remote_files[j]);
            j--;
        }
        snprintf(a->saved[j + 1], sizeof(a->saved[j + 1]), "%s", name);
        snprintf(
            a->remote_files[j + 1],
            sizeof(a->remote_files[j + 1]),
            "%s",
            filename);
    }
}

static void load_remotes(App* a) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    if(!storage) {
        FURI_LOG_E(TAG, "Failed to open storage while loading remotes");
        return;
    }
    File* dir = storage_file_alloc(storage);
    if(!dir) {
        FURI_LOG_E(TAG, "Failed to allocate remote directory handle");
        furi_record_close(RECORD_STORAGE);
        return;
    }
    if(storage_dir_open(dir, SR_REMOTE_ROOT)) {
        FileInfo info;
        char filename[REMOTE_FILENAME_LEN];
        while(a->saved_count < MAX_REMOTES &&
              storage_dir_read(dir, &info, filename, sizeof(filename))) {
            if(info.flags & FSF_DIRECTORY) continue;

            char display_name[NAME_LEN + 1];
            if(!remote_filename_to_name(filename, display_name, sizeof(display_name))) {
                FURI_LOG_W(TAG, "Ignoring remote file with invalid name: %s", filename);
                continue;
            }
            uint8_t i = a->saved_count++;
            snprintf(a->saved[i], sizeof(a->saved[i]), "%s", display_name);
            snprintf(a->remote_files[i], sizeof(a->remote_files[i]), "%s", filename);
        }
        storage_dir_close(dir);
    } else if(storage_common_exists(storage, SR_REMOTE_ROOT)) {
        FURI_LOG_E(TAG, "Failed to open remote directory");
    }
    storage_file_free(dir);
    furi_record_close(RECORD_STORAGE);
    sort_remotes(a);
}

static void scene_main_menu_on_enter(void* context) {
    App* a = context;
    submenu_reset(a->menu);
    submenu_add_item(a->menu, "Create Remote", EventMenuCreate, menu_callback, a);
    submenu_add_item(
        a->menu, "Create From File", EventMenuCreateFromFile, menu_callback, a);
    submenu_add_item(a->menu, "Universal Remote", EventMenuUniversal, menu_callback, a);
    submenu_add_item(a->menu, "Analyze Sender", EventMenuAnalyzeSender, menu_callback, a);
    submenu_add_item(a->menu, "Analyze Receiver", EventMenuAnalyzeReceiver, menu_callback, a);
    for(uint8_t i = 0; i < a->saved_count; i++)
        submenu_add_item(a->menu, a->saved[i], EventMenuSavedBase + i, menu_callback, a);

    uint32_t selected = scene_manager_get_scene_state(a->scene_manager, SceneMainMenu);
    uint32_t item_count = 5U + (uint32_t)a->saved_count;
    if(item_count > 0U && selected >= item_count) selected = item_count - 1U;
    submenu_set_selected_item(a->menu, selected);

    view_dispatcher_switch_to_view(a->dispatcher, VIEW_MENU);
}

static bool create_from_file_item_loader(
    FuriString* path,
    void* context,
    uint8_t** icon,
    FuriString* item_name) {
    UNUSED(context);
    UNUSED(item_name);
    if(!path || !icon || !furi_string_end_withi(path, ".sub")) return false;

    memset(*icon, 0, 32);
    memcpy(*icon, socket_remote_file_icon, sizeof(socket_remote_file_icon));
    return true;
}

static bool open_create_from_file_browser(App* a) {
    if(!a || !a->dialogs || !a->create_from_file_result) {
        FURI_LOG_E(TAG, "Create From File: browser unavailable");
        return false;
    }

    FuriString* initial_path = furi_string_alloc_set_str(CREATE_FROM_FILE_PATH);
    if(!initial_path) {
        FURI_LOG_E(TAG, "Create From File: failed to allocate initial browser path");
        return false;
    }
    furi_string_reset(a->create_from_file_result);

    DialogsFileBrowserOptions options;
    dialog_file_browser_set_basic_options(&options, NULL, NULL);
    options.base_path = CREATE_FROM_FILE_PATH;
    options.item_loader_callback = create_from_file_item_loader;
    options.item_loader_context = NULL;
    bool selected = dialog_file_browser_show(
        a->dialogs,
        a->create_from_file_result,
        initial_path,
        &options);
    furi_string_free(initial_path);
    return selected;
}

static bool is_valid_utf8(
    const char* text,
    size_t size,
    CreateFromFileError* failure_error) {
    FuriStringUTF8State state = FuriStringUTF8StateStarting;
    FuriStringUnicodeValue unicode = 0;
    for(size_t i = 0; i < size; i++) {
        if(text[i] == '\0') {
            *failure_error = CreateFromFileErrorNulByte;
            return false;
        }
        if(text[i] == '\r') {
            *failure_error = CreateFromFileErrorCrLineEnding;
            return false;
        }
        furi_string_utf8_decode(text[i], &state, &unicode);
        if(state == FuriStringUTF8StateError) {
            *failure_error = CreateFromFileErrorMalformedUtf8;
            return false;
        }
    }
    if(state != FuriStringUTF8StateStarting) {
        *failure_error = CreateFromFileErrorIncompleteUtf8;
        return false;
    }
    return true;
}

static bool line_equals(const char* line, size_t line_size, const char* expected) {
    size_t expected_size = strlen(expected);
    return line_size == expected_size && memcmp(line, expected, expected_size) == 0;
}

static bool line_value(
    const char* line,
    size_t line_size,
    const char* prefix,
    const char** value,
    size_t* value_size) {
    size_t prefix_size = strlen(prefix);
    if(line_size <= prefix_size || memcmp(line, prefix, prefix_size) != 0) return false;

    *value = line + prefix_size;
    *value_size = line_size - prefix_size;
    return true;
}

static int8_t hex_value(char value) {
    if(value >= '0' && value <= '9') return value - '0';
    if(value >= 'A' && value <= 'F') return value - 'A' + 10;
    if(value >= 'a' && value <= 'f') return value - 'a' + 10;
    return -1;
}

static bool parse_princeton_key(
    const char* key,
    size_t key_size,
    uint32_t* key_value,
    CreateFromFileError* failure_error) {
    bool spaced = key_size == 23U;
    if(!spaced && key_size != 16U) {
        *failure_error = CreateFromFileErrorInvalidKeyFormat;
        return false;
    }

    uint32_t parsed = 0;
    uint8_t nonzero_prefix_bytes = 0;
    for(uint8_t i = 0; i < 8U; i++) {
        size_t offset = spaced ? (size_t)i * 3U : (size_t)i * 2U;
        if(spaced && i > 0 && key[offset - 1U] != ' ') {
            *failure_error = CreateFromFileErrorInvalidKeyFormat;
            return false;
        }

        int8_t high = hex_value(key[offset]);
        int8_t low = hex_value(key[offset + 1U]);
        if(high < 0 || low < 0) {
            *failure_error = CreateFromFileErrorInvalidKeyFormat;
            return false;
        }

        uint8_t byte = (uint8_t)((high << 4) | low);
        if(i < 5U && byte != 0) nonzero_prefix_bytes++;
        parsed = (parsed << 8) | byte;
    }

    if(nonzero_prefix_bytes > 0) {
        *failure_error = CreateFromFileErrorKeyTooLarge;
        return false;
    }

    *key_value = parsed & 0xFFFFFFU;
    return true;
}

static bool validate_create_from_file_contents(
    App* a,
    const char* contents,
    size_t contents_size,
    CreateFromFileError* failure_error) {
    static const char key_file_header[] = "Filetype: Flipper SubGhz Key File";
    static const char raw_file_header[] = "Filetype: Flipper SubGhz RAW File";
    static const char frequency_line[] = "Frequency: 433920000";
    static const char preset_line[] = "Preset: FuriHalSubGhzPresetOok650Async";
    static const char key_protocol_line[] = "Protocol: Princeton";
    static const char raw_protocol_line[] = "Protocol: RAW";
    static const char bit_line[] = "Bit: 24";
    static const char key_prefix[] = "Key: ";
    static const char raw_data_prefix[] = "RAW_Data: ";
    static const char frequency_prefix[] = "Frequency: ";
    static const char preset_prefix[] = "Preset: ";
    static const char protocol_prefix[] = "Protocol: ";
    static const char bit_prefix[] = "Bit: ";

    size_t line_start = 0;
    size_t line_number = 0;
    bool frequency_found = false;
    bool preset_found = false;
    bool protocol_found = false;
    bool bit_found = false;
    bool payload_found = false;
    const char* payload = NULL;
    size_t payload_size = 0;
    CreateFromFileType file_type = CreateFromFileTypeUnknown;

    while(line_start < contents_size) {
        const char* line_end = memchr(contents + line_start, '\n', contents_size - line_start);
        size_t line_size =
            line_end ? (size_t)(line_end - (contents + line_start)) :
                       contents_size - line_start;
        const char* line = contents + line_start;

        if(line_number == 0) {
            if(line_equals(line, line_size, key_file_header))
                file_type = CreateFromFileTypeKey;
            else if(line_equals(line, line_size, raw_file_header))
                file_type = CreateFromFileTypeRaw;
            else {
                *failure_error = CreateFromFileErrorUnsupportedFiletype;
                return false;
            }
        } else if(line_equals(line, line_size, frequency_line)) {
            if(frequency_found) {
                *failure_error = CreateFromFileErrorDuplicateFrequency;
                return false;
            }
            frequency_found = true;
        } else if(line_value(
                      line, line_size, frequency_prefix, &payload, &payload_size)) {
            *failure_error = CreateFromFileErrorInvalidFrequency;
            return false;
        } else if(line_equals(line, line_size, preset_line)) {
            if(preset_found) {
                *failure_error = CreateFromFileErrorDuplicatePreset;
                return false;
            }
            preset_found = true;
        } else if(line_value(line, line_size, preset_prefix, &payload, &payload_size)) {
            *failure_error = CreateFromFileErrorInvalidPreset;
            return false;
        } else if(file_type == CreateFromFileTypeKey &&
                  line_equals(line, line_size, key_protocol_line)) {
            if(protocol_found) {
                *failure_error = CreateFromFileErrorDuplicateProtocol;
                return false;
            }
            protocol_found = true;
        } else if(file_type == CreateFromFileTypeRaw &&
                  line_equals(line, line_size, raw_protocol_line)) {
            if(protocol_found) {
                *failure_error = CreateFromFileErrorDuplicateProtocol;
                return false;
            }
            protocol_found = true;
        } else if(line_value(line, line_size, protocol_prefix, &payload, &payload_size)) {
            *failure_error = CreateFromFileErrorInvalidProtocol;
            return false;
        } else if(file_type == CreateFromFileTypeKey &&
                  line_equals(line, line_size, bit_line)) {
            if(bit_found) {
                *failure_error = CreateFromFileErrorDuplicateBit;
                return false;
            }
            bit_found = true;
        } else if(file_type == CreateFromFileTypeKey &&
                  line_value(line, line_size, bit_prefix, &payload, &payload_size)) {
            *failure_error = CreateFromFileErrorInvalidBit;
            return false;
        } else if(file_type == CreateFromFileTypeKey &&
                  line_value(line, line_size, key_prefix, &payload, &payload_size)) {
            if(payload_found) {
                *failure_error = CreateFromFileErrorDuplicateKey;
                return false;
            }
            if(payload_size == 0) {
                *failure_error = CreateFromFileErrorEmptyKey;
                return false;
            }
            uint32_t key_value;
            if(!parse_princeton_key(
                   payload, payload_size, &key_value, failure_error))
                return false;
            payload_found = true;
        } else if(file_type == CreateFromFileTypeRaw &&
                  line_value(
                      line, line_size, raw_data_prefix, &payload, &payload_size)) {
            if(payload_size == 0) {
                *failure_error = CreateFromFileErrorEmptyRawData;
                return false;
            }
            if(payload_size > INT_MAX) {
                *failure_error = CreateFromFileErrorFileTooLarge;
                return false;
            }
            if(payload_found) furi_string_cat_str(a->create_from_file_payload, " ");
            int appended = furi_string_cat_printf(
                a->create_from_file_payload, "%.*s", (int)payload_size, payload);
            if(appended < 0 || (size_t)appended != payload_size) {
                *failure_error = CreateFromFileErrorOutOfMemory;
                return false;
            }
            payload_found = true;
        }

        line_number++;
        if(!line_end) break;
        line_start = (size_t)(line_end - contents) + 1U;
    }

    if(file_type == CreateFromFileTypeUnknown) {
        *failure_error = CreateFromFileErrorUnsupportedFiletype;
        return false;
    }
    if(!frequency_found) {
        *failure_error = CreateFromFileErrorMissingFrequency;
        return false;
    }
    if(!preset_found) {
        *failure_error = CreateFromFileErrorMissingPreset;
        return false;
    }
    if(!protocol_found) {
        *failure_error = file_type == CreateFromFileTypeKey ?
                              CreateFromFileErrorMissingKeyProtocol :
                              CreateFromFileErrorMissingRawProtocol;
        return false;
    }
    if(file_type == CreateFromFileTypeKey && !bit_found) {
        *failure_error = CreateFromFileErrorMissingBit;
        return false;
    }
    if(!payload_found) {
        *failure_error = file_type == CreateFromFileTypeKey ?
                              CreateFromFileErrorMissingKey :
                              CreateFromFileErrorMissingRawData;
        return false;
    }

    a->create_from_file_type = file_type;
    if(file_type == CreateFromFileTypeKey)
        furi_string_set_strn(a->create_from_file_payload, payload, payload_size);
    return true;
}

static bool read_create_from_file(App* a) {
    if(!a || !a->create_from_file_result || !a->create_from_file_contents ||
       !a->create_from_file_name || !a->create_from_file_payload)
        return false;

    furi_string_reset(a->create_from_file_contents);
    furi_string_reset(a->create_from_file_name);
    furi_string_reset(a->create_from_file_payload);
    a->create_from_file_type = CreateFromFileTypeUnknown;
    a->create_from_file_error[0] = '\0';
    const char* path = furi_string_get_cstr(a->create_from_file_result);
    if(!path || !path[0]) {
        set_create_from_file_error(a, CreateFromFileErrorNoSelection);
        return false;
    }

    FURI_LOG_I(TAG, "Create From File: validating %s", path);
    Storage* storage = furi_record_open(RECORD_STORAGE);
    if(!storage) {
        FURI_LOG_E(TAG, "Failed to open storage for Create From File");
        set_create_from_file_error(a, CreateFromFileErrorStorageUnavailable);
        return false;
    }

    File* file = storage_file_alloc(storage);
    bool valid = false;
    if(!file) {
        set_create_from_file_error(a, CreateFromFileErrorFileHandleUnavailable);
    } else if(!storage_file_open(file, path, FSAM_READ, FSOM_OPEN_EXISTING)) {
        set_create_from_file_error(a, CreateFromFileErrorFileOpenFailed);
    } else {
        uint64_t file_size = storage_file_size(file);
        if(file_size == 0) {
            set_create_from_file_error(a, CreateFromFileErrorEmptyFile);
        } else if(file_size > SIZE_MAX - 1U) {
            set_create_from_file_error(a, CreateFromFileErrorFileTooLarge);
        } else {
            char* contents = malloc((size_t)file_size + 1U);
            if(!contents) {
                set_create_from_file_error(a, CreateFromFileErrorOutOfMemory);
            } else {
                size_t offset = 0;
                while(offset < (size_t)file_size) {
                    size_t read = storage_file_read(
                        file, contents + offset, (size_t)file_size - offset);
                    if(!read) break;
                    offset += read;
                }
                contents[(size_t)file_size] = '\0';

                CreateFromFileError failure_error = CreateFromFileErrorUnknown;
                valid = offset == (size_t)file_size;
                if(!valid) {
                    failure_error = CreateFromFileErrorIncompleteRead;
                } else if(!is_valid_utf8(
                              contents, (size_t)file_size, &failure_error)) {
                    valid = false;
                } else if(!validate_create_from_file_contents(
                              a, contents, (size_t)file_size, &failure_error)) {
                    valid = false;
                }
                if(valid) {
                    furi_string_set_strn(
                        a->create_from_file_contents,
                        contents,
                        (size_t)file_size);
                    FuriString* selected_path =
                        furi_string_alloc_set(a->create_from_file_result);
                    path_extract_filename(
                        selected_path, a->create_from_file_name, true);
                    furi_string_free(selected_path);
                    FURI_LOG_I(
                        TAG,
                        "Create From File: validation succeeded for %s",
                        path);
                } else {
                    FURI_LOG_W(
                        TAG,
                        "Create From File: validation failed for %s: %s",
                        path,
                        create_from_file_error_texts[failure_error]);
                    set_create_from_file_error(a, failure_error);
                }
                free(contents);
            }
        }
    }

    if(file) {
        storage_file_close(file);
        storage_file_free(file);
    }
    furi_record_close(RECORD_STORAGE);
    return valid;
}

static bool decode_create_from_file_signal(App* a) {
    uint8_t dips;
    uint8_t channel;
    uint8_t command;
    if(a->create_from_file_type == CreateFromFileTypeKey) {
        const char* key = furi_string_get_cstr(a->create_from_file_payload);
        uint32_t key_value;
        CreateFromFileError failure_error = CreateFromFileErrorUnknown;
        if(!parse_princeton_key(
               key,
               furi_string_size(a->create_from_file_payload),
               &key_value,
               &failure_error)) {
            FURI_LOG_W(
                TAG,
                "Create From File: key parsing failed: %s",
                create_from_file_error_texts[failure_error]);
            set_create_from_file_error(a, failure_error);
            return false;
        }
        if(!sr_decode_key_data(key_value, &dips, &channel, &command)) {
            FURI_LOG_W(
                TAG,
                "Create From File: key does not match the generated Princeton key layout: %s",
                key);
            set_create_from_file_error(a, CreateFromFileErrorUnknown);
            return false;
        }
    } else if(a->create_from_file_type == CreateFromFileTypeRaw) {
        if(!sr_decode_raw_princeton(
               furi_string_get_cstr(a->create_from_file_payload),
               furi_string_size(a->create_from_file_payload),
               &dips,
               &channel,
               &command)) {
            FURI_LOG_I(TAG, "Create From File: no decodable Princeton frame in RAW data");
            set_create_from_file_error(a, CreateFromFileErrorNoDecodableSignal);
            return false;
        }
    } else {
        set_create_from_file_error(a, CreateFromFileErrorUnsupportedFiletype);
        return false;
    }

    a->dips = dips;
    a->channel = channel;
    a->command = command;
    snprintf(
        a->name,
        sizeof(a->name),
        "%s",
        furi_string_get_cstr(a->create_from_file_name));
    return true;
}

static bool load_remote_key(App* a) {
    char path[REMOTE_PATH_LEN];
    int path_length = snprintf(
        path, sizeof(path), "%s/%s", SR_REMOTE_ROOT, a->remote_filename);
    if(path_length <= 0 || (size_t)path_length >= sizeof(path)) {
        FURI_LOG_E(TAG, "Remote file path exceeds buffer capacity");
        return false;
    }

    furi_string_set_str(a->create_from_file_result, path);
    bool loaded = read_create_from_file(a) &&
                  a->create_from_file_type == CreateFromFileTypeKey &&
                  decode_create_from_file_signal(a);
    furi_string_reset(a->create_from_file_result);
    if(!loaded) {
        FURI_LOG_E(
            TAG,
            "Failed to load remote key from %s: %s",
            path,
            a->create_from_file_error[0] ? a->create_from_file_error :
                                            "not a valid key file");
    }
    return loaded;
}

static bool scene_main_menu_on_event(void* context, SceneManagerEvent event) {
    App* a = context;
    if(event.type != SceneManagerEventTypeCustom) return false;
    if(event.event == EventMenuCreate) {
        a->dips = 0;
        scene_manager_next_scene(a->scene_manager, SceneCreateDipConfig);
        return true;
    }
    if(event.event == EventMenuCreateFromFile) {
        a->create_from_file_requested = true;
        a->create_from_file_flow = false;
        view_dispatcher_send_to_back(a->dispatcher);
        view_dispatcher_stop(a->dispatcher);
        return true;
    }
    if(event.event == EventMenuUniversal) {
        scene_manager_next_scene(a->scene_manager, SceneUniversal);
        return true;
    }
    if(event.event == EventMenuAnalyzeSender) {
        scene_manager_next_scene(a->scene_manager, SceneAnalyzeSender);
        return true;
    }
    if(event.event == EventMenuAnalyzeReceiver) {
        scene_manager_next_scene(a->scene_manager, SceneAnalyzeReceiver);
        return true;
    }
    if(event.event >= (uint32_t)EventMenuSavedBase &&
       event.event < ((uint32_t)EventMenuSavedBase + (uint32_t)a->saved_count)) {
        uint8_t i = event.event - EventMenuSavedBase;
        snprintf(a->name, sizeof(a->name), "%s", a->saved[i]);
        snprintf(a->remote_filename, sizeof(a->remote_filename), "%s", a->remote_files[i]);
        scene_manager_next_scene(a->scene_manager, SceneRemoteControl);
        return true;
    }
    return false;
}
static void scene_main_menu_on_exit(void* context) {
    App* a = context;
    /* Save the visible row before rebuilding the submenu on the next entry. */
    scene_manager_set_scene_state(
        a->scene_manager, SceneMainMenu, submenu_get_selected_item(a->menu));
    submenu_reset(a->menu);
}

static void scene_create_dip_on_enter(void* context) {
    App* a = context;
    a->dip_pos = 0;
    a->status[0] = 0;
    view_set_orientation(a->view, ViewOrientationHorizontal);
    view_dispatcher_switch_to_view(a->dispatcher, VIEW_REMOTE);
    refresh_view(a);
}
static bool scene_create_dip_on_event(void* context, SceneManagerEvent event) {
    App* a = context;
    if(event.type != SceneManagerEventTypeCustom) return false;
    uint32_t key = event.event - EventDipInputBase;
    switch(key) {
    case InputKeyLeft:
        a->dip_pos = a->dip_pos ? a->dip_pos - 1U : SR_DIP_COUNT - 1U;
        break;
    case InputKeyRight:
        a->dip_pos = (a->dip_pos + 1U) % SR_DIP_COUNT;
        break;
    case InputKeyUp:
    case InputKeyDown:
        a->dips ^= (uint8_t)(1U << a->dip_pos);
        break;
    case InputKeyOk: {
        char dips_text[SR_DIP_TEXT_SIZE];
        if(!sr_format_dips(a->dips, dips_text)) {
            FURI_LOG_E(TAG, "Cannot continue remote creation with invalid DIP values");
            return true;
        }
        snprintf(a->name, sizeof(a->name), "%s", dips_text);
    }
        scene_manager_next_scene(a->scene_manager, SceneCreateRemoteName);
        return true;
    default:
        return false;
    }
    refresh_view(a);
    return true;
}
static void scene_create_dip_on_exit(void* context) {
    UNUSED(context);
}

static void scene_create_from_file_on_enter(void* context) {
    App* a = context;
    a->dip_pos = SR_DIP_COUNT;
    a->status[0] = 0;
    view_set_orientation(a->view, ViewOrientationHorizontal);
    view_dispatcher_switch_to_view(a->dispatcher, VIEW_REMOTE);
    refresh_view(a);
}

static bool scene_create_from_file_on_event(void* context, SceneManagerEvent event) {
    App* a = context;
    if(event.type != SceneManagerEventTypeCustom ||
       event.event != EventDipInputBase + InputKeyOk)
        return false;

    snprintf(
         a->name,
         sizeof(a->name),
         "%s",
         furi_string_get_cstr(a->create_from_file_name));
    scene_manager_next_scene(a->scene_manager, SceneCreateRemoteName);
    return true;
}

static void scene_create_from_file_on_exit(void* context) {
    UNUSED(context);
}

static void scene_name_on_enter(void* context) {
    App* a = context;
    /* Start with a clean TextInput model. clear_default_text=true makes the
       suggested DIP-based name a replaceable default instead of forcing the
       user to delete it character by character. */
    text_input_reset(a->text_input);
    text_input_set_header_text(a->text_input, "Remote name");
    text_input_set_result_callback(
        a->text_input, name_input_callback, a, a->name, sizeof(a->name), true);
    view_dispatcher_switch_to_view(a->dispatcher, VIEW_NAME);
}
static bool scene_name_on_event(void* context, SceneManagerEvent event) {
    App* a = context;
    if(event.type == SceneManagerEventTypeCustom && event.event == EventNameConfirmed) {
        if(!a->name[0]) {
            FURI_LOG_W(TAG, "Remote creation rejected because name is empty");
            snprintf(a->status, sizeof(a->status), "Name required");
            return true;
        }
        int8_t name_exists = remote_name_exists(a, a->name);
        if(name_exists < 0) {
            FURI_LOG_E(TAG, "Remote creation blocked by duplicate-name check failure");
            a->duplicate_name = false;
            snprintf(a->status, sizeof(a->status), "Storage unavailable");
            scene_manager_next_scene(a->scene_manager, SceneNameError);
            return true;
        }
        a->duplicate_name = name_exists > 0;
        if(a->duplicate_name) {
            FURI_LOG_W(TAG, "Remote creation rejected because name already exists");
            scene_manager_next_scene(a->scene_manager, SceneNameError);
            return true;
        }
        a->creation_in_progress = true;
        a->creation_progress = 0;
        view_dispatcher_switch_to_view(a->dispatcher, VIEW_REMOTE);
        refresh_view(a);
        bool created = create_remote(a);
        a->creation_in_progress = false;
        if(created) {
            a->create_from_file_flow = false;
            a->sender_return_to_result = false;
            /* Creation is complete: remove the DIP and name scenes from the
               navigation stack, preserve the main menu, and enter the remote. */
            if(!scene_manager_search_and_switch_to_previous_scene(
                   a->scene_manager, SceneMainMenu)) {
                FURI_LOG_E(TAG, "Main menu missing from creation navigation stack");
            }
            FURI_LOG_I(TAG, "Opening newly created remote");
            scene_manager_next_scene(a->scene_manager, SceneRemoteControl);
        } else if(a->duplicate_name) {
            scene_manager_next_scene(a->scene_manager, SceneNameError);
        } else {
            FURI_LOG_E(TAG, "Remote creation failed");
            a->duplicate_name = false;
            snprintf(a->status, sizeof(a->status), "Please retry");
            scene_manager_next_scene(a->scene_manager, SceneNameError);
        }
        return true;
    }
    return false;
}
static void scene_name_on_exit(void* context) {
    UNUSED(context);
}

static void scene_remote_on_enter(void* context) {
    App* a = context;
    a->channel = 0;
    a->command = 0;
    a->universal = false;
    char display_name[NAME_LEN + 1];
    if(!remote_filename_to_name(
           a->remote_filename, display_name, sizeof(display_name)) ||
       !load_remote_key(a)) {
        FURI_LOG_E(TAG, "Selected remote file has an invalid name or Princeton key");
        snprintf(a->status, sizeof(a->status), "DIP config missing or invalid");
        scene_manager_next_scene(a->scene_manager, SceneDipConfigError);
        return;
    }
    snprintf(a->name, sizeof(a->name), "%s", display_name);
    a->status[0] = 0;
    view_set_orientation(a->view, ViewOrientationVertical);
    view_dispatcher_switch_to_view(a->dispatcher, VIEW_REMOTE);
    refresh_view(a);
}

static bool remote_transmit_cancel_requested(void* context) {
    App* a = context;
    if(!a || !a->transmit_flags) return false;
    return furi_event_flag_get(a->transmit_flags) & TRANSMIT_CANCEL_FLAG;
}

static bool remote_transmit_repeat_requested(void* context) {
    App* a = context;
    if(!a || !a->transmit_flags) return false;
    return !(furi_event_flag_get(a->transmit_flags) & REMOTE_BUTTON_RELEASED_FLAG);
}

static bool remote_transmit_next_dips(void* context, uint8_t* dips) {
    App* a = context;
    if(!a || !dips) {
        FURI_LOG_E(TAG, "Universal DIP selector received invalid arguments");
        return false;
    }
    uint8_t progress = atomic_load(&a->universal_progress);
    if(progress >= UNIVERSAL_TRANSMISSION_COUNT) return false;
    *dips = progress;
    return true;
}

static void remote_transmit_dips_sent(void* context, uint8_t dips) {
    App* a = context;
    if(!a || !a->dispatcher || !a->transmit_flags ||
       dips >= UNIVERSAL_TRANSMISSION_COUNT) {
        FURI_LOG_E(TAG, "Ignoring invalid Universal transmission progress");
        return;
    }
    uint8_t completed = (uint8_t)(dips + 1U);
    atomic_store(&a->universal_progress, completed);
    atomic_store(&a->universal_last_sent_dips, dips);
    atomic_store(&a->universal_has_last_sent, true);
    view_dispatcher_send_custom_event(a->dispatcher, EventUniversalProgressBase + completed);
    uint32_t flags = furi_event_flag_get(a->transmit_flags);
    if(flags & TRANSMIT_STEP_FLAG) {
        furi_event_flag_clear(a->transmit_flags, TRANSMIT_STEP_FLAG);
        furi_event_flag_set(a->transmit_flags, TRANSMIT_PAUSE_FLAG);
    }

    bool strobe_stopped = false;
    while((furi_event_flag_get(a->transmit_flags) & TRANSMIT_PAUSE_FLAG) &&
          !(furi_event_flag_get(a->transmit_flags) & TRANSMIT_CANCEL_FLAG)) {
        if(!strobe_stopped) {
            set_purple_send_strobe(false);
            furi_event_flag_set(a->transmit_flags, TRANSMIT_PAUSED_ACK_FLAG);
            view_dispatcher_send_custom_event(a->dispatcher, EventUniversalPaused);
            strobe_stopped = true;
        }
        furi_delay_ms(20);
    }
    furi_event_flag_clear(a->transmit_flags, TRANSMIT_PAUSED_ACK_FLAG);
    if(strobe_stopped &&
       !(furi_event_flag_get(a->transmit_flags) & TRANSMIT_CANCEL_FLAG))
        set_purple_send_strobe(true);
}

static void receiver_transmit_progress(void* context, uint8_t completed, uint8_t total) {
    App* a = context;
    if(!a || !a->dispatcher || completed == 0 || completed > total ||
       total > ANALYZE_RECEIVER_MAX_BATCH) {
        FURI_LOG_E(TAG, "Ignoring invalid Analyze Receiver batch progress");
        return;
    }
    view_dispatcher_send_custom_event(a->dispatcher, EventReceiverProgressBase + completed);
}

static SrTransmitResult transmit_generated_request(RemoteTransmitRequest* request) {
    if(!request || !request->app || !sr_validate_dips(request->dips_start) ||
       !sr_validate_dips(request->dips_end) || request->dips_start > request->dips_end ||
       !sr_validate_channel_command(request->channel_index, request->command_index)) {
        FURI_LOG_E(TAG, "Generated transmission rejected invalid arguments");
        return SrTransmitResultFailed;
    }

    if(request->controlled_dips) {
        return sr_transmit_generated_controlled(
            request->channel_index,
            request->command_index,
            remote_transmit_cancel_requested,
            request->app,
            remote_transmit_next_dips,
            request->app,
            remote_transmit_dips_sent,
            request->app);
    }

    if(request->repeat_while_held) {
        return sr_transmit_generated_while_held(
            request->dips_start,
            request->channel_index,
            request->command_index,
            remote_transmit_cancel_requested,
            request->app,
            remote_transmit_repeat_requested,
            request->app);
    }

    if(request->use_dips_filter) {
        return sr_transmit_generated_matching(
            request->dips_mask,
            request->dips_value,
            request->channel_index,
            request->command_index,
            remote_transmit_cancel_requested,
            request->app,
            receiver_transmit_progress,
            request->app);
    }

    if(request->receiver_channel_scan) {
        return sr_transmit_generated_range(
            request->dips_start,
            request->dips_end,
            request->channel_index,
            request->command_index,
            remote_transmit_cancel_requested,
            request->app,
            receiver_transmit_progress,
            request->app);
    }

    return sr_transmit_generated_range(
        request->dips_start,
        request->dips_end,
        request->channel_index,
        request->command_index,
        remote_transmit_cancel_requested,
        request->app,
        NULL,
        NULL);
}

static int32_t remote_transmit_worker(void* context) {
    RemoteTransmitRequest* request = context;
    if(!request || !request->app || !sr_validate_channel_command(
                                         request->channel_index,
                                         request->command_index)) {
        FURI_LOG_E(TAG, "Transmit worker rejected invalid channel or command");
        if(request && request->app && request->app->dispatcher)
            view_dispatcher_send_custom_event(
                request->app->dispatcher, EventRemoteTransmitFinished);
        return (int32_t)SrTransmitResultFailed;
    }
    FURI_LOG_I(
        TAG,
        "Starting signal transmission on channel %c, command %s",
        SR_CHANNELS[request->channel_index],
        SR_COMMANDS[request->command_index]);
    set_purple_send_strobe(true);
    SrTransmitResult result = transmit_generated_request(request);
    set_purple_send_strobe(false);
    if(result == SrTransmitResultCompleted &&
       (request->use_dips_filter || request->receiver_channel_scan)) {
        for(uint16_t elapsed = 0; elapsed < ANALYZE_RECEIVER_SETTLE_MS; elapsed += 25U) {
            if(remote_transmit_cancel_requested(request->app)) {
                result = SrTransmitResultAborted;
                break;
            }
            furi_delay_ms(25);
        }
    }
    view_dispatcher_send_custom_event(request->app->dispatcher, EventRemoteTransmitFinished);
    return (int32_t)result;
}

static bool start_transmission_worker(
    App* a,
    RemoteTransmitRequest* request,
    TransmitType transmit_type) {
    FuriThread* thread = furi_thread_alloc();
    if(!thread) {
        FURI_LOG_E(TAG, "Failed to allocate transmit worker");
        free(request);
        snprintf(a->status, sizeof(a->status), "Transmit failed");
        return false;
    }

    furi_thread_set_name(thread, "SocketRemoteTx");
    furi_thread_set_stack_size(thread, 4 * 1024);
    furi_thread_set_priority(thread, FuriThreadPriorityLow);
    furi_thread_set_callback(thread, remote_transmit_worker);
    furi_thread_set_context(thread, request);
    furi_event_flag_clear(
        a->transmit_flags,
        TRANSMIT_CANCEL_FLAG | TRANSMIT_PAUSE_FLAG | TRANSMIT_STEP_FLAG |
            TRANSMIT_PAUSED_ACK_FLAG);
    a->transmit_type = transmit_type;
    a->transmit_abort_requested = false;
    a->receiver_back_requested = false;
    a->receiver_confirm_requested = false;
    a->receiver_skip_requested = false;
    a->receiver_return_upper_requested = false;
    atomic_store(&a->universal_progress, 0);
    atomic_store(&a->universal_last_sent_dips, 0);
    atomic_store(&a->universal_has_last_sent, false);
    a->universal_transmit_in_progress = transmit_type == TransmitTypeUniversal;
    a->universal_transmit_paused = false;
    a->universal_back_guard = false;
    a->universal_save_requested = false;
    a->transmit_request = request;
    a->transmit_thread = thread;
    snprintf(a->status, sizeof(a->status), "Sending...");
    furi_thread_start(thread);
    return true;
}

static bool start_remote_transmission(App* a, TransmitType transmit_type) {
    if(a->transmit_thread) return false;
    if(a->universal_progress_timer) furi_timer_stop(a->universal_progress_timer);
    if(!sr_validate_channel_command(a->channel, a->command)) {
        FURI_LOG_E(TAG, "Cannot send remote: channel or command selection is invalid");
        snprintf(a->status, sizeof(a->status), "Selection invalid");
        return false;
    }

    RemoteTransmitRequest* request = calloc(1, sizeof(RemoteTransmitRequest));
    if(!request) {
        FURI_LOG_E(TAG, "Failed to allocate transmit request");
        snprintf(a->status, sizeof(a->status), "Transmit failed");
        return false;
    }
    request->app = a;
    if(transmit_type == TransmitTypeUniversal) {
        request->dips_start = 0;
        request->dips_end = (uint8_t)((1U << SR_DIP_COUNT) - 1U);
        request->controlled_dips = true;
    } else {
        if(!sr_validate_dips(a->dips)) {
            FURI_LOG_E(TAG, "Cannot send remote: app DIP configuration is invalid");
            free(request);
            snprintf(a->status, sizeof(a->status), "DIP config missing or invalid");
            scene_manager_next_scene(a->scene_manager, SceneDipConfigError);
            return false;
        }
        request->dips_start = a->dips;
        request->dips_end = a->dips;
    }
    request->channel_index = a->channel;
    request->command_index = a->command;
    request->repeat_while_held = transmit_type == TransmitTypeRemoteHold;
    return start_transmission_worker(a, request, transmit_type);
}

static SrTransmitResult finish_remote_transmission(App* a) {
    if(!a || !a->transmit_thread) return SrTransmitResultFailed;
    furi_thread_join(a->transmit_thread);
    SrTransmitResult result = (SrTransmitResult)furi_thread_get_return_code(a->transmit_thread);
    furi_thread_free(a->transmit_thread);
    a->transmit_thread = NULL;
    free(a->transmit_request);
    a->transmit_request = NULL;
    if(result == SrTransmitResultCompleted) {
        snprintf(a->status, sizeof(a->status), "Transmit complete");
        FURI_LOG_I(TAG, "Remote signal transmission completed");
    } else if(result == SrTransmitResultStopped) {
        snprintf(a->status, sizeof(a->status), "Transmit stopped");
        FURI_LOG_I(TAG, "Remote signal transmission stopped");
    } else if(result == SrTransmitResultAborted) {
        snprintf(a->status, sizeof(a->status), "Transmit canceled");
        FURI_LOG_I(TAG, "Remote signal transmission canceled");
    } else {
        snprintf(a->status, sizeof(a->status), "Transmit failed");
        FURI_LOG_E(TAG, "Remote signal transmission failed");
    }
    return result;
}

static bool scene_remote_on_event(void* context, SceneManagerEvent event) {
    App* a = context;
    if(event.type != SceneManagerEventTypeCustom) return false;
    switch(event.event) {
    case EventDipInputBase + InputKeyUp:
        a->channel = a->channel ? a->channel - 1U : SR_CHANNEL_COUNT - 1U;
        break;
    case EventDipInputBase + InputKeyDown:
        a->channel = (a->channel + 1U) % SR_CHANNEL_COUNT;
        break;
    case EventDipInputBase + InputKeyLeft:
        a->command = 0;
        break;
    case EventDipInputBase + InputKeyRight:
        a->command = 1;
        break;
    case EventDipInputBase + InputKeyOk:
        if(!a->transmit_thread) start_remote_transmission(a, TransmitTypeRemoteHold);
        break;
    default:
        return false;
    }
    refresh_view(a);
    return true;
}
static void scene_remote_on_exit(void* context) {
    UNUSED(context);
}

static void scene_universal_on_enter(void* context) {
    App* a = context;
    a->channel = 0;
    a->command = 0;
    a->universal = true;
    snprintf(a->status, sizeof(a->status), "Universal pending");
    view_set_orientation(a->view, ViewOrientationVertical);
    view_dispatcher_switch_to_view(a->dispatcher, VIEW_REMOTE);
    refresh_view(a);
}
static bool scene_universal_on_event(void* context, SceneManagerEvent event) {
    App* a = context;
    if(event.type != SceneManagerEventTypeCustom) return false;
    switch(event.event) {
    case EventDipInputBase + InputKeyUp:
        a->channel = a->channel ? a->channel - 1U : SR_CHANNEL_COUNT - 1U;
        break;
    case EventDipInputBase + InputKeyDown:
        a->channel = (a->channel + 1U) % SR_CHANNEL_COUNT;
        break;
    case EventDipInputBase + InputKeyLeft:
        a->command = 0;
        break;
    case EventDipInputBase + InputKeyRight:
        a->command = 1;
        break;
    case EventDipInputBase + InputKeyOk:
        if(!a->transmit_thread) start_remote_transmission(a, TransmitTypeUniversal);
        break;
    default:
        return false;
    }
    refresh_view(a);
    return true;
}
static void scene_universal_on_exit(void* context) {
    App* a = context;
    a->universal = false;
    a->universal_transmit_in_progress = false;
    if(a->universal_progress_timer) furi_timer_stop(a->universal_progress_timer);
}

static void start_analyze_sender(App* a) {
    stop_analyze_sender(a);
    snprintf(a->status, sizeof(a->status), "Starting receiver...");

    if(!a->sender_flags || !a->sender_mutex) {
        snprintf(a->status, sizeof(a->status), "Receiver unavailable");
        refresh_view(a);
        return;
    }
    furi_event_flag_clear(a->sender_flags, SENDER_STOP_FLAG);
    if(furi_mutex_acquire(a->sender_mutex, furi_ms_to_ticks(SENDER_MUTEX_TIMEOUT_MS)) !=
       FuriStatusOk) {
        FURI_LOG_E(TAG, "Failed to lock Analyze Sender state");
        snprintf(a->status, sizeof(a->status), "Receiver unavailable");
        refresh_view(a);
        return;
    }
    a->sender_result[0] = 0;
    a->sender_pending_result[0] = 0;
    a->sender_pending_status[0] = 0;
    a->sender_decoded_dips_valid = false;
    a->sender_pending_dips_valid = false;
    a->sender_decoded_dips = 0;
    a->sender_pending_dips = 0;
    a->sender_decoded_channel = 0;
    a->sender_pending_channel = 0;
    a->sender_decoded_command = 0;
    a->sender_pending_command = 0;
    furi_mutex_release(a->sender_mutex);

    a->sender_thread = furi_thread_alloc();
    if(!a->sender_thread) {
        FURI_LOG_E(TAG, "Failed to allocate Analyze Sender thread");
        snprintf(a->status, sizeof(a->status), "Receiver unavailable");
        refresh_view(a);
        return;
    }
    furi_thread_set_name(a->sender_thread, "SocketRemoteRx");
    furi_thread_set_stack_size(a->sender_thread, 4 * 1024);
    furi_thread_set_callback(a->sender_thread, analyze_sender_worker);
    furi_thread_set_context(a->sender_thread, a);
    furi_thread_start(a->sender_thread);
    refresh_view(a);
}

static void scene_analyze_sender_on_enter(void* context) {
    App* a = context;
    view_set_orientation(a->view, ViewOrientationHorizontal);
    view_dispatcher_switch_to_view(a->dispatcher, VIEW_REMOTE);
    if(a->sender_return_to_result) {
        a->sender_return_to_result = false;
        refresh_view(a);
        return;
    }
    if(a->transmit_thread) {
        snprintf(a->status, sizeof(a->status), "Transmission active");
        refresh_view(a);
        return;
    }
    start_analyze_sender(a);
}

static bool scene_analyze_sender_on_event(void* context, SceneManagerEvent event) {
    App* a = context;
    if(event.type != SceneManagerEventTypeCustom) return false;
    if(event.event == EventAnalyzeSenderStatus) {
        if(furi_mutex_acquire(
               a->sender_mutex, furi_ms_to_ticks(SENDER_MUTEX_TIMEOUT_MS)) != FuriStatusOk) {
            FURI_LOG_E(TAG, "Failed to lock Analyze Sender status update");
            return true;
        }
        snprintf(a->status, sizeof(a->status), "%s", a->sender_pending_status);
        furi_mutex_release(a->sender_mutex);
        refresh_view(a);
        return true;
    }
    if(event.event == EventAnalyzeSenderResult) {
        if(furi_mutex_acquire(
               a->sender_mutex, furi_ms_to_ticks(SENDER_MUTEX_TIMEOUT_MS)) != FuriStatusOk) {
            FURI_LOG_E(TAG, "Failed to lock Analyze Sender result update");
            return true;
        }
        snprintf(a->sender_result, sizeof(a->sender_result), "%s", a->sender_pending_result);
        a->sender_decoded_dips = a->sender_pending_dips;
        a->sender_decoded_channel = a->sender_pending_channel;
        a->sender_decoded_command = a->sender_pending_command;
        a->sender_decoded_dips_valid = a->sender_pending_dips_valid;
        furi_mutex_release(a->sender_mutex);
        refresh_view(a);
        return true;
    }
    if(event.event == EventAnalyzeSenderScan) {
        start_analyze_sender(a);
        return true;
    }
    if(event.event == EventAnalyzeSenderSave) {
        uint8_t dips;
        bool decoded_dips_valid;
        if(furi_mutex_acquire(
               a->sender_mutex, furi_ms_to_ticks(SENDER_MUTEX_TIMEOUT_MS)) != FuriStatusOk) {
            FURI_LOG_E(TAG, "Failed to lock decoded DIP configuration");
            return true;
        }
        dips = a->sender_decoded_dips;
        decoded_dips_valid = a->sender_decoded_dips_valid;
        furi_mutex_release(a->sender_mutex);
        if(!decoded_dips_valid || !sr_validate_dips(dips)) return true;

        stop_analyze_sender(a);
        a->dips = dips;
        char dips_text[SR_DIP_TEXT_SIZE];
        if(!sr_format_dips(dips, dips_text)) return true;
        snprintf(a->name, sizeof(a->name), "%s", dips_text);
        a->sender_return_to_result = true;
        FURI_LOG_I(TAG, "Saving decoded remote with DIP configuration %s", dips_text);
        scene_manager_next_scene(a->scene_manager, SceneCreateRemoteName);
        return true;
    }
    if(event.event == EventAnalyzeSenderTransmit) {
        uint8_t dips;
        uint8_t channel;
        uint8_t command;
        bool decoded_valid;
        if(furi_mutex_acquire(
               a->sender_mutex, furi_ms_to_ticks(SENDER_MUTEX_TIMEOUT_MS)) != FuriStatusOk) {
            FURI_LOG_E(TAG, "Failed to lock decoded Analyze Sender signal");
            snprintf(a->status, sizeof(a->status), "Signal unavailable");
            refresh_view(a);
            return true;
        }
        dips = a->sender_decoded_dips;
        channel = a->sender_decoded_channel;
        command = a->sender_decoded_command;
        decoded_valid = a->sender_decoded_dips_valid;
        furi_mutex_release(a->sender_mutex);

        if(!decoded_valid || !sr_validate_dips(dips) ||
           !sr_validate_channel_command(channel, command)) {
            FURI_LOG_E(TAG, "Cannot send invalid decoded Analyze Sender signal");
            snprintf(a->status, sizeof(a->status), "Signal unavailable");
            refresh_view(a);
            return true;
        }
        if(a->transmit_thread) {
            FURI_LOG_W(TAG, "Analyze Sender transmit request ignored while transmitter is busy");
            return true;
        }

        stop_analyze_sender(a);
        a->dips = dips;
        a->channel = channel;
        a->command = command;
        a->universal = false;
        if(!start_remote_transmission(a, TransmitTypeSender)) {
            FURI_LOG_E(TAG, "Failed to start decoded Analyze Sender transmission");
            refresh_view(a);
            return true;
        }
        snprintf(a->status, sizeof(a->status), "Sending decoded signal...");
        refresh_view(a);
        FURI_LOG_I(
            TAG,
            "Sending decoded signal: DIP %u, channel %c, command %s",
            dips,
            SR_CHANNELS[channel],
            SR_COMMANDS[command]);
        return true;
    }
    return false;
}

static void scene_analyze_sender_on_exit(void* context) {
    stop_analyze_sender(context);
}

static void reset_analyze_receiver(App* a) {
    a->receiver_channel = 0;
    a->receiver_scan_channel = 0;
    a->receiver_state_selection = 0;
    a->receiver_current_state = 0;
    a->receiver_command = 0;
    a->receiver_position = 0;
    a->receiver_known_mask = 0;
    a->receiver_known_dips = 0;
    a->receiver_batch_progress = 0;
    a->receiver_batch_total = 0;
    a->receiver_retry_position = 0;
    a->receiver_retry_mask = 0;
    a->receiver_retry_dips = 0;
    a->receiver_retry_state = 0;
    a->receiver_stage = ReceiverStageSelectChannel;
    a->receiver_testing_upper = true;
    a->receiver_back_requested = false;
    a->receiver_channel_scan_mode = false;
    a->receiver_confirm_requested = false;
    a->receiver_skip_requested = false;
    a->receiver_return_upper_requested = false;
}

static bool start_analyze_receiver_batch(App* a, bool upper_half) {
    if(a->transmit_thread) {
        FURI_LOG_W(TAG, "Cannot start Analyze Receiver batch while another transmission is active");
        a->receiver_stage = ReceiverStageTransmitError;
        snprintf(a->status, sizeof(a->status), "Transmission active");
        refresh_view(a);
        return false;
    }
    if(a->receiver_position >= SR_DIP_COUNT) {
        FURI_LOG_E(TAG, "Cannot start Analyze Receiver batch after final DIP position");
        a->receiver_stage = ReceiverStageFailed;
        refresh_view(a);
        return false;
    }

    uint8_t bit = (uint8_t)(1U << a->receiver_position);
    uint8_t dips_mask = (uint8_t)(a->receiver_known_mask | bit);
    uint8_t dips_value = (uint8_t)(a->receiver_known_dips & a->receiver_known_mask);
    if(upper_half) dips_value |= bit;

    RemoteTransmitRequest* request = calloc(1, sizeof(RemoteTransmitRequest));
    if(!request) {
        FURI_LOG_E(TAG, "Failed to allocate Analyze Receiver transmit request");
        a->receiver_stage = ReceiverStageTransmitError;
        snprintf(a->status, sizeof(a->status), "Transmit unavailable");
        refresh_view(a);
        return false;
    }

    request->app = a;
    request->channel_index = a->receiver_channel;
    request->command_index = a->receiver_command;
    request->use_dips_filter = true;
    request->dips_mask = dips_mask;
    request->dips_value = dips_value;
    bool previous_testing_upper = a->receiver_testing_upper;
    uint8_t previous_batch_progress = a->receiver_batch_progress;
    uint8_t previous_batch_total = a->receiver_batch_total;
    bool previous_channel_scan_mode = a->receiver_channel_scan_mode;
    ReceiverStage previous_stage = a->receiver_stage;
    a->receiver_testing_upper = upper_half;
    a->receiver_batch_progress = 0;
    a->receiver_batch_total = receiver_possible_counts[a->receiver_position + 1U];
    a->receiver_channel_scan_mode = false;
    a->receiver_stage = ReceiverStageSending;

    FURI_LOG_I(
        TAG,
        "Analyze Receiver testing position %u, %s half, %u candidates",
        a->receiver_position + 1U,
        upper_half ? "upper" : "lower",
        a->receiver_batch_total);
    if(!start_transmission_worker(a, request, TransmitTypeReceiver)) {
        a->receiver_testing_upper = previous_testing_upper;
        a->receiver_batch_progress = previous_batch_progress;
        a->receiver_batch_total = previous_batch_total;
        a->receiver_channel_scan_mode = previous_channel_scan_mode;
        a->receiver_stage = previous_stage;
        a->receiver_stage = ReceiverStageTransmitError;
        snprintf(a->status, sizeof(a->status), "Transmit unavailable");
        refresh_view(a);
        return false;
    }
    refresh_view(a);
    return true;
}

static bool start_analyze_receiver_channel_scan(App* a) {
    if(a->transmit_thread || a->receiver_scan_channel >= SR_CHANNEL_COUNT) {
        FURI_LOG_E(TAG, "Cannot start Analyze Receiver channel scan");
        a->receiver_stage = ReceiverStageTransmitError;
        snprintf(a->status, sizeof(a->status), "Transmit unavailable");
        refresh_view(a);
        return false;
    }

    RemoteTransmitRequest* request = calloc(1, sizeof(RemoteTransmitRequest));
    if(!request) {
        FURI_LOG_E(TAG, "Failed to allocate Analyze Receiver channel scan request");
        a->receiver_stage = ReceiverStageTransmitError;
        snprintf(a->status, sizeof(a->status), "Transmit unavailable");
        refresh_view(a);
        return false;
    }

    request->app = a;
    request->dips_start = 0;
    request->dips_end = (uint8_t)((1U << SR_DIP_COUNT) - 1U);
    request->channel_index = a->receiver_scan_channel;
    request->command_index = a->receiver_command;
    request->receiver_channel_scan = true;

    bool previous_channel_scan_mode = a->receiver_channel_scan_mode;
    uint8_t previous_batch_progress = a->receiver_batch_progress;
    uint8_t previous_batch_total = a->receiver_batch_total;
    ReceiverStage previous_stage = a->receiver_stage;
    a->receiver_channel_scan_mode = true;
    a->receiver_batch_progress = 0;
    a->receiver_batch_total = UNIVERSAL_TRANSMISSION_COUNT;
    a->receiver_stage = ReceiverStageChannelScanSending;
    FURI_LOG_I(
        TAG,
        "Analyze Receiver scanning channel %c across all DIP combinations",
        SR_CHANNELS[a->receiver_scan_channel]);
    if(!start_transmission_worker(a, request, TransmitTypeReceiver)) {
        a->receiver_channel_scan_mode = previous_channel_scan_mode;
        a->receiver_batch_progress = previous_batch_progress;
        a->receiver_batch_total = previous_batch_total;
        a->receiver_stage = previous_stage;
        a->receiver_stage = ReceiverStageTransmitError;
        snprintf(a->status, sizeof(a->status), "Transmit unavailable");
        refresh_view(a);
        return false;
    }
    refresh_view(a);
    return true;
}

static void accept_analyze_receiver_channel(App* a) {
    a->receiver_channel = a->receiver_scan_channel;
    a->receiver_channel_scan_mode = false;
    a->receiver_confirm_requested = false;
    a->receiver_position = 0;
    a->receiver_known_mask = 0;
    a->receiver_known_dips = 0;
    a->receiver_current_state ^= 1U;
    a->receiver_command = a->receiver_current_state;
    FURI_LOG_I(
        TAG,
        "Analyze Receiver identified channel %c; next expected state is %s",
        SR_CHANNELS[a->receiver_channel],
        a->receiver_current_state ? "ON" : "OFF");
    start_analyze_receiver_batch(a, true);
}

static void accept_analyze_receiver_candidate(App* a) {
    uint8_t bit = (uint8_t)(1U << a->receiver_position);
    if(a->receiver_testing_upper)
        a->receiver_known_dips |= bit;
    else
        a->receiver_known_dips &= (uint8_t)~bit;
    a->receiver_known_mask |= bit;
    FURI_LOG_I(
        TAG,
        "Analyze Receiver identified position %u as %c",
        a->receiver_position + 1U,
        a->receiver_testing_upper ? 'U' : 'L');
    a->receiver_retry_position = a->receiver_position;
    a->receiver_retry_mask = a->receiver_known_mask;
    a->receiver_retry_dips = a->receiver_known_dips;
    a->receiver_retry_state = a->receiver_current_state;
    a->receiver_current_state ^= 1U;
    a->receiver_command = a->receiver_current_state;
    a->receiver_position++;
    a->receiver_stage = ReceiverStageIterationConfirm;
    if(a->receiver_position == SR_DIP_COUNT) a->dips = a->receiver_known_dips;
    refresh_view(a);
}

static void scene_analyze_receiver_on_enter(void* context) {
    App* a = context;
    reset_analyze_receiver(a);
    snprintf(a->status, sizeof(a->status), "Select channel");
    view_set_orientation(a->view, ViewOrientationHorizontal);
    view_dispatcher_switch_to_view(a->dispatcher, VIEW_REMOTE);
    refresh_view(a);
}
static bool scene_analyze_receiver_on_event(void* context, SceneManagerEvent event) {
    App* a = context;
    if(event.type != SceneManagerEventTypeCustom || event.event < EventReceiverInputBase)
        return false;

    uint32_t key = event.event - EventReceiverInputBase;
    switch(a->receiver_stage) {
    case ReceiverStageSelectChannel:
        if(key == InputKeyLeft)
            a->receiver_channel = a->receiver_channel ?
                                      a->receiver_channel - 1U :
                                      ANALYZE_RECEIVER_UNKNOWN_CHANNEL;
        else if(key == InputKeyRight)
            a->receiver_channel =
                (a->receiver_channel + 1U) % (SR_CHANNEL_COUNT + 1U);
        else if(key == InputKeyOk)
            a->receiver_stage = ReceiverStageSelectState;
        else
            return false;
        refresh_view(a);
        return true;
    case ReceiverStageSelectState:
        if(key == InputKeyLeft || key == InputKeyRight || key == InputKeyUp ||
           key == InputKeyDown) {
            a->receiver_state_selection ^= 1U;
        } else if(key == InputKeyOk) {
            a->receiver_current_state = a->receiver_state_selection;
            /* Command index equals the current-state bit, selecting its opposite. */
            a->receiver_command = a->receiver_current_state;
            a->receiver_position = 0;
            a->receiver_known_mask = 0;
            a->receiver_known_dips = 0;
            if(a->receiver_channel == ANALYZE_RECEIVER_UNKNOWN_CHANNEL) {
                a->receiver_scan_channel = 0;
                a->receiver_channel_scan_mode = true;
                FURI_LOG_I(
                    TAG,
                    "Analyze Receiver scanning for the channel, initial state %s",
                    a->receiver_current_state ? "ON" : "OFF");
                start_analyze_receiver_channel_scan(a);
                return true;
            }
            FURI_LOG_I(
                TAG,
                "Analyze Receiver selected channel %c, initial state %s",
                SR_CHANNELS[a->receiver_channel],
                a->receiver_current_state ? "ON" : "OFF");
            start_analyze_receiver_batch(a, true);
            return true;
        } else {
            return false;
        }
        refresh_view(a);
        return true;
    case ReceiverStageChannelScanFeedback:
        if(key == InputKeyLeft) {
            if(a->receiver_scan_channel + 1U < SR_CHANNEL_COUNT) {
                a->receiver_scan_channel++;
                start_analyze_receiver_channel_scan(a);
            } else {
                FURI_LOG_W(TAG, "Analyze Receiver found no response on any channel");
                a->receiver_channel_scan_mode = false;
                a->receiver_channel = ANALYZE_RECEIVER_UNKNOWN_CHANNEL;
                a->receiver_stage = ReceiverStageFailed;
                refresh_view(a);
            }
            return true;
        }
        if(key != InputKeyRight) return false;
        accept_analyze_receiver_channel(a);
        return true;
    case ReceiverStageFeedback:
        if(key == InputKeyLeft) {
            if(a->receiver_testing_upper) {
                FURI_LOG_I(TAG, "No response from upper candidate half; testing lower half");
                start_analyze_receiver_batch(a, false);
            } else {
                FURI_LOG_W(TAG, "Analyze Receiver found no response in either candidate half");
                a->receiver_stage = ReceiverStageFailed;
                refresh_view(a);
            }
            return true;
        }
        if(key != InputKeyRight) return false;
        accept_analyze_receiver_candidate(a);
        return true;
    case ReceiverStageIterationConfirm:
        if(key == InputKeyLeft) {
            a->receiver_position = a->receiver_retry_position;
            a->receiver_known_mask = a->receiver_retry_mask;
            a->receiver_known_dips = a->receiver_retry_dips;
            a->receiver_known_mask &= (uint8_t)~(1U << a->receiver_position);
            a->receiver_known_dips &= (uint8_t)~(1U << a->receiver_position);
            a->receiver_current_state = a->receiver_retry_state;
            a->receiver_command = a->receiver_current_state;
            start_analyze_receiver_batch(a, true);
            return true;
        }
        if(key != InputKeyRight) return false;
        if(a->receiver_position >= SR_DIP_COUNT) {
            a->receiver_stage = ReceiverStageComplete;
            refresh_view(a);
            return true;
        }
        start_analyze_receiver_batch(a, true);
        return true;
    case ReceiverStageComplete:
        if(key != InputKeyOk) return false;
        {
            char dips_text[SR_DIP_TEXT_SIZE];
            if(!sr_format_dips(a->receiver_known_dips, dips_text)) {
                FURI_LOG_E(TAG, "Cannot format identified receiver DIP configuration");
                a->receiver_stage = ReceiverStageFailed;
                refresh_view(a);
                return true;
            }
            a->dips = a->receiver_known_dips;
            snprintf(a->name, sizeof(a->name), "%s", dips_text);
        }
        FURI_LOG_I(TAG, "Opening remote naming for identified receiver code");
        scene_manager_next_scene(a->scene_manager, SceneCreateRemoteName);
        return true;
    case ReceiverStageFailed:
        if(key == InputKeyOk) {
            if(a->receiver_channel != ANALYZE_RECEIVER_UNKNOWN_CHANNEL &&
               !a->receiver_channel_scan_mode) {
                if(a->receiver_position > 0) {
                    a->receiver_position = a->receiver_retry_position;
                    a->receiver_known_mask = a->receiver_retry_mask;
                    a->receiver_known_dips = a->receiver_retry_dips;
                    a->receiver_current_state = a->receiver_retry_state;
                    a->receiver_known_mask &=
                        (uint8_t)~(1U << a->receiver_position);
                    a->receiver_known_dips &=
                        (uint8_t)~(1U << a->receiver_position);
                    a->receiver_command = a->receiver_current_state;
                }
                start_analyze_receiver_batch(a, true);
                return true;
            }
            reset_analyze_receiver(a);
            snprintf(a->status, sizeof(a->status), "Select channel");
            refresh_view(a);
            return true;
        }
        if(key == InputKeyRight) {
            scene_manager_previous_scene(a->scene_manager);
            return true;
        }
        return false;
    case ReceiverStageTransmitError:
        if(key != InputKeyOk) return false;
        if(a->receiver_channel_scan_mode)
            start_analyze_receiver_channel_scan(a);
        else
            start_analyze_receiver_batch(a, a->receiver_testing_upper);
        return true;
    case ReceiverStageChannelScanSending:
    case ReceiverStageSending:
        if(key == InputKeyLeft && a->receiver_stage == ReceiverStageSending &&
           !a->receiver_testing_upper && a->transmit_thread && a->transmit_flags) {
            a->receiver_return_upper_requested = true;
            a->transmit_abort_requested = true;
            furi_event_flag_set(a->transmit_flags, TRANSMIT_CANCEL_FLAG);
            snprintf(a->status, sizeof(a->status), "Returning...");
            refresh_view(a);
            return true;
        }
        if(key == InputKeyRight && a->transmit_thread && a->transmit_flags &&
           (a->receiver_channel_scan_mode || a->receiver_testing_upper)) {
            a->receiver_skip_requested = true;
            a->transmit_abort_requested = true;
            furi_event_flag_set(a->transmit_flags, TRANSMIT_CANCEL_FLAG);
            snprintf(a->status, sizeof(a->status), "Skipping...");
            refresh_view(a);
            return true;
        }
        if(key != InputKeyOk || a->transmit_abort_requested || !a->transmit_thread ||
           !a->transmit_flags)
            return key == InputKeyOk;
        a->receiver_confirm_requested = true;
        a->transmit_abort_requested = true;
        furi_event_flag_set(a->transmit_flags, TRANSMIT_CANCEL_FLAG);
        snprintf(a->status, sizeof(a->status), "Stopping...");
        refresh_view(a);
        return true;
    }
    return false;
}

static void scene_analyze_receiver_on_exit(void* context) {
    UNUSED(context);
}

static void scene_name_error_on_enter(void* context) {
    App* a = context;
    view_set_orientation(a->view, ViewOrientationHorizontal);
    view_dispatcher_switch_to_view(a->dispatcher, VIEW_REMOTE);
    refresh_view(a);
}
static bool scene_name_error_on_event(void* context, SceneManagerEvent event) {
    App* a = context;
    if(event.type == SceneManagerEventTypeCustom && event.event == EventNameErrorOk) {
        scene_manager_previous_scene(a->scene_manager);
        return true;
    }
    return false;
}
static void scene_name_error_on_exit(void* context) {
    UNUSED(context);
}

static void return_to_main_menu_after_dip_error(App* a) {
    if(!scene_manager_search_and_switch_to_another_scene(a->scene_manager, SceneMainMenu)) {
        FURI_LOG_E(TAG, "Main menu missing after remote DIP configuration error");
    }
}

static void scene_dip_config_error_on_enter(void* context) {
    App* a = context;
    view_set_orientation(a->view, ViewOrientationHorizontal);
    view_dispatcher_switch_to_view(a->dispatcher, VIEW_REMOTE);
    refresh_view(a);
}
static bool scene_dip_config_error_on_event(void* context, SceneManagerEvent event) {
    App* a = context;
    if(event.type == SceneManagerEventTypeCustom && event.event == EventDipConfigErrorOk) {
        return_to_main_menu_after_dip_error(a);
        return true;
    }
    return false;
}
static void scene_dip_config_error_on_exit(void* context) {
    UNUSED(context);
}

static void scene_read_from_file_error_on_enter(void* context) {
    App* a = context;
    view_set_orientation(a->view, ViewOrientationHorizontal);
    view_dispatcher_switch_to_view(a->dispatcher, VIEW_REMOTE);
    refresh_view(a);
}

static void scene_read_from_file_error_on_exit(void* context) {
    UNUSED(context);
}

static bool scene_read_from_file_error_on_event(void* context, SceneManagerEvent event) {
    UNUSED(context);
    UNUSED(event);
    return false;
}

static void (*const scene_on_enter_handlers[])(void*) = {
    scene_main_menu_on_enter,
    scene_create_dip_on_enter,
    scene_name_on_enter,
    scene_remote_on_enter,
    scene_universal_on_enter,
    scene_analyze_sender_on_enter,
    scene_analyze_receiver_on_enter,
    scene_name_error_on_enter,
    scene_dip_config_error_on_enter,
    scene_read_from_file_error_on_enter,
    scene_create_from_file_on_enter};
static bool (*const scene_on_event_handlers[])(void*, SceneManagerEvent) = {
    scene_main_menu_on_event,
    scene_create_dip_on_event,
    scene_name_on_event,
    scene_remote_on_event,
    scene_universal_on_event,
    scene_analyze_sender_on_event,
    scene_analyze_receiver_on_event,
    scene_name_error_on_event,
    scene_dip_config_error_on_event,
    scene_read_from_file_error_on_event,
    scene_create_from_file_on_event};
static void (*const scene_on_exit_handlers[])(void*) = {
    scene_main_menu_on_exit,
    scene_create_dip_on_exit,
    scene_name_on_exit,
    scene_remote_on_exit,
    scene_universal_on_exit,
    scene_analyze_sender_on_exit,
    scene_analyze_receiver_on_exit,
    scene_name_error_on_exit,
    scene_dip_config_error_on_exit,
    scene_read_from_file_error_on_exit,
    scene_create_from_file_on_exit};
static const SceneManagerHandlers scene_handlers = {
    .on_enter_handlers = scene_on_enter_handlers,
    .on_event_handlers = scene_on_event_handlers,
    .on_exit_handlers = scene_on_exit_handlers,
    .scene_num = SceneCount};

static void universal_progress_timer_callback(void* context) {
    App* a = context;
    if(a && a->dispatcher)
        view_dispatcher_send_custom_event(a->dispatcher, EventUniversalProgressDismiss);
}

static const uint16_t overlay_back_icon[] = {
    0x080, 0x180, 0x3FC, 0x182, 0x081, 0x001, 0x002, 0x07C};
static const uint16_t overlay_center_icon[] = {
    0x07C, 0x082, 0x139, 0x17D, 0x17D, 0x17D, 0x139, 0x082, 0x07C};
static const uint16_t overlay_select_icon[] = {0x24, 0x66, 0xE7, 0x66, 0x24};
static const uint16_t overlay_up_icon[] = {0x08, 0x1C, 0x3E, 0x08, 0x08};

static void draw_overlay_bitmap(
    Canvas* c,
    int x,
    int y,
    const uint16_t* rows,
    uint8_t width,
    uint8_t height) {
    for(uint8_t row = 0; row < height; row++) {
        for(uint8_t column = 0; column < width; column++) {
            uint16_t mask = (uint16_t)(1U << (width - column - 1U));
            if(rows[row] & mask) canvas_draw_box(c, x + column, y + row, 1, 1);
        }
    }
}

static void draw_universal_transmit_overlay(Canvas* c, const App* a) {
    char progress_text[8];
    uint8_t progress = atomic_load(&a->universal_progress);
    bool complete = !a->transmit_thread &&
                    progress >= UNIVERSAL_TRANSMISSION_COUNT;
    const char* title = a->transmit_abort_requested ?
                            "Stopping..." :
                            (complete ? "Complete" :
                                        (a->universal_transmit_paused ? "Paused" : "Sending..."));
    const int panel_x = 1;
    const int panel_y = 24;
    const int panel_width = 62;
    const int panel_height = 84;

    canvas_set_color(c, ColorWhite);
    canvas_draw_rbox(c, panel_x, panel_y, panel_width, panel_height, 6);
    canvas_set_color(c, ColorBlack);
    canvas_draw_rframe(c, panel_x, panel_y, panel_width, panel_height, 6);
    canvas_draw_rframe(
        c, panel_x + 1, panel_y + 1, panel_width - 2, panel_height - 2, 5);
    canvas_set_color(c, ColorWhite);
    canvas_draw_line(c, 9, 108, 22, 108);
    canvas_draw_line(c, 41, 108, 54, 108);
    canvas_set_color(c, ColorBlack);
    canvas_draw_line(c, 9, 108, 15, 114);
    canvas_draw_line(c, 15, 114, 22, 108);
    canvas_draw_line(c, 41, 108, 47, 114);
    canvas_draw_line(c, 47, 114, 54, 108);

    canvas_set_font(c, FontSecondary);
    int title_width = canvas_string_width(c, title);
    canvas_draw_str(c, (canvas_width(c) - title_width) / 2, 36, title);

    canvas_draw_frame(c, 5, 42, 54, 9);
    uint8_t progress_width =
        (uint8_t)(50U * progress / UNIVERSAL_TRANSMISSION_COUNT);
    if(progress_width) canvas_draw_box(c, 7, 44, progress_width, 5);
    snprintf(
        progress_text,
        sizeof(progress_text),
        "%u/32",
        (unsigned)progress);
    int progress_text_width = canvas_string_width(c, progress_text);
    canvas_draw_str(c, (canvas_width(c) - progress_text_width) / 2, 63, progress_text);

    if(complete) {
        draw_overlay_bitmap(c, 8, 75, overlay_back_icon, 10, 8);
        canvas_draw_str(c, 23, 82, "close");
        draw_overlay_bitmap(c, 9, 89, overlay_center_icon, 9, 9);
        canvas_draw_str(c, 23, 95, "done");
    } else if(a->universal_transmit_paused) {
        draw_overlay_bitmap(c, 8, 71, overlay_back_icon, 10, 8);
        canvas_draw_str(c, 23, 78, "resume");
        draw_overlay_bitmap(c, 9, 81, overlay_center_icon, 9, 9);
        canvas_draw_str(c, 23, 87, "send1");
        draw_overlay_bitmap(c, 8, 92, overlay_select_icon, 8, 5);
        canvas_draw_str(c, 23, 96, "select");
        draw_overlay_bitmap(c, 9, 101, overlay_up_icon, 7, 5);
        canvas_draw_str(c, 23, 105, "save last");
    } else {
        draw_overlay_bitmap(c, 8, 78, overlay_back_icon, 10, 8);
        canvas_draw_str(c, 23, 85, "stop");
        draw_overlay_bitmap(c, 9, 92, overlay_center_icon, 9, 9);
        canvas_draw_str(c, 23, 98, "pause");
    }
}

static void arm_universal_back_guard(App* a) {
    if(!a->universal_progress_timer ||
       furi_timer_start(a->universal_progress_timer, furi_ms_to_ticks(300)) !=
           FuriStatusOk) {
        FURI_LOG_E(TAG, "Failed to arm Universal back-button guard");
        a->universal_back_guard = false;
    }
}

static bool handle_universal_back(App* a) {
    if(!a) return false;
    if(a->transmit_thread && a->transmit_type == TransmitTypeUniversal) {
        if(a->universal_back_guard) return true;
        a->universal_back_guard = true;
        if(a->transmit_abort_requested) {
            arm_universal_back_guard(a);
        } else if(a->universal_transmit_paused) {
            a->universal_transmit_paused = false;
            furi_event_flag_clear(a->transmit_flags, TRANSMIT_PAUSE_FLAG);
            snprintf(a->status, sizeof(a->status), "Sending...");
            arm_universal_back_guard(a);
        } else {
            a->transmit_abort_requested = true;
            furi_event_flag_set(a->transmit_flags, TRANSMIT_CANCEL_FLAG);
            furi_event_flag_clear(
                a->transmit_flags,
                TRANSMIT_PAUSE_FLAG | TRANSMIT_STEP_FLAG | TRANSMIT_PAUSED_ACK_FLAG);
            snprintf(a->status, sizeof(a->status), "Stopping...");
        }
        refresh_view(a);
        return true;
    }
    if(a->universal_transmit_in_progress) {
        if(a->universal_back_guard) return true;
        a->universal_back_guard = true;
        if(a->universal_progress_timer) furi_timer_stop(a->universal_progress_timer);
        arm_universal_back_guard(a);
        a->universal_transmit_in_progress = false;
        refresh_view(a);
        return true;
    }
    return false;
}

static bool dispatcher_custom_event(void* context, uint32_t event) {
    App* a = context;
    if(!a || !a->scene_manager) return false;
    if(event > EventReceiverProgressBase &&
       event <= EventReceiverProgressBase + ANALYZE_RECEIVER_MAX_BATCH) {
        uint8_t completed = (uint8_t)(event - EventReceiverProgressBase);
        if(a->transmit_type == TransmitTypeReceiver &&
           (a->receiver_stage == ReceiverStageSending ||
            a->receiver_stage == ReceiverStageChannelScanSending) &&
           completed <= a->receiver_batch_total && completed > a->receiver_batch_progress) {
            a->receiver_batch_progress = completed;
            refresh_view(a);
        }
        return true;
    }
    if(event > EventUniversalProgressBase &&
       event <= EventUniversalProgressBase + UNIVERSAL_TRANSMISSION_COUNT) {
        if(a->universal_transmit_in_progress &&
           a->transmit_type == TransmitTypeUniversal) {
            refresh_view(a);
        }
        return true;
    }
    if(event == EventUniversalProgressDismiss) {
        a->universal_back_guard = false;
        if(a->universal_transmit_in_progress && !a->transmit_thread) {
            a->universal_transmit_in_progress = false;
            refresh_view(a);
        }
        return true;
    }
    if(event == EventUniversalLeft) {
        if(a->transmit_thread && a->transmit_type == TransmitTypeUniversal &&
           a->universal_transmit_paused && !a->transmit_abort_requested) {
            uint8_t progress = atomic_load(&a->universal_progress);
            if(progress > 0) atomic_store(&a->universal_progress, progress - 1U);
        }
        refresh_view(a);
        return true;
    }
    if(event == EventUniversalRight) {
        if(a->transmit_thread && a->transmit_type == TransmitTypeUniversal &&
           a->universal_transmit_paused && !a->transmit_abort_requested) {
            uint8_t progress = atomic_load(&a->universal_progress);
            if(progress < UNIVERSAL_TRANSMISSION_COUNT)
                atomic_store(&a->universal_progress, progress + 1U);
        }
        refresh_view(a);
        return true;
    }
    if(event == EventUniversalCenter) {
        if(a->transmit_thread && a->transmit_type == TransmitTypeUniversal &&
           !a->transmit_abort_requested) {
            if(a->universal_transmit_paused) {
                if(furi_event_flag_get(a->transmit_flags) & TRANSMIT_PAUSED_ACK_FLAG) {
                    a->universal_transmit_paused = false;
                    furi_event_flag_clear(a->transmit_flags, TRANSMIT_PAUSE_FLAG);
                    furi_event_flag_set(a->transmit_flags, TRANSMIT_STEP_FLAG);
                    snprintf(a->status, sizeof(a->status), "Sending...");
                }
            } else {
                furi_event_flag_set(a->transmit_flags, TRANSMIT_PAUSE_FLAG);
            }
        } else if(a->universal_transmit_in_progress) {
            furi_timer_stop(a->universal_progress_timer);
            a->universal_transmit_in_progress = false;
        }
        refresh_view(a);
        return true;
    }
    if(event == EventUniversalSelect) {
        if(a->transmit_thread && a->transmit_type == TransmitTypeUniversal &&
           a->universal_transmit_paused &&
           (furi_event_flag_get(a->transmit_flags) & TRANSMIT_PAUSED_ACK_FLAG)) {
            if(!atomic_load(&a->universal_has_last_sent)) return true;
            a->universal_save_requested = true;
            a->transmit_abort_requested = true;
            furi_event_flag_set(a->transmit_flags, TRANSMIT_CANCEL_FLAG);
            furi_event_flag_clear(
                a->transmit_flags,
                TRANSMIT_PAUSE_FLAG | TRANSMIT_STEP_FLAG | TRANSMIT_PAUSED_ACK_FLAG);
            snprintf(a->status, sizeof(a->status), "Saving...");
            refresh_view(a);
        }
        return true;
    }
    if(event == EventUniversalPaused) {
        if(a->transmit_thread && a->transmit_type == TransmitTypeUniversal &&
           !a->transmit_abort_requested) {
            a->universal_transmit_paused = true;
            refresh_view(a);
        }
        return true;
    }
    if(event == EventRemoteTransmitFinished) {
        if(!a->transmit_thread) return true;
        SrTransmitResult result = finish_remote_transmission(a);
        TransmitType transmit_type = a->transmit_type;
        bool universal = transmit_type == TransmitTypeUniversal;
        bool universal_save = a->universal_save_requested;
        bool receiver = transmit_type == TransmitTypeReceiver;
        bool sender = transmit_type == TransmitTypeSender;
        if(universal) {
            a->universal_transmit_paused = false;
            furi_event_flag_clear(
                a->transmit_flags,
                TRANSMIT_PAUSE_FLAG | TRANSMIT_STEP_FLAG | TRANSMIT_PAUSED_ACK_FLAG);
        }
        a->universal_save_requested = false;
        a->transmit_type = TransmitTypeNone;
        furi_event_flag_clear(a->transmit_flags, REMOTE_BUTTON_RELEASED_FLAG);
        uint32_t scene = scene_manager_get_current_scene(a->scene_manager);
        if(universal && universal_save) {
            a->transmit_abort_requested = false;
            a->universal_transmit_in_progress = false;
            if((result == SrTransmitResultAborted ||
                result == SrTransmitResultCompleted) &&
               atomic_load(&a->universal_has_last_sent)) {
                a->dips = atomic_load(&a->universal_last_sent_dips);
                if(sr_format_dips(a->dips, a->name)) {
                    scene_manager_next_scene(a->scene_manager, SceneCreateRemoteName);
                    return true;
                }
                FURI_LOG_E(TAG, "Failed to format selected Universal DIP configuration");
            } else {
                FURI_LOG_E(TAG, "Universal signal selection stopped before a code was sent");
            }
            refresh_view(a);
            return true;
        }
        if(receiver) {
            a->transmit_abort_requested = false;
            if(a->receiver_back_requested) {
                a->receiver_back_requested = false;
                a->receiver_confirm_requested = false;
                scene_manager_previous_scene(a->scene_manager);
                return true;
            }
            if(a->receiver_return_upper_requested) {
                a->receiver_return_upper_requested = false;
                a->transmit_abort_requested = false;
                start_analyze_receiver_batch(a, true);
                return true;
            }
            if(a->receiver_skip_requested) {
                a->receiver_skip_requested = false;
                a->transmit_abort_requested = false;
                if(a->receiver_channel_scan_mode) {
                    a->receiver_scan_channel++;
                    if(a->receiver_scan_channel >= SR_CHANNEL_COUNT) {
                        a->receiver_channel_scan_mode = false;
                        a->receiver_channel = ANALYZE_RECEIVER_UNKNOWN_CHANNEL;
                        a->receiver_stage = ReceiverStageFailed;
                        refresh_view(a);
                    } else {
                        start_analyze_receiver_channel_scan(a);
                    }
                    return true;
                }
                start_analyze_receiver_batch(a, false);
                return true;
            }
            if(a->receiver_confirm_requested &&
               (result == SrTransmitResultCompleted || result == SrTransmitResultAborted)) {
                if(a->receiver_channel_scan_mode)
                    accept_analyze_receiver_channel(a);
                else
                    accept_analyze_receiver_candidate(a);
                return true;
            }
            a->receiver_confirm_requested = false;
            if(result == SrTransmitResultAborted) {
                scene_manager_previous_scene(a->scene_manager);
                return true;
            }
            if(result == SrTransmitResultCompleted) {
                a->receiver_batch_progress = a->receiver_batch_total;
                a->receiver_stage =
                    a->receiver_stage == ReceiverStageChannelScanSending ?
                        ReceiverStageChannelScanFeedback :
                        ReceiverStageFeedback;
                snprintf(a->status, sizeof(a->status), "Did receiver switch?");
            } else {
                a->receiver_stage = ReceiverStageTransmitError;
                snprintf(a->status, sizeof(a->status), "Transmit failed");
            }
            refresh_view(a);
            return true;
        }
        if(universal && scene == SceneUniversal && result == SrTransmitResultCompleted) {
            atomic_store(&a->universal_progress, UNIVERSAL_TRANSMISSION_COUNT);
            a->transmit_abort_requested = false;
            snprintf(a->status, sizeof(a->status), "Signals sent");
            refresh_view(a);
            if(furi_timer_start(a->universal_progress_timer, furi_ms_to_ticks(450)) !=
               FuriStatusOk) {
                FURI_LOG_E(TAG, "Failed to start Universal progress dismissal timer");
                a->universal_transmit_in_progress = false;
                refresh_view(a);
            }
        } else if(universal) {
            a->universal_transmit_in_progress = false;
            a->transmit_abort_requested = false;
            if(a->universal_back_guard) arm_universal_back_guard(a);
            refresh_view(a);
        } else if(scene == SceneRemoteControl) {
            refresh_view(a);
        } else if(scene == SceneAnalyzeSender && sender) {
            refresh_view(a);
        } else if(scene == SceneAnalyzeSender) {
            start_analyze_sender(a);
        }
        return true;
    }
    return scene_manager_handle_custom_event(a->scene_manager, event);
}
static bool dispatcher_navigation_event(void* context) {
    App* a = context;
    if(!a || !a->scene_manager) return false;
    uint32_t scene = scene_manager_get_current_scene(a->scene_manager);
    if(a->create_from_file_flow &&
       (scene == SceneCreateFromFile || scene == SceneCreateRemoteName ||
        scene == SceneNameError)) {
        if(!scene_manager_search_and_switch_to_another_scene(
               a->scene_manager, SceneMainMenu)) {
            FURI_LOG_E(TAG, "Main menu missing after Create From File navigation");
        }
        a->create_from_file_flow = false;
        return true;
    }
    if(scene == SceneCreateFromFile || scene == SceneReadFromFileError) {
        if(!scene_manager_search_and_switch_to_another_scene(
               a->scene_manager, SceneMainMenu)) {
            FURI_LOG_E(TAG, "Main menu missing after Create From File navigation");
        }
        return true;
    }
    if(scene == SceneDipConfigError) {
        return_to_main_menu_after_dip_error(a);
        return true;
    }
    if(a->transmit_thread && a->transmit_type == TransmitTypeReceiver) {
        furi_event_flag_set(a->transmit_flags, TRANSMIT_CANCEL_FLAG);
        a->receiver_back_requested = true;
        a->transmit_abort_requested = true;
        snprintf(a->status, sizeof(a->status), "Canceling...");
        refresh_view(a);
        return true;
    }
    if(scene == SceneUniversal && a->universal_back_guard) return true;
    if(scene == SceneUniversal && handle_universal_back(a)) return true;
    if(a->transmit_thread && a->transmit_type == TransmitTypeRemoteHold) {
        furi_event_flag_set(a->transmit_flags, REMOTE_BUTTON_RELEASED_FLAG);
        return scene_manager_handle_back_event(a->scene_manager);
    }
    return scene_manager_handle_back_event(a->scene_manager);
}

static void menu_callback(void* context, uint32_t index) {
    App* a = context;
    if(!a || !a->dispatcher) return;
    view_dispatcher_send_custom_event(a->dispatcher, index);
}

static void draw_analyze_receiver_progress(Canvas* c, const App* a, bool move_up_one_line) {
    char dips_text[SR_DIP_COUNT * 2U];
    char dips_line[24];
    int current_dip_start = -1;
    uint8_t highlighted_position =
        a->receiver_stage == ReceiverStageIterationConfirm ?
            a->receiver_retry_position : a->receiver_position;
    for(uint8_t i = 0; i < SR_DIP_COUNT; i++) {
        dips_text[i * 2U] = (a->receiver_known_mask & (1U << i)) ?
                                ((a->receiver_known_dips & (1U << i)) ? 'U' : 'L') :
                                '?';
        if(i == highlighted_position && highlighted_position < SR_DIP_COUNT)
            current_dip_start = i * 2U;
        dips_text[i * 2U + 1U] = i + 1U < SR_DIP_COUNT ? ' ' : '\0';
    }
    snprintf(dips_line, sizeof(dips_line), "DIP: %s", dips_text);

    canvas_set_font(c, FontSecondary);
    size_t canvas_width_px = canvas_width(c);
    size_t dips_width = canvas_string_width(c, dips_line);
    int dips_x = dips_width <= canvas_width_px ?
                     (int)((canvas_width_px - dips_width) / 2U) :
                     0;
    canvas_draw_str(c, dips_x, move_up_one_line ? 41 : 52, dips_line);
    if(current_dip_start >= 0) {
        int x = dips_x + canvas_string_width(c, "DIP: ") +
                (current_dip_start / 2) * canvas_string_width(c, "U ");
        int y = move_up_one_line ? 42 : 53;
        canvas_draw_line(c, x, y, x + canvas_string_width(c, "U"), y);
    }
}

static void draw_cropped_frame(Canvas* c, int x, int y, size_t width, size_t height) {
    canvas_draw_line(c, x + 1, y, x + (int)width - 2, y);
    canvas_draw_line(c, x + 1, y + (int)height - 1, x + (int)width - 2, y + (int)height - 1);
    canvas_draw_line(c, x, y + 1, x, y + (int)height - 2);
    canvas_draw_line(
        c, x + (int)width - 1, y + 1, x + (int)width - 1, y + (int)height - 2);
}

static void draw_cropped_box(Canvas* c, int x, int y, size_t width, size_t height) {
    canvas_draw_box(c, x + 1, y, width - 2, height);
    canvas_draw_box(c, x, y + 1, width, height - 2);
}

static void draw_left_aligned_text(Canvas* c, const char* text, int y) {
    char line[128];
    size_t start = 0;
    size_t text_size = strlen(text);
    int line_y = y;
    const int text_x = 2;
    const int max_text_width = (int)canvas_width(c) - 4;

    while(start < text_size) {
        while(text[start] == ' ') start++;
        if(start >= text_size) break;

        size_t end = start;
        size_t line_end = start;
        while(end < text_size) {
            if(text[end] == ' ') {
                size_t candidate_size = end - start;
                if(candidate_size >= sizeof(line)) break;
                memcpy(line, text + start, candidate_size);
                line[candidate_size] = '\0';
                if(canvas_string_width(c, line) > max_text_width) break;
                line_end = end;
            }
            end++;
        }

        if(line_end == start) {
            while(end < text_size && text[end] != ' ') end++;
            line_end = end;
        }

        size_t line_size = line_end - start;
        if(line_size >= sizeof(line)) line_size = sizeof(line) - 1U;
        memcpy(line, text + start, line_size);
        line[line_size] = '\0';
        canvas_draw_str(c, text_x, line_y, line);
        line_y += 11;
        start = line_end;
        while(start < text_size && text[start] == ' ') start++;
    }
}

static void draw_dip_switch_board(
    Canvas* c,
    const App* a,
    bool show_selected_switch,
    bool show_dip_text) {
    const int board_x = show_selected_switch ? 9 : 7;
    const int board_y = 15;
    const int board_width = show_selected_switch ? 110 : 114;
    const int board_height = show_selected_switch ? 36 : 34;
    const int switch_y = show_selected_switch ? 26 : 27;

    canvas_set_color(c, ColorBlack);
    canvas_draw_box(c, board_x, board_y, board_width, board_height);
    canvas_set_color(c, ColorWhite);
    canvas_draw_frame(c, board_x, board_y, board_width, board_height);
    canvas_draw_box(c, board_x, show_selected_switch ? 28 : 27, 5, 10);
    canvas_draw_str(c, show_selected_switch ? 15 : 13, 25, "ON");
    canvas_draw_str(c, show_selected_switch ? 101 : 103, 25, "DIP");

    for(uint8_t i = 0; i < SR_DIP_COUNT; i++) {
        int switch_x = 28 + i * (show_selected_switch ? 16 : 17);
        bool upper = (a->dips & (1U << i)) != 0;
        canvas_draw_frame(c, switch_x, switch_y, 9, show_selected_switch ? 14 : 14);
        if(!show_selected_switch)
            canvas_draw_line(c, switch_x + 1, switch_y + 7, switch_x + 7, switch_y + 7);
        canvas_draw_box(
            c,
            switch_x + 2,
            upper ? switch_y + 2 : switch_y + 7,
            5,
            5);

        char number[2] = {(char)('1' + i), '\0'};
        if(show_selected_switch && i == a->dip_pos) {
            canvas_draw_box(c, switch_x, switch_y + 15, 9, 9);
            canvas_set_color(c, ColorBlack);
        }
        int number_x = switch_x + 2 + (i == 0 ? 1 : 0);
        canvas_draw_str(c, number_x, switch_y + 23, number);
        canvas_set_color(c, ColorWhite);
    }

    canvas_set_color(c, ColorBlack);
    if(show_dip_text) {
        char dips_text[SR_DIP_TEXT_SIZE];
        char spaced_dips[SR_DIP_COUNT * 2U];
        if(sr_format_dips(a->dips, dips_text)) {
            for(uint8_t i = 0; i < SR_DIP_COUNT; i++) {
                spaced_dips[i * 2U] = dips_text[i];
                spaced_dips[i * 2U + 1U] =
                    i + 1U < SR_DIP_COUNT ? ' ' : '\0';
            }
            int dips_width = canvas_string_width(c, spaced_dips);
            canvas_draw_str(c, canvas_width(c) - dips_width - 2, 63, spaced_dips);
        }
    }
}

static void draw_analyze_receiver(Canvas* c, const App* a) {
    char text[32];
    const char* title = "Analyze Receiver";
    canvas_set_font(c, FontPrimary);
    int title_width = canvas_string_width(c, title);
    canvas_draw_str(c, (canvas_width(c) - title_width) / 2, 9, title);
    canvas_set_font(c, FontSecondary);
    switch(a->receiver_stage) {
    case ReceiverStageSelectChannel: {
        canvas_draw_str(c, 2, 24, "Select channel");
        for(uint8_t i = 0; i <= SR_CHANNEL_COUNT; i++) {
            int x = 10 + i * 20;
            if(i == a->receiver_channel) {
                canvas_draw_box(c, x - 5, 29, 17, 15);
                canvas_set_color(c, ColorWhite);
            }
            char channel[2] = {
                i == ANALYZE_RECEIVER_UNKNOWN_CHANNEL ? '?' : SR_CHANNELS[i],
                '\0'};
            canvas_draw_str(c, x, 40, channel);
            canvas_set_color(c, ColorBlack);
        }
        elements_button_center(c, "Select");
        break;
    }
    case ReceiverStageSelectState:
        canvas_draw_str(c, 2, 24, "Current state:");
        snprintf(
            text,
            sizeof(text),
            "%s",
            a->receiver_state_selection ? "ON" : "OFF");
        canvas_set_font(c, FontPrimary);
        canvas_draw_str(c, 2, 41, text);
        canvas_set_font(c, FontSecondary);
        elements_button_center(c, "Start");
        break;
    case ReceiverStageSending:
    case ReceiverStageChannelScanSending: {
        bool channel_scan = a->receiver_stage == ReceiverStageChannelScanSending;
        uint8_t channel = channel_scan ? a->receiver_scan_channel : a->receiver_channel;
        int progress_y = channel_scan ? 31 : 20;
        int bar_y = channel_scan ? 35 : 24;
        const char* progress_status = a->transmit_abort_requested ?
                                          "Stopping" :
                                          a->receiver_batch_progress >=
                                                  a->receiver_batch_total ?
                                              "Waiting" :
                                              "Sending";
        const char* command = a->receiver_command ? "Off" : "On";
        snprintf(
            text,
            sizeof(text),
            "%s %c-%s: %u/%u",
            progress_status,
            SR_CHANNELS[channel],
            command,
            a->receiver_batch_progress,
            a->receiver_batch_total);
        canvas_draw_str(c, 2, progress_y, text);
        canvas_draw_frame(c, 2, bar_y, 124, 9);
        if(a->receiver_batch_total) {
            uint8_t width = (uint8_t)(
                120U * a->receiver_batch_progress / a->receiver_batch_total);
            if(width) canvas_draw_box(c, 4, bar_y + 2, width, 5);
        }
        if(!a->transmit_abort_requested)
            elements_button_center(c, "Confirm");
        if(!a->transmit_abort_requested && !channel_scan &&
           !a->receiver_testing_upper)
            elements_button_left(c, "Back");
        if(!a->transmit_abort_requested &&
           (channel_scan || a->receiver_testing_upper))
            elements_button_right(c, "Skip");
        break;
    }
    case ReceiverStageFeedback:
        canvas_draw_str(c, 2, 22, "Did it switch?");
        elements_button_left(c, "No");
        elements_button_right(c, "Yes");
        break;
    case ReceiverStageIterationConfirm:
        canvas_draw_str(c, 2, 22, "Iteration complete");
        draw_analyze_receiver_progress(c, a, true);
        elements_button_left(c, "Retry");
        elements_button_right(c, "Continue");
        break;
    case ReceiverStageChannelScanFeedback:
        snprintf(text, sizeof(text), "Channel %c", SR_CHANNELS[a->receiver_scan_channel]);
        canvas_draw_str(c, 2, 22, text);
        canvas_draw_str(c, 2, 35, "Did it switch?");
        elements_button_left(c, "No");
        elements_button_right(c, "Yes");
        break;
    case ReceiverStageComplete: {
        draw_dip_switch_board(c, a, false, false);
        elements_button_center(c, "Create Remote");
        break;
    }
    case ReceiverStageFailed:
        canvas_draw_str(
            c,
            2,
            25,
            a->receiver_channel == ANALYZE_RECEIVER_UNKNOWN_CHANNEL ?
                "Channel not identified" :
                "Code not identified");
        if(a->receiver_channel != ANALYZE_RECEIVER_UNKNOWN_CHANNEL)
            draw_analyze_receiver_progress(c, a, true);
        elements_button_center(c, "Retry");
        elements_button_right(c, "Exit");
        break;
    case ReceiverStageTransmitError:
        canvas_draw_str(c, 2, 22, "TX failed");
        snprintf(text, sizeof(text), "%.10s", a->status);
        canvas_draw_str(c, 2, 34, text);
        canvas_draw_str(c, 2, 45, "OK: retry batch");
        canvas_draw_str(c, 72, 45, "BACK: exit");
        break;
    }
    if(a->receiver_stage != ReceiverStageSelectChannel &&
       a->receiver_stage != ReceiverStageSelectState &&
       a->receiver_stage != ReceiverStageFeedback &&
       a->receiver_stage != ReceiverStageIterationConfirm &&
       a->receiver_stage != ReceiverStageChannelScanFeedback &&
       a->receiver_stage != ReceiverStageChannelScanSending &&
       a->receiver_stage != ReceiverStageComplete &&
       a->receiver_stage != ReceiverStageFailed &&
       !(a->receiver_stage == ReceiverStageTransmitError && a->receiver_channel_scan_mode))
        draw_analyze_receiver_progress(c, a, a->receiver_stage == ReceiverStageSending);
}

static void draw(Canvas* c, void* model) {
    /* ViewDrawCallback receives the model pointer. view_set_context() is used
       for input callbacks, not for the draw callback. */
    App* a = model ? *(App**)model : NULL;
    if(!a) return;
    canvas_clear(c);
    canvas_set_font(c, FontPrimary);
    if(a->creation_in_progress) {
        canvas_set_color(c, ColorWhite);
        canvas_draw_box(c, 14, 8, 100, 48);
        canvas_set_color(c, ColorBlack);
        canvas_draw_frame(c, 14, 8, 100, 48);
        canvas_draw_str(c, 47, 25, "Creating...");
        canvas_draw_frame(c, 24, 34, 80, 10);
        uint8_t progress_width = (uint8_t)(76U * a->creation_progress / 100U);
        if(progress_width) canvas_draw_box(c, 26, 36, progress_width, 6);
        return;
    }
    uint32_t scene = scene_manager_get_current_scene(a->scene_manager);
    if(scene == SceneCreateDipConfig) {
        const char* title = "Create Remote";
        int title_width = canvas_string_width(c, title);
        canvas_draw_str(c, (canvas_width(c) - title_width) / 2, 10, title);
        canvas_set_font(c, FontSecondary);
        draw_dip_switch_board(c, a, true, true);
        elements_button_center(c, "Save");
        return;
    }
    if(scene == SceneCreateFromFile) {
        const char* title = "Create From File";
        int title_width = canvas_string_width(c, title);
        canvas_draw_str(c, (canvas_width(c) - title_width) / 2, 10, title);
        canvas_set_font(c, FontSecondary);
        draw_dip_switch_board(c, a, true, true);
        char channel_command[16];
        snprintf(
            channel_command,
            sizeof(channel_command),
            "%c-%s",
            SR_CHANNELS[a->channel],
            a->command ? "Off" : "On");
        canvas_draw_str(c, 2, 63, channel_command);
        elements_button_center(c, "Save");
        return;
    }
    if(scene == SceneNameError) {
        canvas_draw_frame(c, 17, 8, 94, 48);
        if(a->duplicate_name) {
            canvas_set_font(c, FontPrimary);
            canvas_draw_str(c, 38, 25, "Name already");
            canvas_draw_str(c, 50, 38, "exists!");
        } else {
            canvas_set_font(c, FontPrimary);
            canvas_draw_str(c, 30, 25, "Creation failed");
            canvas_set_font(c, FontSecondary);
            canvas_draw_str(c, 37, 38, a->status[0] ? a->status : "Please retry");
        }
        canvas_set_font(c, FontSecondary);
        canvas_draw_frame(c, 49, 42, 30, 12);
        canvas_draw_str(c, 57, 51, "OK");
        return;
    }
    if(scene == SceneDipConfigError) {
        canvas_set_font(c, FontPrimary);
        canvas_draw_frame(c, 8, 8, 112, 48);
        canvas_draw_str(c, 20, 22, "DIP config missing");
        canvas_draw_str(c, 35, 34, "or invalid");
        canvas_draw_str(c, 22, 46, "Remote not opened");
        elements_button_center(c, "OK");
        return;
    }
    if(scene == SceneReadFromFileError) {
        canvas_set_font(c, FontPrimary);
        int header_width = canvas_string_width(c, "Read From File");
        canvas_draw_str(c, (canvas_width(c) - header_width) / 2, 9, "Read From File");
        canvas_set_font(c, FontSecondary);
        draw_left_aligned_text(c, a->create_from_file_error, 24);
        return;
    }
    if(scene == SceneAnalyzeSender) {
        const char* title = "Analyze Sender";
        canvas_set_font(c, FontPrimary);
        int title_width = canvas_string_width(c, title);
        canvas_draw_str(c, (canvas_width(c) - title_width) / 2, 9, title);
        canvas_set_font(c, FontSecondary);

        if(a->transmit_thread) {
            canvas_draw_str(c, 2, 34, "Sending decoded signal...");
            return;
        }

        char result[SENDER_RESULT_LEN] = {0};
        if(a->sender_mutex &&
           furi_mutex_acquire(
               a->sender_mutex, furi_ms_to_ticks(SENDER_MUTEX_TIMEOUT_MS)) == FuriStatusOk) {
            snprintf(result, sizeof(result), "%s", a->sender_result);
            furi_mutex_release(a->sender_mutex);
        }

        if(!result[0]) {
            canvas_draw_str(c, 2, 34, a->status[0] ? a->status : "Waiting for signal");
        } else {
            char* command_line = strchr(result, '\n');
            if(command_line) *command_line++ = '\0';
            canvas_draw_str(c, 2, 29, result);
            if(command_line) canvas_draw_str(c, 2, 42, command_line);
            elements_button_left(c, "Scan");
            elements_button_center(c, "Send");
            elements_button_right(c, "Save");
        }
        return;
    }
    if(scene == SceneAnalyzeReceiver) {
        draw_analyze_receiver(c, a);
        return;
    }
    canvas_draw_str(c, 2, 10, a->universal ? "Universal" : a->name);
    canvas_set_font(c, FontSecondary);
    for(uint8_t row = 0; row < SR_CHANNEL_COUNT; row++) {
        int header_y = 21 + row * 21;
        int button_y = header_y + 10;
        int button_frame_y = button_y - 9;
        int button_frame_height = 11;
        int button_text_y = button_y;
        int on_x = 4;
        int off_x = 37;
        const int button_width = 23;
        char label[2] = {SR_CHANNELS[row], 0};
        int label_width = canvas_string_width(c, label);
        canvas_draw_str(c, (canvas_width(c) - label_width) / 2, header_y, label);

        if(a->channel == row && a->command == 0) {
            draw_cropped_box(c, on_x, button_frame_y, button_width, button_frame_height);
            canvas_set_color(c, ColorWhite);
        }
        int on_text_width = canvas_string_width(c, SR_COMMANDS[0]);
        canvas_draw_str(
            c,
            on_x + (button_width - on_text_width) / 2,
            button_text_y,
            SR_COMMANDS[0]);
        canvas_set_color(c, ColorBlack);

        if(a->channel == row && a->command == 1) {
            draw_cropped_box(c, off_x, button_frame_y, button_width, button_frame_height);
            canvas_set_color(c, ColorWhite);
        }
        int off_text_width = canvas_string_width(c, SR_COMMANDS[1]);
        canvas_draw_str(
            c,
            off_x + (button_width - off_text_width) / 2,
            button_text_y,
            SR_COMMANDS[1]);
        canvas_set_color(c, ColorBlack);
        draw_cropped_frame(c, on_x, button_frame_y, button_width, button_frame_height);
        draw_cropped_frame(c, off_x, button_frame_y, button_width, button_frame_height);
    }
    if(!a->universal) {
        char dips_label[SR_DIP_TEXT_SIZE];
        if(sr_format_dips(a->dips, dips_label)) canvas_draw_str(c, 2, 126, dips_label);
    }
    if(scene == SceneUniversal && a->universal_transmit_in_progress)
        draw_universal_transmit_overlay(c, a);
    /* No navigation instructions or status line on the remote screen. */
}

static bool input(InputEvent* event, void* context) {
    App* a = context;
    if(!a || !a->dispatcher) return false;
    uint32_t scene = scene_manager_get_current_scene(a->scene_manager);
    if(scene == SceneCreateFromFile) {
        if(event->key == InputKeyOk && event->type == InputTypePress) {
            view_dispatcher_send_custom_event(
                a->dispatcher, EventDipInputBase + InputKeyOk);
            return true;
        }
        if(event->key != InputKeyBack) return true;
    }
    if(scene == SceneUniversal && a->universal_transmit_in_progress) {
        if(event->type != InputTypePress) return true;
        if(event->key == InputKeyLeft)
            view_dispatcher_send_custom_event(a->dispatcher, EventUniversalLeft);
        else if(event->key == InputKeyRight)
            view_dispatcher_send_custom_event(a->dispatcher, EventUniversalRight);
        else if(event->key == InputKeyBack)
            handle_universal_back(a);
        else if(event->key == InputKeyOk)
            view_dispatcher_send_custom_event(a->dispatcher, EventUniversalCenter);
        else if(event->key == InputKeyUp && a->universal_transmit_paused)
            view_dispatcher_send_custom_event(a->dispatcher, EventUniversalSelect);
        return true;
    }
    if(event->key == InputKeyOk &&
       (scene == SceneRemoteControl ||
        (a->transmit_thread && a->transmit_type == TransmitTypeRemoteHold))) {
        if(event->type == InputTypeRelease) {
            furi_event_flag_set(a->transmit_flags, REMOTE_BUTTON_RELEASED_FLAG);
            return true;
        }
        if(scene == SceneRemoteControl && event->type == InputTypePress)
            furi_event_flag_clear(a->transmit_flags, REMOTE_BUTTON_RELEASED_FLAG);
    }
    if(event->type != InputTypePress && event->type != InputTypeRepeat) return false;
    if(event->key == InputKeyBack)
        return false; /* SceneManager handles BACK through dispatcher navigation. */
    if(scene == SceneAnalyzeReceiver) {
        if(event->type != InputTypePress) return true;
        view_dispatcher_send_custom_event(
            a->dispatcher, EventReceiverInputBase + event->key);
        return true;
    }
    if(scene == SceneAnalyzeSender) {
        if(event->type != InputTypePress) return true;
        if(a->transmit_thread) return true;
        bool decoded = false;
        if(a->sender_mutex &&
           furi_mutex_acquire(
               a->sender_mutex, furi_ms_to_ticks(SENDER_MUTEX_TIMEOUT_MS)) == FuriStatusOk) {
            decoded = a->sender_decoded_dips_valid && sr_validate_dips(a->sender_decoded_dips);
            furi_mutex_release(a->sender_mutex);
        }
        if(decoded && event->key == InputKeyLeft)
            view_dispatcher_send_custom_event(a->dispatcher, EventAnalyzeSenderScan);
        else if(decoded && event->key == InputKeyOk)
            view_dispatcher_send_custom_event(a->dispatcher, EventAnalyzeSenderTransmit);
        else if(decoded && event->key == InputKeyRight)
            view_dispatcher_send_custom_event(a->dispatcher, EventAnalyzeSenderSave);
        return true;
    }
    if(scene == SceneDipConfigError) {
        if(event->key == InputKeyOk)
            view_dispatcher_send_custom_event(a->dispatcher, EventDipConfigErrorOk);
        return true;
    }
    if(scene == SceneCreateDipConfig || scene == SceneRemoteControl || scene == SceneUniversal ||
       scene == SceneNameError) {
        if(scene == SceneNameError) {
            if(event->key == InputKeyOk)
                view_dispatcher_send_custom_event(a->dispatcher, EventNameErrorOk);
            return true;
        }
        if((scene == SceneRemoteControl || scene == SceneUniversal) && event->key == InputKeyOk &&
           event->type == InputTypeRepeat) {
            return true;
        }
        view_dispatcher_send_custom_event(a->dispatcher, EventDipInputBase + event->key);
        return true;
    }
    return false;
}

static void name_input_callback(void* context) {
    App* a = context;
    if(a && a->dispatcher) view_dispatcher_send_custom_event(a->dispatcher, EventNameConfirmed);
}

int32_t socket_remote_app(void* p) {
    UNUSED(p);
    App* a = calloc(1, sizeof(App));
    if(!a) return 0;
    atomic_init(&a->universal_progress, 0);
    atomic_init(&a->universal_last_sent_dips, 0);
    atomic_init(&a->universal_has_last_sent, false);
    a->sender_mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    a->sender_flags = furi_event_flag_alloc();
    a->transmit_flags = furi_event_flag_alloc();
    a->universal_progress_timer =
        furi_timer_alloc(universal_progress_timer_callback, FuriTimerTypeOnce, a);
    a->dispatcher = view_dispatcher_alloc();
    a->menu = submenu_alloc();
    a->view = view_alloc();
    a->text_input = text_input_alloc();
    a->dialogs = furi_record_open(RECORD_DIALOGS);
    a->create_from_file_result = furi_string_alloc();
    a->create_from_file_contents = furi_string_alloc();
    a->create_from_file_name = furi_string_alloc();
    a->create_from_file_payload = furi_string_alloc();
    if(!a->sender_mutex || !a->sender_flags || !a->transmit_flags ||
       !a->universal_progress_timer || !a->dispatcher || !a->menu || !a->view ||
       !a->text_input || !a->dialogs || !a->create_from_file_result ||
       !a->create_from_file_contents ||
       !a->create_from_file_name || !a->create_from_file_payload)
        goto cleanup;

    view_set_orientation(a->view, ViewOrientationHorizontal);
    view_set_orientation(submenu_get_view(a->menu), ViewOrientationHorizontal);
    view_set_orientation(text_input_get_view(a->text_input), ViewOrientationHorizontal);

    view_allocate_model(a->view, ViewModelTypeLocking, sizeof(App*));
    *(App**)view_get_model(a->view) = a;
    view_commit_model(a->view, true);

    a->scene_manager = scene_manager_alloc(&scene_handlers, a);
    if(!a->scene_manager) goto cleanup;

    view_dispatcher_set_event_callback_context(a->dispatcher, a);
    view_dispatcher_set_custom_event_callback(a->dispatcher, dispatcher_custom_event);
    view_dispatcher_set_navigation_event_callback(a->dispatcher, dispatcher_navigation_event);

    view_set_context(a->view, a);
    view_set_draw_callback(a->view, draw);
    view_set_input_callback(a->view, input);

    view_dispatcher_add_view(a->dispatcher, VIEW_MENU, submenu_get_view(a->menu));
    view_dispatcher_add_view(a->dispatcher, VIEW_REMOTE, a->view);
    view_dispatcher_add_view(a->dispatcher, VIEW_NAME, text_input_get_view(a->text_input));
    load_remotes(a);

    a->gui = furi_record_open(RECORD_GUI);
    if(!a->gui) goto cleanup_views;
    view_dispatcher_attach_to_gui(a->dispatcher, a->gui, ViewDispatcherTypeFullscreen);
    scene_manager_next_scene(a->scene_manager, SceneMainMenu);
    while(true) {
        view_dispatcher_run(a->dispatcher);
        if(!a->create_from_file_requested) break;
        a->create_from_file_requested = false;
        if(open_create_from_file_browser(a)) {
            FURI_LOG_I(
                TAG,
                "Create From File: selected %s",
                furi_string_get_cstr(a->create_from_file_result));
            if(read_create_from_file(a)) {
                FURI_LOG_I(
                    TAG,
                    "Create From File: loaded %s: %s",
                    furi_string_get_cstr(a->create_from_file_name),
                    furi_string_get_cstr(a->create_from_file_payload));
                if(decode_create_from_file_signal(a)) {
                    a->create_from_file_flow = true;
                    scene_manager_next_scene(a->scene_manager, SceneCreateFromFile);
                } else {
                    scene_manager_next_scene(a->scene_manager, SceneReadFromFileError);
                }
            } else {
                FURI_LOG_W(TAG, "Create From File: rejected invalid file format");
                scene_manager_next_scene(a->scene_manager, SceneReadFromFileError);
            }
            furi_string_reset(a->create_from_file_result);
        }
        view_dispatcher_send_to_front(a->dispatcher);
    }

cleanup_views:
    if(a->universal_progress_timer) furi_timer_stop(a->universal_progress_timer);
    if(a->transmit_thread && a->transmit_flags)
        furi_event_flag_set(a->transmit_flags, TRANSMIT_CANCEL_FLAG);
    if(a->transmit_thread) finish_remote_transmission(a);
    set_purple_send_strobe(false);
    stop_analyze_sender(a);
    set_turquoise_receive_strobe(false);
    if(a->scene_manager) {
        scene_manager_free(a->scene_manager);
        a->scene_manager = NULL;
    }
    if(a->dispatcher) {
        if(a->menu) view_dispatcher_remove_view(a->dispatcher, VIEW_MENU);
        if(a->view) view_dispatcher_remove_view(a->dispatcher, VIEW_REMOTE);
        if(a->text_input) view_dispatcher_remove_view(a->dispatcher, VIEW_NAME);
        view_dispatcher_free(a->dispatcher);
        a->dispatcher = NULL;
    }
    if(a->gui) furi_record_close(RECORD_GUI);
    if(a->dialogs) {
        furi_record_close(RECORD_DIALOGS);
        a->dialogs = NULL;
    }
cleanup:
    if(a->universal_progress_timer) furi_timer_stop(a->universal_progress_timer);
    if(a->transmit_thread && a->transmit_flags)
        furi_event_flag_set(a->transmit_flags, TRANSMIT_CANCEL_FLAG);
    if(a->transmit_thread) finish_remote_transmission(a);
    set_purple_send_strobe(false);
    stop_analyze_sender(a);
    set_turquoise_receive_strobe(false);
    if(a->scene_manager) scene_manager_free(a->scene_manager);
    if(a->text_input) text_input_free(a->text_input);
    if(a->create_from_file_result) furi_string_free(a->create_from_file_result);
    if(a->create_from_file_contents) furi_string_free(a->create_from_file_contents);
    if(a->create_from_file_name) furi_string_free(a->create_from_file_name);
    if(a->create_from_file_payload) furi_string_free(a->create_from_file_payload);
    if(a->dialogs) furi_record_close(RECORD_DIALOGS);
    if(a->view) view_free(a->view);
    if(a->menu) submenu_free(a->menu);
    if(a->dispatcher) view_dispatcher_free(a->dispatcher);
    if(a->universal_progress_timer) furi_timer_free(a->universal_progress_timer);
    if(a->transmit_flags) furi_event_flag_free(a->transmit_flags);
    if(a->sender_flags) furi_event_flag_free(a->sender_flags);
    if(a->sender_mutex) furi_mutex_free(a->sender_mutex);
    free(a);
    return 0;
}
