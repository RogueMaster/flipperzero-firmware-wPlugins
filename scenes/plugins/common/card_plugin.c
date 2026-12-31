#include "card_plugin.h"

#include <dolphin/dolphin.h>
#include <nfc/nfc_device.h>
#include <toolbox/stream/buffered_file_stream.h>

void card_add(View* view, uint8_t page, const char* label, const char* format, ...) {
    char value[METROFLIP_CARD_VIEW_VALUE_LEN];
    va_list args;
    va_start(args, format);
    vsnprintf(value, sizeof(value), format, args);
    va_end(args);
    metroflip_card_view_add_field(view, page, label, value, false);
}

void card_add_money(
    View* view,
    uint8_t page,
    const char* label,
    const char* currency,
    int32_t cents) {
    char value[METROFLIP_CARD_VIEW_VALUE_LEN];
    uint32_t amount = labs(cents);
    snprintf(
        value,
        sizeof(value),
        "%s%s%lu.%02lu",
        cents < 0 ? "-" : "",
        currency,
        amount / 100,
        amount % 100);
    metroflip_card_view_add_field(view, page, label, value, true);
}

void card_add_date(View* view, uint8_t page, const char* label, const DateTime* date, bool time) {
    FuriString* text = furi_string_alloc();
    locale_format_datetime_cat(text, date, time);
    metroflip_card_view_add_field(view, page, label, furi_string_get_cstr(text), false);
    furi_string_free(text);
}

void card_add_station(
    View* view,
    uint8_t page,
    const char* label,
    const char* list,
    uint32_t number) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    Stream* stream = buffered_file_stream_alloc(storage);
    FuriString* line = furi_string_alloc();
    bool found = false;

    if(buffered_file_stream_open(stream, list, FSAM_READ, FSOM_OPEN_EXISTING)) {
        while(!found && stream_read_line(stream, line)) {
            char* name;
            if(strtoul(furi_string_get_cstr(line), &name, 10) != number || *name != ',') continue;
            found = true;
            furi_string_right(line, name + 1 - furi_string_get_cstr(line));
            furi_string_trim(line);
        }
    }
    if(!found) furi_string_printf(line, "%lu", number);
    metroflip_card_view_add_field(view, page, label, furi_string_get_cstr(line), false);

    furi_string_free(line);
    buffered_file_stream_close(stream);
    stream_free(stream);
    furi_record_close(RECORD_STORAGE);
}

uint8_t card_luhn_digit(const char* number) {
    uint8_t sum = 0;
    bool twice = true; // from the last digit, every other one
    for(size_t i = strlen(number); i > 0; i--) {
        if(number[i - 1] == ' ') continue;
        uint8_t digit = number[i - 1] - '0';
        if(twice) digit *= 2;
        sum += digit / 10 + digit % 10;
        twice = !twice;
    }
    return (10 - sum % 10) % 10;
}

static void card_plugin_on_enter(Metroflip* app) {
    dolphin_deed(DolphinDeedNfcRead);

    View* view = metroflip_card_view_alloc(app);
    metroflip_card_view_set_title(view, card_plugin.title);
    if(card_plugin.show(view, nfc_device_get_data(app->nfc_device, card_plugin.protocol))) {
        if(app->data_loaded) {
            metroflip_card_view_set_delete(view, true);
        } else {
            metroflip_card_view_set_save(view, true);
        }
        metroflip_card_view_show(app);
    } else {
        Widget* widget = app->widget;
        widget_add_text_scroll_element(widget, 0, 0, 128, 64, "\e#Unknown card\n");
        widget_add_button_element(
            widget, GuiButtonTypeRight, "Exit", metroflip_exit_widget_callback, app);
        view_dispatcher_switch_to_view(app->view_dispatcher, MetroflipViewWidget);
    }
}

static bool card_plugin_on_event(Metroflip* app, SceneManagerEvent event) {
    UNUSED(app);
    UNUSED(event);
    return false; // the parse scene takes care of the back button
}

static void card_plugin_on_exit(Metroflip* app) {
    widget_reset(app->widget);
    popup_reset(app->popup);
}

const FlipperAppPluginDescriptor* card_plugin_ep(void) {
    static MetroflipPlugin plugin = {
        .plugin_on_enter = card_plugin_on_enter,
        .plugin_on_event = card_plugin_on_event,
        .plugin_on_exit = card_plugin_on_exit,
    };
    plugin.card_name = card_plugin.title;

    static const FlipperAppPluginDescriptor descriptor = {
        .appid = METROFLIP_SUPPORTED_CARD_PLUGIN_APP_ID,
        .ep_api_version = METROFLIP_SUPPORTED_CARD_PLUGIN_API_VERSION,
        .entry_point = &plugin,
    };
    return &descriptor;
}
