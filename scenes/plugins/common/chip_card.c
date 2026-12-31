#include "chip_card.h"
#include "chip_retry.h"

#include <dolphin/dolphin.h>
#include <nfc/protocols/iso14443_4a/iso14443_4a_poller.h>
#include <nfc/protocols/iso14443_4b/iso14443_4b_poller.h>
#include <storage/storage.h>
#include <toolbox/hex.h>

#define TAG "Metroflip:ChipCard"

#define CHIP_COMMAND_SIZE  32
#define CHIP_FILE_MAX_SIZE 16384

// How the answer to the name of an application begins
#define SELECT_LINE "\nCommand 00 A4"

struct ChipReader {
    NfcProtocol protocol; // ISO 14443-4, type A or B
    NfcGenericInstance* poller;
    BitBuffer* tx_buffer;
    BitBuffer* rx_buffer;
    FuriString* text;
    size_t start; // of the application in the text
};

static bool chip_is_reading; // the poller of the app belongs to this plugin
static bool chip_has_pages; // the view has a title already
static ChipRetry chip_retry;

/* ── Commands and answers as text ── */

static void chip_cat_bytes(FuriString* text, const uint8_t* data, size_t size) {
    for(size_t i = 0; i < size; i++) {
        furi_string_cat_printf(text, " %02X", data[i]);
    }
}

static void chip_cat_command(FuriString* text, const uint8_t* command, size_t size) {
    furi_string_cat(text, "\nCommand");
    chip_cat_bytes(text, command, size);
    furi_string_push_back(text, ':');
}

static size_t chip_make_select(const ChipApplication* application, uint8_t* command) {
    const uint8_t start[] = {
        0x00, 0xA4, application->is_file ? 0x00 : 0x04, 0x00, application->name_size};
    memcpy(command, start, sizeof(start));
    memcpy(&command[sizeof(start)], application->name, application->name_size);
    command[sizeof(start) + application->name_size] = 0x00;
    return sizeof(start) + application->name_size + 1;
}

int chip_find_answer(
    const char* answers,
    const uint8_t* command,
    size_t command_size,
    uint8_t data[CHIP_ANSWER_SIZE]) {
    memset(data, 0, CHIP_ANSWER_SIZE);
    FuriString* text = furi_string_alloc();
    chip_cat_command(text, command, command_size);
    const char* answer = strstr(answers, furi_string_get_cstr(text));
    if(answer && answer > answers) {
        const char* end = strstr(&answers[1], SELECT_LINE);
        if(end && end < answer) answer = NULL; // of another application
    }
    if(answer) answer += furi_string_size(text);
    furi_string_free(text);
    if(!answer) return -1;

    uint16_t status = 0;
    int size = -2; // the last two bytes are the status
    while(answer[0] == ' ' && size < CHIP_ANSWER_SIZE) {
        uint8_t byte;
        if(!answer[1] || !hex_char_to_uint8(answer[1], answer[2], &byte)) return -1;
        if(size >= 0) data[size] = status >> 8;
        status = status << 8 | byte;
        size++;
        answer += 3;
    }
    return status == 0x9000 ? size : -1;
}

int chip_get_answer(
    const char* answers,
    const ChipCommand* command,
    uint8_t number,
    uint8_t data[CHIP_ANSWER_SIZE]) {
    uint8_t bytes[sizeof(command->command)];
    memcpy(bytes, command->command, sizeof(bytes));
    if(number) bytes[2] = number;
    return chip_find_answer(answers, bytes, sizeof(bytes), data);
}

int chip_get_description(
    const char* answers,
    const ChipApplication* application,
    uint8_t data[CHIP_ANSWER_SIZE]) {
    uint8_t command[CHIP_COMMAND_SIZE];
    size_t size = chip_make_select(application, command);
    return chip_find_answer(answers, command, size, data);
}

const char* chip_find_application(const char* answers, const ChipApplication* application) {
    uint8_t data[CHIP_ANSWER_SIZE];
    FuriString* text = furi_string_alloc();
    chip_cat_command(text, data, chip_make_select(application, data));
    const char* start = strstr(answers, furi_string_get_cstr(text));
    while(start && chip_get_description(start, application, data) < 0) {
        start = strstr(&start[1], furi_string_get_cstr(text)); // that one was refused
    }
    furi_string_free(text);
    return start;
}

const uint8_t*
    chip_find_element(const uint8_t* description, int length, uint16_t tag, size_t size) {
    int i = 0;
    while(i + 3 < length) {
        uint16_t found = description[i++];
        bool has_elements = found & 0x20;
        if((found & 0x1F) == 0x1F) found = found << 8 | description[i++];
        int element_size = description[i++];
        if(element_size == 0x81) element_size = description[i++];
        if(element_size > length - i) return NULL;
        if(found == tag) return element_size >= (int)size ? &description[i] : NULL;
        if(!has_elements) i += element_size; // else the next one is the first one in it
    }
    return NULL;
}

bool chip_get_date(const uint8_t* digits, bool time, DateTime* date) {
    uint8_t values[7] = {0};
    for(size_t i = 0; i < (time ? 7 : 4); i++) {
        if(digits[i] >> 4 > 9 || (digits[i] & 0x0F) > 9) return false;
        values[i] = (digits[i] >> 4) * 10 + (digits[i] & 0x0F);
    }
    *date = (DateTime){
        .year = values[0] * 100 + values[1],
        .month = values[2],
        .day = values[3],
        .hour = values[4],
        .minute = values[5],
        .second = values[6],
    };
    return date->month > 0 && date->month <= 12 && date->day > 0 && date->day <= 31 &&
           date->hour <= 23 && date->minute <= 59;
}

void chip_add_date(View* view, uint8_t page, const char* label, const uint8_t* digits, bool time) {
    DateTime date;
    if(chip_get_date(digits, time, &date)) card_add_date(view, page, label, &date, time);
}

uint8_t chip_add_card_page(View* view, const char* title) {
    if(!chip_has_pages) metroflip_card_view_set_title(view, title);
    uint8_t page = metroflip_card_view_add_page(view, chip_has_pages ? title : "Card Info");
    chip_has_pages = true;
    return page;
}

/* ── Reading the card, on the thread of the poller ── */

const char* chip_get_answers(const ChipReader* reader) {
    return &furi_string_get_cstr(reader->text)[reader->start];
}

ChipStatus chip_send(ChipReader* reader, const uint8_t* command, size_t size) {
    bit_buffer_copy_bytes(reader->tx_buffer, command, size);
    bit_buffer_reset(reader->rx_buffer);
    int error = reader->protocol == NfcProtocolIso14443_4b ?
                    (int)iso14443_4b_poller_send_block(
                        reader->poller, reader->tx_buffer, reader->rx_buffer) :
                    (int)iso14443_4a_poller_send_block(
                        reader->poller, reader->tx_buffer, reader->rx_buffer);

    size_t length = bit_buffer_get_size_bytes(reader->rx_buffer);
    if(error != 0 || length < 2) {
        FURI_LOG_E(TAG, "Command %02X: error %d, %zu bytes", command[1], error, length);
        return ChipStatusLost;
    }

    const uint8_t* answer = bit_buffer_get_data(reader->rx_buffer);
    chip_cat_command(reader->text, command, size);
    chip_cat_bytes(reader->text, answer, length);
    bool is_ok = answer[length - 2] == 0x90 && answer[length - 1] == 0x00;
    return is_ok ? ChipStatusOk : ChipStatusRefused;
}

/* Read an application. Refused if the card does not have it. Some cards accept any name, they do
 * not have it either when they refuse all of its commands, if it has some. */
static ChipStatus chip_read_part(ChipReader* reader, const ChipApplication* application) {
    uint8_t select[CHIP_COMMAND_SIZE];
    reader->start = furi_string_size(reader->text);
    ChipStatus status = chip_send(reader, select, chip_make_select(application, select));
    if(status != ChipStatusOk) return status;
    if(application->read) return application->read(reader);

    ChipStatus result = application->commands_count ? ChipStatusRefused : ChipStatusOk;
    for(size_t i = 0; i < application->commands_count; i++) {
        const ChipCommand* read = &application->commands[i];
        uint8_t command[sizeof(read->command)];
        memcpy(command, read->command, sizeof(command));
        uint8_t number = 0;
        do {
            if(read->records) command[2] = ++number;
            status = chip_send(reader, command, sizeof(command));
            if(status == ChipStatusLost) return ChipStatusLost;
            if(status == ChipStatusOk) result = ChipStatusOk;
        } while(status == ChipStatusOk && number < read->records);
    }
    return result;
}

static ChipStatus chip_read_application(ChipReader* reader, const ChipApplication* application) {
    ChipStatus status = chip_read_part(reader, application);
    while(status == ChipStatusOk && application->next) {
        application = application->next;
        if(chip_read_part(reader, application) == ChipStatusLost) status = ChipStatusLost;
    }
    return status;
}

static bool chip_read_card(Metroflip* app, NfcGenericInstance* poller) {
    ChipReader reader = {
        .protocol = app->protocol,
        .poller = poller,
        .tx_buffer = bit_buffer_alloc(CHIP_COMMAND_SIZE),
        .rx_buffer = bit_buffer_alloc(CHIP_ANSWER_SIZE + 2),
        .text = app->calypso_file_data,
    };
    furi_string_printf(
        reader.text,
        "Version: 1\nDevice Type: %s\nCard Type: %s",
        nfc_device_get_protocol_name(app->protocol),
        app->card_type);
    if(app->protocol == NfcProtocolIso14443_4a && app->hist_bytes_count) {
        furi_string_cat(reader.text, "\nHistorical Bytes:");
        chip_cat_bytes(reader.text, app->hist_bytes, app->hist_bytes_count);
    }

    ChipStatus status = ChipStatusRefused;
    for(size_t i = 0; status != ChipStatusLost && chip_applications[i]; i++) {
        status = chip_read_application(&reader, chip_applications[i]);
        if(status == ChipStatusOk && !chip_applications[i]->has_more) break;
    }

    bit_buffer_free(reader.tx_buffer);
    bit_buffer_free(reader.rx_buffer);
    return status != ChipStatusLost;
}

static NfcCommand chip_poller_callback(NfcGenericEvent event, void* context) {
    Metroflip* app = context;
    bool is_ready;
    if(event.protocol == NfcProtocolIso14443_4b) {
        const Iso14443_4bPollerEvent* poller_event = event.event_data;
        is_ready = poller_event->type == Iso14443_4bPollerEventTypeReady;
    } else {
        const Iso14443_4aPollerEvent* poller_event = event.event_data;
        is_ready = poller_event->type == Iso14443_4aPollerEventTypeReady;
    }
    if(!is_ready) return chip_greet_again(&chip_retry);

    // The rest is done by the main thread
    bool success = chip_read_card(app, event.instance);
    view_dispatcher_send_custom_event(
        app->view_dispatcher,
        success ? MetroflipCustomEventPollerSuccess : MetroflipCustomEventPollerFail);
    return NfcCommandStop;
}

static void chip_start_reading(Metroflip* app) {
    app->poller = nfc_poller_alloc(app->nfc, app->protocol);
    nfc_poller_start(app->poller, chip_poller_callback, app);
    chip_is_reading = true;
}

static void chip_stop_reading(Metroflip* app) {
    if(!chip_is_reading) return;
    nfc_poller_stop(app->poller);
    nfc_poller_free(app->poller);
    app->poller = NULL;
    chip_is_reading = false;
}

static void chip_load_file(Metroflip* app) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    if(storage_file_open(file, app->file_path, FSAM_READ, FSOM_OPEN_EXISTING)) {
        size_t size = MIN(storage_file_size(file), (uint64_t)CHIP_FILE_MAX_SIZE);
        char* text = malloc(size + 1);
        text[storage_file_read(file, text, size)] = '\0';
        furi_string_set(app->calypso_file_data, text);
        free(text);
    }
    storage_file_close(file);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
}

/* ── The plugin ── */

static bool chip_show_applications(View* view, const char* answers) {
    chip_has_pages = false;
    for(size_t i = 0; chip_applications[i]; i++) {
        const ChipApplication* application = chip_applications[i];
        const char* start = application->show ? chip_find_application(answers, application) : NULL;
        if(start) application->show(view, start, application);
    }
    return chip_has_pages;
}

static void chip_show(Metroflip* app) {
    View* view = metroflip_card_view_alloc(app);
    if(chip_show_applications(view, furi_string_get_cstr(app->calypso_file_data))) {
        if(app->data_loaded) {
            metroflip_card_view_set_delete(view, true);
        } else {
            metroflip_card_view_set_save(view, true);
        }
        metroflip_card_view_show(app);
    } else {
        // The page for unknown cards offers to save the text, if there is one
        if(app->data_loaded) furi_string_reset(app->calypso_file_data);
        view_dispatcher_send_custom_event(app->view_dispatcher, MetroflipCustomEventWrongCard);
    }
}

static void chip_on_enter(Metroflip* app) {
    dolphin_deed(DolphinDeedNfcRead);

    if(app->data_loaded) {
        chip_load_file(app);
        chip_show(app);
        return;
    }

    popup_set_icon(app->popup, 0, 3, &I_RFIDDolphinReceive_97x61);
    popup_set_header(app->popup, "Apply\n card to\nthe back", 68, 30, AlignLeft, AlignTop);
    view_dispatcher_switch_to_view(app->view_dispatcher, MetroflipViewPopup);
    chip_retry = (ChipRetry){0};
    chip_start_reading(app);
    metroflip_app_blink_start(app);
}

static bool chip_on_event(Metroflip* app, SceneManagerEvent event) {
    if(event.type != SceneManagerEventTypeCustom) return false;

    if(event.event == MetroflipCustomEventPollerFail) {
        chip_stop_reading(app);
        if(!chip_is_stuck(&chip_retry, furi_string_size(app->calypso_file_data))) {
            popup_set_header(
                app->popup, "Read failed.\nHold card\nsteady...", 68, 30, AlignLeft, AlignTop);
            chip_start_reading(app);
            return true;
        }
    } else if(event.event != MetroflipCustomEventPollerSuccess) {
        return false;
    }

    chip_stop_reading(app);
    metroflip_app_blink_stop(app);
    notification_message(app->notifications, &sequence_single_vibro);
    chip_show(app);
    return true;
}

static void chip_on_exit(Metroflip* app) {
    chip_stop_reading(app);
    metroflip_app_blink_stop(app);
    popup_reset(app->popup);
}

const FlipperAppPluginDescriptor* chip_plugin_ep(void) {
    static const MetroflipPlugin plugin = {
        .card_name = "Chip Card",
        .plugin_on_enter = chip_on_enter,
        .plugin_on_event = chip_on_event,
        .plugin_on_exit = chip_on_exit,
    };
    static const FlipperAppPluginDescriptor descriptor = {
        .appid = METROFLIP_SUPPORTED_CARD_PLUGIN_APP_ID,
        .ep_api_version = METROFLIP_SUPPORTED_CARD_PLUGIN_API_VERSION,
        .entry_point = &plugin,
    };
    return &descriptor;
}
