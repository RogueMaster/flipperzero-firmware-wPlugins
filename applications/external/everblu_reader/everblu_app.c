#include <datetime/datetime.h>
#include <furi.h>
#include <furi_hal_rtc.h>
#include <gui/elements.h>
#include <gui/gui.h>
#include <gui/modules/number_input.h>
#include <gui/modules/submenu.h>
#include <gui/modules/text_box.h>
#include <gui/modules/text_input.h>
#include <gui/modules/variable_item_list.h>
#include <gui/modules/widget.h>
#include <gui/view_dispatcher.h>
#include <notification/notification_messages.h>
#include "meter.h"
#include "radio.h"

static Lang g_lang;
#define L(de, en) (g_lang == LangEn ? (en) : (de))

#define FORM_FREQ_BASE  433720000UL
#define FORM_FREQ_STEP  5000UL
#define FORM_FREQ_COUNT 41

/* Suche von der Mitte nach aussen, +-50 kHz in 10-kHz-Schritten */
#define SCAN_STEP     10000
#define SCAN_ATTEMPTS 11

#ifndef FAP_VERSION
#define FAP_VERSION "1.0"
#endif

typedef enum {
    ViewMenu, /* Hauptmenue, Zaehlerliste und Zaehlermenue */
    ViewForm,
    ViewText,
    ViewNumber,
    ViewProgress,
    ViewWidget, /* Ergebnis und Meldungen */
    ViewTextBox, /* Details und Verlauf */
} ViewId;

typedef enum {
    ScreenMain,
    ScreenMeterList,
    ScreenMeterMenu,
    ScreenForm,
    ScreenName,
    ScreenSerial,
    ScreenProgress,
    ScreenResult,
    ScreenDetails,
    ScreenHistory,
    ScreenMessage,
    ScreenAbout,
} Screen;

typedef enum {
    EvRead,
    EvMeters,
    EvScan,
    EvHistory,
    EvLang,
    EvAbout,
    EvMeterSelect,
    EvMeterEdit,
    EvMeterDelete,
    EvMeterDeleteConfirmed,
    EvFormName,
    EvFormSerial,
    EvFormSave,
    EvFormRefresh,
    EvWorkerDone,
    EvRetry,
    EvDetails,
    EvStore,
    EvBack,
    EvMeterNew = 99,
    EvMeterBase = 100,
} Event;

typedef struct {
    RadioPhase phase;
    uint8_t percent;
    uint8_t attempt;
    uint8_t attempts;
    uint32_t frequency;
    bool cancelling;
} ProgressModel;

typedef struct {
    Gui* gui;
    Storage* storage;
    NotificationApp* notifications;
    ViewDispatcher* dispatcher;
    Submenu* submenu;
    VariableItemList* form;
    TextInput* text_input;
    NumberInput* number_input;
    View* progress;
    Widget* widget;
    TextBox* text_box;
    FuriString* text;

    Screen screen;
    Screen message_back;

    Meter meter; /* aktiver Zaehler */
    bool has_meter;

    char names[METER_LIST_MAX][METER_NAME_MAX];
    size_t names_count;
    char picked[METER_NAME_MAX]; /* in der Liste angeklickt */

    Meter edit;
    char edit_original[METER_NAME_MAX]; /* leer = neuer Zaehler */
    char name_buffer[METER_NAME_MAX];

    FuriThread* worker;
    volatile bool abort;
    bool scan;
    bool stored;
    RadioResult result;
    RadioReading reading;
    uint32_t result_frequency;
} App;

static void show_main(App* app);
static void show_form(App* app, uint8_t selected);
static void show_meter_list(App* app);
static void show_result(App* app);

static void send(App* app, uint32_t event) {
    view_dispatcher_send_custom_event(app->dispatcher, event);
}

static void go(App* app, Screen screen, ViewId view) {
    app->screen = screen;
    view_dispatcher_switch_to_view(app->dispatcher, view);
}

static void menu_callback(void* context, uint32_t index) {
    send(context, index);
}

/* ---------- Meldungen ---------- */

static void widget_event(App* app, InputType type, Event event) {
    if(type == InputTypeShort) send(app, event);
}
static void on_retry(GuiButtonType button, InputType type, void* context) {
    UNUSED(button);
    widget_event(context, type, EvRetry);
}
static void on_details(GuiButtonType button, InputType type, void* context) {
    UNUSED(button);
    widget_event(context, type, EvDetails);
}
static void on_store(GuiButtonType button, InputType type, void* context) {
    UNUSED(button);
    widget_event(context, type, EvStore);
}
static void on_back(GuiButtonType button, InputType type, void* context) {
    UNUSED(button);
    widget_event(context, type, EvBack);
}
static void on_delete(GuiButtonType button, InputType type, void* context) {
    UNUSED(button);
    widget_event(context, type, EvMeterDeleteConfirmed);
}

static void message_begin(App* app, const char* title, const char* text, Screen back) {
    app->message_back = back;
    widget_reset(app->widget);
    widget_add_string_element(app->widget, 64, 0, AlignCenter, AlignTop, FontPrimary, title);
    widget_add_text_scroll_element(app->widget, 0, 12, 128, 39, text);
}

static void show_message(App* app, const char* title, const char* text, Screen back) {
    message_begin(app, title, text, back);
    widget_add_button_element(app->widget, GuiButtonTypeCenter, "OK", on_back, app);
    go(app, ScreenMessage, ViewWidget);
}

/* ---------- Hauptmenue und Zaehlerliste ---------- */

static void show_main(App* app) {
    submenu_reset(app->submenu);
    submenu_set_header(app->submenu, "EverBlu Reader");
    submenu_add_item(app->submenu, L("Auslesen", "Read"), EvRead, menu_callback, app);
    furi_string_printf(
        app->text,
        L("Zaehler: %s", "Meter: %s"),
        app->has_meter ? app->meter.name : L("anlegen", "set up"));
    submenu_add_item(app->submenu, furi_string_get_cstr(app->text), EvMeters, menu_callback, app);
    submenu_add_item(
        app->submenu, L("Frequenzscan", "Frequency scan"), EvScan, menu_callback, app);
    submenu_add_item(app->submenu, L("Verlauf", "History"), EvHistory, menu_callback, app);
    submenu_add_item(
        app->submenu, L("Sprache: Deutsch", "Language: English"), EvLang, menu_callback, app);
    submenu_add_item(app->submenu, "About", EvAbout, menu_callback, app);
    go(app, ScreenMain, ViewMenu);
}

static void show_meter_list(App* app) {
    app->names_count = meter_list(app->storage, app->names, METER_LIST_MAX);
    submenu_reset(app->submenu);
    submenu_set_header(app->submenu, L("Zaehler", "Meters"));
    for(size_t i = 0; i < app->names_count; i++)
        submenu_add_item(app->submenu, app->names[i], EvMeterBase + i, menu_callback, app);
    if(app->names_count < METER_LIST_MAX)
        submenu_add_item(
            app->submenu, L("+ Neuer Zaehler", "+ New meter"), EvMeterNew, menu_callback, app);
    go(app, ScreenMeterList, ViewMenu);
}

static void show_meter_menu(App* app) {
    submenu_reset(app->submenu);
    submenu_set_header(app->submenu, app->picked);
    submenu_add_item(app->submenu, L("Auswaehlen", "Select"), EvMeterSelect, menu_callback, app);
    submenu_add_item(app->submenu, L("Bearbeiten", "Edit"), EvMeterEdit, menu_callback, app);
    submenu_add_item(app->submenu, L("Loeschen", "Delete"), EvMeterDelete, menu_callback, app);
    go(app, ScreenMeterMenu, ViewMenu);
}

static void select_meter(App* app, const Meter* meter) {
    app->meter = *meter;
    app->has_meter = true;
    meter_set_selected(app->storage, meter->name);
}

static void new_meter(App* app) {
    meter_defaults(&app->edit);
    app->edit_original[0] = 0;
    show_form(app, 0);
}

/* ---------- Formular ---------- */

enum {
    FormName,
    FormYear,
    FormSerial,
    FormFreq,
    FormSave,
};

static void format_freq(char* out, size_t size, uint32_t frequency) {
    snprintf(out, size, "%lu.%03lu", frequency / 1000000, (frequency / 1000) % 1000);
}

static void form_year_changed(VariableItem* item) {
    App* app = variable_item_get_context(item);
    char text[8];
    app->edit.year = variable_item_get_current_value_index(item);
    snprintf(text, sizeof(text), "%02u", app->edit.year);
    variable_item_set_current_value_text(item, text);
}

static void form_freq_changed(VariableItem* item) {
    App* app = variable_item_get_context(item);
    char text[16];
    app->edit.frequency =
        FORM_FREQ_BASE + variable_item_get_current_value_index(item) * FORM_FREQ_STEP;
    format_freq(text, sizeof(text), app->edit.frequency);
    variable_item_set_current_value_text(item, text);
}

static void form_enter(void* context, uint32_t index) {
    App* app = context;
    if(index == FormName) send(app, EvFormName);
    if(index == FormSerial) send(app, EvFormSerial);
    if(index == FormSave) send(app, EvFormSave);
}

static void show_form(App* app, uint8_t selected) {
    char text[16];
    VariableItemList* form = app->form;
    variable_item_list_reset(form);
    variable_item_list_set_enter_callback(form, form_enter, app);

    VariableItem* item = variable_item_list_add(form, "Name", 1, NULL, app);
    variable_item_set_current_value_text(item, app->edit.name);

    item = variable_item_list_add(form, L("Jahr", "Year"), 100, form_year_changed, app);
    variable_item_set_current_value_index(item, app->edit.year);
    snprintf(text, sizeof(text), "%02u", app->edit.year);
    variable_item_set_current_value_text(item, text);

    item = variable_item_list_add(form, L("Seriennr.", "Serial"), 1, NULL, app);
    if(app->edit.serial)
        snprintf(text, sizeof(text), "%lu", app->edit.serial);
    else
        snprintf(text, sizeof(text), "[OK]");
    variable_item_set_current_value_text(item, text);

    item = variable_item_list_add(form, "MHz", FORM_FREQ_COUNT, form_freq_changed, app);
    int32_t index =
        ((int32_t)app->edit.frequency - (int32_t)FORM_FREQ_BASE) / (int32_t)FORM_FREQ_STEP;
    variable_item_set_current_value_index(item, CLAMP(index, FORM_FREQ_COUNT - 1, 0));
    format_freq(text, sizeof(text), app->edit.frequency);
    variable_item_set_current_value_text(item, text);

    variable_item_list_add(form, L("Speichern", "Save"), 0, NULL, app);
    variable_item_list_set_selected_item(form, selected);
    go(app, ScreenForm, ViewForm);
}

static void name_entered(void* context) {
    App* app = context;
    for(char* c = app->name_buffer; *c; c++)
        if(*c < 0x20 || strchr("/\\:*?\"<>|.", *c)) *c = '_';
    strlcpy(app->edit.name, app->name_buffer, sizeof(app->edit.name));
    send(app, EvFormRefresh);
}

static void serial_entered(void* context, int32_t number) {
    App* app = context;
    app->edit.serial = number;
    send(app, EvFormRefresh);
}

static void form_save(App* app) {
    if(!app->edit.serial) {
        show_message(
            app,
            L("Seriennummer fehlt", "Serial missing"),
            L("Sie steht auf dem Label:\n15-0202517-123\n(Jahr-Seriennr.-...)",
              "It is on the label:\n15-0202517-123\n(year-serial-...)"),
            ScreenForm);
        return;
    }
    bool is_new = app->edit_original[0] == 0;
    /* FAT unterscheidet Gross/Klein nicht */
    bool renamed = !is_new && strcasecmp(app->edit_original, app->edit.name) != 0;
    if((is_new || renamed) && meter_exists(app->storage, app->edit.name)) {
        show_message(
            app,
            L("Name vergeben", "Name taken"),
            L("Es gibt schon einen Zaehler\nmit diesem Namen.",
              "A meter with this name\nalready exists."),
            ScreenForm);
        return;
    }
    if(!meter_save(app->storage, &app->edit)) {
        show_message(
            app,
            L("Fehler", "Error"),
            L("Speichern auf SD-Karte\nfehlgeschlagen.", "Saving to SD card\nfailed."),
            ScreenForm);
        return;
    }
    if(renamed) {
        meter_delete(app->storage, app->edit_original);
        meter_rename_history(app->storage, app->edit_original, app->edit.name);
    }
    select_meter(app, &app->edit);
    show_main(app);
}

/* ---------- Auslesen ---------- */

static void progress_draw(Canvas* canvas, void* model) {
    ProgressModel* m = model;
    char text[32], freq[16];
    const char* phases[3];
    phases[RadioPhaseWakeup] = L("Zaehler wecken...", "Waking meter...");
    phases[RadioPhaseWaitAck] = L("Warte auf Antwort...", "Waiting for reply...");
    phases[RadioPhaseWaitData] = L("Empfange Daten...", "Receiving data...");
    canvas_clear(canvas);
    canvas_set_font(canvas, FontPrimary);
    if(m->attempts > 1)
        snprintf(
            text,
            sizeof(text),
            L("Frequenzscan %u/%u", "Freq scan %u/%u"),
            m->attempt,
            m->attempts);
    else
        snprintf(text, sizeof(text), "%s", L("Auslesen", "Reading"));
    canvas_draw_str_aligned(canvas, 64, 2, AlignCenter, AlignTop, text);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(
        canvas,
        64,
        18,
        AlignCenter,
        AlignTop,
        m->cancelling ? L("Abbruch...", "Cancelling...") : phases[m->phase]);
    float value = m->phase == RadioPhaseWakeup  ? m->percent * 0.007f :
                  m->phase == RadioPhaseWaitAck ? 0.75f :
                                                  0.85f;
    elements_progress_bar(canvas, 14, 31, 100, value);
    format_freq(freq, sizeof(freq), m->frequency);
    snprintf(text, sizeof(text), "%s MHz", freq);
    canvas_draw_str_aligned(canvas, 64, 52, AlignCenter, AlignTop, text);
}

static void worker_progress(void* context, RadioPhase phase, uint8_t percent) {
    App* app = context;
    with_view_model(
        app->progress,
        ProgressModel * m,
        {
            m->phase = phase;
            m->percent = percent;
        },
        true);
}

static int32_t worker_thread(void* context) {
    App* app = context;
    uint8_t attempts = app->scan ? SCAN_ATTEMPTS : 1;
    RadioResult best = RadioNoReply;
    for(uint8_t i = 0; i < attempts; i++) {
        int32_t offset = 0;
        if(app->scan) {
            /* 0, +1, -1, +2, -2, ... */
            offset = ((i + 1) / 2) * SCAN_STEP * (i % 2 ? 1 : -1);
        }
        uint32_t frequency = (app->scan ? EVERBLU_FREQ_DEFAULT : app->meter.frequency) + offset;
        with_view_model(
            app->progress,
            ProgressModel * m,
            {
                m->attempt = i + 1;
                m->attempts = attempts;
                m->frequency = frequency;
            },
            true);
        app->result_frequency = frequency;
        app->result = radio_read_meter(
            frequency,
            app->meter.year,
            app->meter.serial,
            &app->abort,
            worker_progress,
            app,
            &app->reading);
        if(app->result == RadioAckOnly || app->result == RadioCrc)
            best = app->result; /* Zaehler war da, weitersuchen */
        else if(app->result != RadioNoReply)
            break;
        if(i + 1 == attempts) app->result = best;
    }
    send(app, EvWorkerDone);
    return 0;
}

static void start_worker(App* app, bool scan) {
    if(!app->has_meter) {
        new_meter(app);
        return;
    }
    app->scan = scan;
    app->abort = false;
    app->stored = false;
    with_view_model(
        app->progress,
        ProgressModel * m,
        {
            memset(m, 0, sizeof(*m));
            m->frequency = app->meter.frequency;
        },
        true);
    go(app, ScreenProgress, ViewProgress);
    notification_message(app->notifications, &sequence_blink_start_cyan);
    app->worker = furi_thread_alloc_ex("EverBluRadio", 4096, worker_thread, app);
    furi_thread_set_priority(app->worker, FuriThreadPriorityHigh);
    furi_thread_start(app->worker);
}

static void stop_worker(App* app) {
    if(!app->worker) return;
    furi_thread_join(app->worker);
    furi_thread_free(app->worker);
    app->worker = NULL;
    notification_message(app->notifications, &sequence_blink_stop);
}

static void show_error(App* app) {
    const char* title = L("Fehler", "Error");
    DateTime dt;
    switch(app->result) {
    case RadioTxForbidden:
        title = L("Senden gesperrt", "TX blocked");
        furi_string_set(
            app->text,
            L("433 MHz ist in deiner\nRegion nicht freigegeben\noder Frequenz ungueltig.",
              "433 MHz is not allowed in\nyour region, or the\nfrequency is invalid."));
        break;
    case RadioHardware:
        title = L("Funkmodul", "Radio");
        furi_string_set(
            app->text,
            L("CC1101 reagiert nicht wie\nerwartet. Bitte nochmal.",
              "CC1101 not responding as\nexpected. Try again."));
        break;
    case RadioAckOnly:
        title = L("Daten fehlen", "Data missing");
        furi_string_set(
            app->text,
            L("Zaehler antwortet, aber die\nDaten kamen nicht an.\nPosition aendern.",
              "Meter answered but the\ndata did not arrive.\nChange position."));
        break;
    case RadioCrc:
        title = L("Pruefsumme falsch", "Checksum error");
        furi_string_set(
            app->text,
            L("Antwort war gestoert.\n1-2 m Abstand probieren\noder Frequenzscan starten.",
              "Reply was garbled.\nTry 1-2 m distance or\nrun a frequency scan."));
        break;
    case RadioWrongMeter:
        title = L("Falscher Zaehler", "Wrong meter");
        furi_string_set(
            app->text,
            L("Antwort passt nicht zu Jahr\nund Seriennummer.",
              "Reply does not match year\nand serial number."));
        break;
    default:
        title = L("Keine Antwort", "No reply");
        furi_hal_rtc_get_datetime(&dt);
        furi_string_reset(app->text);
        if(dt.weekday >= 6 || dt.hour < 8 || dt.hour >= 16)
            furi_string_cat_str(
                app->text,
                L("Viele Zaehler funken nur\nMo-Fr ca. 8-16 Uhr!\n",
                  "Many meters only transmit\nMon-Fri ~8-16h!\n"));
        furi_string_cat_str(
            app->text,
            L("Naeher ran (1-5 m), Jahr\nund Seriennr. pruefen,\nFrequenzscan probieren.",
              "Get closer (1-5 m), check\nyear and serial, try a\nfrequency scan."));
    }
    message_begin(app, title, furi_string_get_cstr(app->text), ScreenMain);
    widget_add_button_element(
        app->widget, GuiButtonTypeLeft, L("Nochmal", "Retry"), on_retry, app);
    widget_add_button_element(app->widget, GuiButtonTypeRight, L("Menue", "Menu"), on_back, app);
    go(app, ScreenMessage, ViewWidget);
}

static void show_result(App* app) {
    const RadianReading* r = &app->reading.reading;
    char text[40];
    widget_reset(app->widget);
    widget_add_string_element(
        app->widget, 64, 0, AlignCenter, AlignTop, FontSecondary, app->meter.name);
    snprintf(text, sizeof(text), "%lu.%03lu m3", r->liters / 1000, r->liters % 1000);
    widget_add_string_element(app->widget, 64, 12, AlignCenter, AlignTop, FontPrimary, text);
    snprintf(
        text, sizeof(text), L("Batterie: %u Monate", "Battery: %u months"), r->battery_months);
    widget_add_string_element(app->widget, 64, 27, AlignCenter, AlignTop, FontSecondary, text);
    snprintf(
        text,
        sizeof(text),
        L("Funkzeit: %02u-%02u Uhr", "Radio: %02u-%02u h"),
        r->hour_start,
        r->hour_end);
    widget_add_string_element(app->widget, 64, 38, AlignCenter, AlignTop, FontSecondary, text);
    widget_add_button_element(app->widget, GuiButtonTypeLeft, L("Neu", "New"), on_retry, app);
    widget_add_button_element(app->widget, GuiButtonTypeCenter, "Details", on_details, app);
    if(!app->stored)
        widget_add_button_element(
            app->widget, GuiButtonTypeRight, L("Speich.", "Save"), on_store, app);
    go(app, ScreenResult, ViewWidget);
}

static void worker_done(App* app) {
    stop_worker(app);
    if(app->result == RadioAborted) {
        show_main(app);
        return;
    }
    notification_message(
        app->notifications, app->result == RadioOk ? &sequence_success : &sequence_error);
    if(app->result != RadioOk) {
        show_error(app);
        return;
    }
    if(app->scan) {
        char freq[16];
        app->meter.frequency = app->result_frequency;
        bool saved = meter_save(app->storage, &app->meter);
        format_freq(freq, sizeof(freq), app->result_frequency);
        furi_string_printf(
            app->text,
            L("%s MHz %s.\nSignal: %d dBm\nAbweichung: %ld Hz",
              "%s MHz %s.\nSignal: %d dBm\nOffset: %ld Hz"),
            freq,
            saved ? L("gespeichert", "saved") : L("(nicht gespeichert)", "(not saved)"),
            app->reading.rssi_dbm,
            app->reading.freq_error_hz);
        show_message(
            app,
            L("Zaehler gefunden", "Meter found"),
            furi_string_get_cstr(app->text),
            ScreenResult);
        return;
    }
    show_result(app);
}

static void show_text(App* app, Screen screen) {
    text_box_reset(app->text_box);
    text_box_set_font(app->text_box, TextBoxFontText);
    text_box_set_text(app->text_box, furi_string_get_cstr(app->text));
    go(app, screen, ViewTextBox);
}

static void show_details(App* app) {
    const RadianReading* r = &app->reading.reading;
    furi_string_printf(
        app->text,
        L("Zaehler: %02u-%07lu\nTyp: %s\nAbfragen: %u\nSignal: %d dBm\nAbweichung: %ld Hz\n",
          "Meter: %02u-%07lu\nType: %s\nReads: %u\nSignal: %d dBm\nOffset: %ld Hz\n"),
        app->meter.year,
        app->meter.serial,
        r->type[0] ? r->type : "?",
        r->read_counter,
        app->reading.rssi_dbm,
        app->reading.freq_error_hz);
    if(r->clock_valid)
        furi_string_cat_printf(
            app->text,
            L("Uhr: %02u.%02u.%02u %02u:%02u\n", "Clock: %02u.%02u.%02u %02u:%02u\n"),
            r->day,
            r->month,
            r->year,
            r->hour,
            r->minute);
    if(r->history_valid) {
        /* Letzter Eintrag ist der juengste Monatswechsel */
        furi_string_cat_printf(
            app->text,
            L("\nVerbrauch pro Monat (L)\nlaufend: %lu\n",
              "\nUsage per month (L)\ncurrent: %lu\n"),
            r->liters - r->history[RADIAN_HISTORY_MONTHS - 1]);
        for(size_t i = RADIAN_HISTORY_MONTHS - 1; i > 0; i--)
            furi_string_cat_printf(
                app->text,
                L("vor %u: %lu\n", "%u ago: %lu\n"),
                (unsigned)(RADIAN_HISTORY_MONTHS - i),
                r->history[i] - r->history[i - 1]);
    }
    show_text(app, ScreenDetails);
}

static void show_about(App* app) {
    furi_string_printf(
        app->text,
        L("Version: %s\n"
          "Entwickelt von: tpmodding\n"
          "Github: github.com/tpmodding/everblu-water-meter-reader\n\n"
          "\e#Beschreibung\n"
          "Liest den eigenen Itron EverBlu Cyble Enhanced Wasserzaehler "
          "(RADIAN, 433,82 MHz) mit dem internen CC1101: Zaehlerstand, "
          "Batterie, Funkzeit und 12-Monats-Verlauf.\n\n"
          "Nur fuer eigene Zaehler verwenden.",
          "Version: %s\n"
          "Developed by: tpmodding\n"
          "Github: github.com/tpmodding/everblu-water-meter-reader\n\n"
          "\e#Description\n"
          "Reads your own Itron EverBlu Cyble Enhanced water meter "
          "(RADIAN, 433.82 MHz) with the internal CC1101: volume, "
          "battery, radio hours and 12-month history.\n\n"
          "Only use with your own meter."),
        FAP_VERSION);
    widget_reset(app->widget);
    widget_add_text_box_element(
        app->widget,
        0,
        0,
        128,
        14,
        AlignCenter,
        AlignBottom,
        "\e#\e!                                                      \e!\n",
        false);
    widget_add_text_box_element(
        app->widget,
        0,
        2,
        128,
        14,
        AlignCenter,
        AlignBottom,
        "\e#\e!       EverBlu Reader        \e!\n",
        false);
    widget_add_text_scroll_element(app->widget, 0, 16, 128, 50, furi_string_get_cstr(app->text));
    go(app, ScreenAbout, ViewWidget);
}

/* ---------- Ereignisse ---------- */

static void show_screen(App* app, Screen screen) {
    switch(screen) {
    case ScreenForm:
        show_form(app, FormName);
        break;
    case ScreenMeterList:
        show_meter_list(app);
        break;
    case ScreenResult:
        show_result(app);
        break;
    default:
        show_main(app);
    }
}

static bool custom_event(void* context, uint32_t event) {
    App* app = context;
    if(event >= EvMeterBase) {
        size_t i = event - EvMeterBase;
        if(i < app->names_count) {
            strlcpy(app->picked, app->names[i], sizeof(app->picked));
            show_meter_menu(app);
        }
        return true;
    }
    /* Doppelte Klicks waehrend der Messung ignorieren */
    if(app->worker && event != EvWorkerDone) return true;

    Meter meter;
    switch(event) {
    case EvRead:
        start_worker(app, false);
        break;
    case EvScan:
        start_worker(app, true);
        break;
    case EvRetry:
        start_worker(app, app->scan && app->result != RadioOk);
        break;
    case EvMeters:
        if(app->has_meter || meter_list(app->storage, app->names, METER_LIST_MAX))
            show_meter_list(app);
        else
            new_meter(app);
        break;
    case EvMeterNew:
        new_meter(app);
        break;
    case EvLang:
        g_lang = g_lang == LangEn ? LangDe : LangEn;
        meter_set_lang(app->storage, g_lang);
        show_main(app);
        break;
    case EvAbout:
        show_about(app);
        break;
    case EvHistory:
        if(app->has_meter)
            history_format(app->storage, app->meter.name, g_lang, app->text);
        else
            furi_string_set(app->text, L("Noch kein Zaehler angelegt.", "No meter set up yet."));
        show_text(app, ScreenHistory);
        break;
    case EvMeterSelect:
    case EvMeterEdit:
        if(!meter_load(app->storage, app->picked, &meter)) {
            show_message(
                app,
                L("Datei ungueltig", "Invalid file"),
                L("Filetype, Version, Year und\nSerial muessen stimmen.",
                  "Filetype, Version, Year and\nSerial must be correct."),
                ScreenMeterList);
        } else if(event == EvMeterSelect) {
            select_meter(app, &meter);
            show_main(app);
        } else {
            app->edit = meter;
            strlcpy(app->edit_original, meter.name, sizeof(app->edit_original));
            show_form(app, FormName);
        }
        break;
    case EvMeterDelete:
        furi_string_printf(
            app->text,
            L("%s wirklich loeschen?\nDer Verlauf bleibt auf\nder SD-Karte.",
              "Delete %s?\nThe history stays on\nthe SD card."),
            app->picked);
        message_begin(
            app, L("Loeschen", "Delete"), furi_string_get_cstr(app->text), ScreenMeterList);
        widget_add_button_element(
            app->widget, GuiButtonTypeLeft, L("Zurueck", "Back"), on_back, app);
        widget_add_button_element(app->widget, GuiButtonTypeRight, L("Ja", "Yes"), on_delete, app);
        go(app, ScreenMessage, ViewWidget);
        break;
    case EvMeterDeleteConfirmed:
        meter_delete(app->storage, app->picked);
        if(app->has_meter && strcasecmp(app->picked, app->meter.name) == 0) app->has_meter = false;
        show_meter_list(app);
        break;
    case EvFormName:
        strlcpy(app->name_buffer, app->edit.name, sizeof(app->name_buffer));
        text_input_reset(app->text_input);
        text_input_set_header_text(app->text_input, L("Name:", "Name:"));
        text_input_set_result_callback(
            app->text_input, name_entered, app, app->name_buffer, sizeof(app->name_buffer), false);
        go(app, ScreenName, ViewText);
        break;
    case EvFormSerial:
        number_input_set_header_text(
            app->number_input, L("Seriennr. (Mitte vom Label)", "Serial (middle of label)"));
        number_input_set_result_callback(
            app->number_input, serial_entered, app, app->edit.serial, 1, METER_SERIAL_MAX);
        go(app, ScreenSerial, ViewNumber);
        break;
    case EvFormRefresh:
        show_form(app, app->screen == ScreenSerial ? FormSerial : FormName);
        break;
    case EvFormSave:
        form_save(app);
        break;
    case EvWorkerDone:
        worker_done(app);
        break;
    case EvDetails:
        show_details(app);
        break;
    case EvStore:
        if(app->stored) break;
        app->stored = history_append(app->storage, &app->meter, &app->reading);
        if(app->stored) {
            notification_message(app->notifications, &sequence_success);
            show_message(
                app, L("Gespeichert", "Saved"), L("Siehe Verlauf.", "See history."), ScreenResult);
        } else {
            show_message(
                app,
                L("Fehler", "Error"),
                L("Speichern auf SD-Karte\nfehlgeschlagen.", "Saving to SD card\nfailed."),
                ScreenResult);
        }
        break;
    case EvBack:
        show_screen(app, app->message_back);
        break;
    default:
        return false;
    }
    return true;
}

static bool navigation_event(void* context) {
    App* app = context;
    switch(app->screen) {
    case ScreenMain:
        return false; /* App beenden */
    case ScreenProgress:
        app->abort = true;
        with_view_model(app->progress, ProgressModel * m, { m->cancelling = true; }, true);
        break;
    case ScreenName:
        show_form(app, FormName);
        break;
    case ScreenSerial:
        show_form(app, FormSerial);
        break;
    case ScreenMeterMenu:
        show_meter_list(app);
        break;
    case ScreenDetails:
        show_result(app);
        break;
    case ScreenMessage:
        show_screen(app, app->message_back);
        break;
    default:
        show_main(app);
    }
    return true;
}

static App* app_alloc(void) {
    App* app = malloc(sizeof(App));
    app->gui = furi_record_open(RECORD_GUI);
    app->storage = furi_record_open(RECORD_STORAGE);
    app->notifications = furi_record_open(RECORD_NOTIFICATION);
    app->text = furi_string_alloc();

    app->dispatcher = view_dispatcher_alloc();
    view_dispatcher_set_event_callback_context(app->dispatcher, app);
    view_dispatcher_set_custom_event_callback(app->dispatcher, custom_event);
    view_dispatcher_set_navigation_event_callback(app->dispatcher, navigation_event);

    app->submenu = submenu_alloc();
    app->form = variable_item_list_alloc();
    app->text_input = text_input_alloc();
    app->number_input = number_input_alloc();
    app->widget = widget_alloc();
    app->text_box = text_box_alloc();
    app->progress = view_alloc();
    view_allocate_model(app->progress, ViewModelTypeLocking, sizeof(ProgressModel));
    view_set_draw_callback(app->progress, progress_draw);

    view_dispatcher_add_view(app->dispatcher, ViewMenu, submenu_get_view(app->submenu));
    view_dispatcher_add_view(app->dispatcher, ViewForm, variable_item_list_get_view(app->form));
    view_dispatcher_add_view(app->dispatcher, ViewText, text_input_get_view(app->text_input));
    view_dispatcher_add_view(
        app->dispatcher, ViewNumber, number_input_get_view(app->number_input));
    view_dispatcher_add_view(app->dispatcher, ViewProgress, app->progress);
    view_dispatcher_add_view(app->dispatcher, ViewWidget, widget_get_view(app->widget));
    view_dispatcher_add_view(app->dispatcher, ViewTextBox, text_box_get_view(app->text_box));
    view_dispatcher_attach_to_gui(app->dispatcher, app->gui, ViewDispatcherTypeFullscreen);
    return app;
}

static void app_free(App* app) {
    app->abort = true;
    stop_worker(app);
    for(ViewId id = ViewMenu; id <= ViewTextBox; id++)
        view_dispatcher_remove_view(app->dispatcher, id);
    submenu_free(app->submenu);
    variable_item_list_free(app->form);
    text_input_free(app->text_input);
    number_input_free(app->number_input);
    widget_free(app->widget);
    text_box_free(app->text_box);
    view_free(app->progress);
    view_dispatcher_free(app->dispatcher);
    furi_string_free(app->text);
    furi_record_close(RECORD_NOTIFICATION);
    furi_record_close(RECORD_STORAGE);
    furi_record_close(RECORD_GUI);
    free(app);
}

int32_t everblu_app(void* p) {
    UNUSED(p);
    App* app = app_alloc();
    meter_storage_init(app->storage);
    g_lang = meter_get_lang(app->storage);

    char name[METER_NAME_MAX];
    if(meter_get_selected(app->storage, name))
        app->has_meter = meter_load(app->storage, name, &app->meter);
    if(!app->has_meter && meter_list(app->storage, app->names, METER_LIST_MAX))
        app->has_meter = meter_load(app->storage, app->names[0], &app->meter);

    show_main(app);
    view_dispatcher_run(app->dispatcher);
    app_free(app);
    return 0;
}
