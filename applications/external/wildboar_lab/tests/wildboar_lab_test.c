#include "boar_air_mock.h"
#include "../boar_air.c"

#include "boar_fm_mock.h"
#include "../boar_fm.c"
#include "../boar_book.c"

typedef int FuriHalAdcHandle;
typedef struct {
    int pin;
    const char* name;
    int channel;
    unsigned number;
    bool debug;
} GpioPinRecord;

enum {
    FuriHalAdcChannelNone = -1,
    GpioModeAnalog,
    GpioPullNo,
    GpioSpeedLow
};
static const GpioPinRecord gpio_pins[] = {{1, "PA7", 12, 2, false}, {2, "PA6", 11, 3, false}};
static const size_t gpio_pins_count = COUNT_OF(gpio_pins);
static FuriHalAdcHandle adc;

static FuriHalAdcHandle* furi_hal_adc_acquire(void) {
    return &adc;
}

static void furi_hal_gpio_init(int pin, int mode, int pull, int speed) {
    assert(
        (pin == 1 || pin == 2) && mode == GpioModeAnalog && pull == GpioPullNo &&
        speed == GpioSpeedLow);
}

static void furi_hal_adc_configure(FuriHalAdcHandle* handle) {
    assert(handle == &adc);
}

static uint16_t furi_hal_adc_read(FuriHalAdcHandle* handle, int channel) {
    assert(handle == &adc && (channel == 11 || channel == 12));
    return 2000;
}

static float furi_hal_adc_convert_to_voltage(FuriHalAdcHandle* handle, uint16_t raw) {
    assert(handle == &adc);
    return raw * 0.5f;
}

static void furi_hal_adc_release(FuriHalAdcHandle* handle) {
    assert(handle == &adc);
}

#include "../boar_gpio.c"

enum {
    FuriMutexTypeNormal,
    FuriStatusOk,
    FuriStatusErrorTimeout,
    FuriStatusErrorResource,
    FuriStatusErrorParameter,
    GuiLayerFullscreen
};
typedef int FuriStatus;
#define RECORD_GUI "gui"

typedef int FuriMutex;
typedef int FuriMessageQueue;
typedef int Gui;
typedef struct {
    void (*draw)(Canvas*, void*);
    void* context;
} ViewPort;

typedef struct {
    InputEvent event;
    const char* expected;
} UiStep;

#define PRESS(key, expected) {{key, InputTypeShort}, expected}
static const UiStep steps[] = {
    PRESS(InputKeyOk, "Ohm: voltage"),
    PRESS(InputKeyOk, "OK Done"),
    PRESS(InputKeyUp, "OK Done"),
    PRESS(InputKeyUp, "OK Done"),
    PRESS(InputKeyOk, "R (ohm)"),
    PRESS(InputKeyOk, "OK Done"),
    PRESS(InputKeyDown, "OK Done"),
    PRESS(InputKeyDown, "OK Done"),
    PRESS(InputKeyDown, "OK Done"),
    PRESS(InputKeyDown, "OK Done"),
    PRESS(InputKeyOk, "Calculate"),
    PRESS(InputKeyOk, "12"),
    PRESS(InputKeyBack, "BoarCalc"),
    PRESS(InputKeyOk, "R (ohm)"),
    PRESS(InputKeyDown, "Calculate"),
    PRESS(InputKeyDown, "Calculate"),
    PRESS(InputKeyOk, "12"),
    PRESS(InputKeyBack, "BoarCalc"),
    PRESS(InputKeyOk, "R (ohm)"),
    {{InputKeyOk, InputTypeLong}, "OK Edit"},
    PRESS(InputKeyDown, "Calculate"),
    PRESS(InputKeyDown, "Hold OK: 0"),
    PRESS(InputKeyOk, "0"),
    PRESS(InputKeyBack, "BoarCalc"),
    PRESS(InputKeyRight, "Receiver stopped"),
    {{InputKeyOk, InputTypeLong}, "Connect RDA5807M"},
    PRESS(InputKeyOk, "Wiring: see project docs"),
    PRESS(InputKeyBack, "Receiver stopped"),
    PRESS(InputKeyOk, "Sound: RSSI tone"),
    PRESS(InputKeyBack, "Receiver stopped"),
    PRESS(InputKeyRight, "Scanner stopped"),
    PRESS(InputKeyOk, "Default"),
    PRESS(InputKeyBack, "Scanner stopped"),
    PRESS(InputKeyRight, "BoarLog"),
    PRESS(InputKeyOk, "UD Browse  OK Open"),
    PRESS(InputKeyOk, "BoarRF"),
    PRESS(InputKeyBack, "BoarLog"),
    PRESS(InputKeyBack, "OK Use"),
    PRESS(InputKeyRight, "BoarMemory"),
    PRESS(InputKeyOk, "Favorite 1 / 8"),
    PRESS(InputKeyOk, "433.920 MHz"),
    PRESS(InputKeyBack, "BoarMemory"),
    PRESS(InputKeyBack, "OK Use"),
    PRESS(InputKeyRight, "Ohm's law"),
    PRESS(InputKeyOk, "Ohm's law"),
    PRESS(InputKeyRight, "DC power"),
    PRESS(InputKeyRight, "Resistors"),
    PRESS(InputKeyRight, "Wavelength"),
    PRESS(InputKeyRight, "RSSI"),
    PRESS(InputKeyRight, "RF sound"),
    PRESS(InputKeyRight, "Radio gate"),
    PRESS(InputKeyRight, "Power in dBm"),
    PRESS(InputKeyRight, "ADC input"),
    PRESS(InputKeyRight, "CC1101 RX"),
    PRESS(InputKeyRight, "Ohm's law"),
    PRESS(InputKeyLeft, "CC1101 RX"),
    PRESS(InputKeyBack, "OK Use"),
    PRESS(InputKeyRight, "BoarGPIO"),
    PRESS(InputKeyOk, "Needs connection"),
    PRESS(InputKeyRight, "Pin 3 / PA6"),
    PRESS(InputKeyOk, "OK Confirm connected"),
    PRESS(InputKeyOk, "1000 mV"),
    PRESS(InputKeyBack, "Needs connection"),
    PRESS(InputKeyRight, "BoarCalc"),
    PRESS(InputKeyLeft, "Pin 3 / PA6"),
    PRESS(InputKeyBack, NULL),
};

#undef PRESS

static size_t next_step;
static size_t queue_error_after;
static size_t background_after;
static unsigned background_samples;
static unsigned background_frames;
static bool background_event;
static uint32_t queue_space;
static unsigned queued;
static FuriMessageQueue queue;
static FuriMutex lock;
static ViewPort viewport;

static FuriMutex* furi_mutex_alloc(int type) {
    assert(type == FuriMutexTypeNormal);
    return &lock;
}

static void furi_mutex_acquire(FuriMutex* mutex, uint32_t timeout) {
    assert(mutex == &lock && timeout == FuriWaitForever && !lock);
    lock = 1;
}

static void furi_mutex_release(FuriMutex* mutex) {
    assert(mutex == &lock && lock);
    lock = 0;
}

static void furi_mutex_free(FuriMutex* mutex) {
    assert(mutex == &lock && !lock);
}

static FuriMessageQueue* furi_message_queue_alloc(size_t capacity, size_t event_size) {
    assert(capacity && event_size == sizeof(InputEvent));
    return &queue;
}

static void furi_message_queue_put(FuriMessageQueue* input, const InputEvent* event, int timeout) {
    assert(input == &queue && event && timeout == 0);
    ++queued;
}

static uint32_t furi_message_queue_get_space(FuriMessageQueue* input) {
    assert(input == &queue);
    return queue_space;
}

static FuriStatus
    furi_message_queue_get(FuriMessageQueue* input, InputEvent* event, uint32_t timeout) {
    assert(input == &queue && next_step < COUNT_OF(steps));
    background_event = false;
    if(next_step == background_after && background_samples) {
        assert(timeout == 80);
        tick += timeout;
        rssi = -60 - (int)background_samples--;
        background_event = true;
        return FuriStatusErrorTimeout;
    }
    if(queue_error_after && next_step == queue_error_after) return FuriStatusErrorParameter;
    *event = steps[next_step++].event;
    return FuriStatusOk;
}

static void furi_message_queue_free(FuriMessageQueue* input) {
    assert(input == &queue);
}

static ViewPort* view_port_alloc(void) {
    return &viewport;
}

static void
    view_port_draw_callback_set(ViewPort* view, void (*draw)(Canvas*, void*), void* context) {
    view->draw = draw;
    view->context = context;
}

static void
    view_port_input_callback_set(ViewPort* view, void (*input)(InputEvent*, void*), void* context) {
    assert(view == &viewport && input && context == &queue);
}

static void verify_frame(ViewPort* view, const char* expected) {
    Canvas canvas = {.expected = expected};
    view->draw(&canvas, view->context);
    if(!canvas.found) fprintf(stderr, "Step %zu: text missing: %s\n", next_step, expected);
    assert(canvas.found);
}

static void gui_add_view_port(Gui* gui, ViewPort* view, int layer) {
    (void)gui;
    assert(layer == GuiLayerFullscreen);
    verify_frame(view, "BoarCalc");
}

static void view_port_update(ViewPort* view) {
    if(background_event) ++background_frames;
    verify_frame(view, steps[next_step - 1].expected);
}

static void view_port_enabled_set(ViewPort* view, bool enabled) {
    assert(view == &viewport && !enabled);
}

static void gui_remove_view_port(Gui* gui, ViewPort* view) {
    (void)gui;
    assert(view == &viewport);
}

static void view_port_free(ViewPort* view) {
    assert(view == &viewport);
}

#include "../wildboar_lab.c"

static void write_fixture(const char* path, const void* bytes, size_t size) {
    FILE* file = fopen(path, "wb");
    assert(file && fwrite(bytes, 1, size, file) == size && fclose(file) == 0);
}

static void assert_file(const char* path, const void* bytes, size_t size, bool allow_suffix) {
    FILE* file = fopen(path, "rb");
    assert(file);
    for(size_t i = 0; i < size; ++i) {
        assert(fgetc(file) == ((const unsigned char*)bytes)[i]);
    }
    assert(allow_suffix || fgetc(file) == EOF);
    assert(fclose(file) == 0);
}

static void verify_upgrade(void) {
    // Use literal v0.7 bytes, independently of the current writers.
    static const uint8_t legacy_favorite[] = {0x30, 0xf8, 0xc1, 0xb3};
    static const uint8_t unknown_favorite[] = {1, 2, 3, 4, 5};
    static const uint8_t old_selection[] = {5};
    static const char legacy_log[] = "2026-11-29 19:32:21,433920000,-076,M,N\n"
                                     "2026-11-29 19:32:22,868350000,-062,A,W\n";

    write_fixture("favorite-0.v1", legacy_favorite, sizeof(legacy_favorite));
    write_fixture("favorite-1.v1", unknown_favorite, sizeof(unknown_favorite));
    write_fixture("calc_selection.v1", old_selection, sizeof(old_selection));
    write_fixture(BOAR_LOG_PATH, legacy_log, sizeof(legacy_log) - 1);

    bool writable;
    const size_t selected = load_selection(&writable);
    assert(writable && !strcmp(boar_calc_formulas[selected].title, "Frequency"));
    assert_file("calc_selection.v1", old_selection, sizeof(old_selection), false);

    BoarAir stale = {.channel = {433920000, false}};
    assert(!strcmp(memory_save(&stale), "SD write failed") && stale.memory_occupied[0]);
    assert_file("favorite-0.v1", legacy_favorite, sizeof(legacy_favorite), false);

    BoarAir air = {0};
    boar_air_init(&air);
    boar_air_open(&air, BoarAirMemory);
    assert(air.memories[0].frequency == 868350000 && air.memories[0].wide);
    assert(air.memory_occupied[1] && !air.memories[1].frequency);
    air.channel = (BoarChannel){433920000, false};
    short_write = true;
    assert(!strcmp(memory_save(&air), "SD write failed") && !air.memory_occupied[2]);
    FILE* incomplete = fopen("favorite-2.v1", "rb");
    assert(!incomplete);
    assert(!strcmp(memory_save(&air), "Favorite saved") && air.memory_index == 2);
    assert_file("favorite-0.v1", legacy_favorite, sizeof(legacy_favorite), false);
    assert_file("favorite-1.v1", unknown_favorite, sizeof(unknown_favorite), false);
    static const uint8_t new_favorite[] = {0x00, 0x18, 0xdd, 0x19};
    assert_file("favorite-2.v1", new_favorite, sizeof(new_favorite), false);

    boar_air_open(&air, BoarAirLog);
    assert(air.log_valid && air.log_count == 2 && air.log_entry.automatic);
    assert(air.log_entry.channel.frequency == 868350000 && air.log_entry.channel.wide);
    log_read(&air, 1);
    assert(air.log_valid && !air.log_entry.automatic && air.log_entry.rssi == -76);
    assert(air.log_entry.channel.frequency == 433920000 && !air.log_entry.channel.wide);
    short_write = true;
    assert(!log_append(433920000, -70, false, false));
    assert_file(BOAR_LOG_PATH, legacy_log, sizeof(legacy_log) - 1, true);
    assert(log_append(433920000, -70, false, false));
    assert_file(BOAR_LOG_PATH, legacy_log, sizeof(legacy_log) - 1, true);
    boar_air_open(&air, BoarAirLog);
    assert(air.log_valid && air.log_count == 3 && air.log_entry.rssi == -70);

    static const uint8_t unknown_selection[] = {0xff};
    write_fixture("calc_selection.v1", unknown_selection, sizeof(unknown_selection));
    assert(load_selection(&writable) == 0 && !writable);
    assert_file("calc_selection.v1", unknown_selection, sizeof(unknown_selection), false);
}

static void verify_fm(void) {
    BoarFm fm = {0};
    const InputEvent ok = {InputKeyOk, InputTypeShort};
    boar_fm_input(&fm, &ok);
    assert(!fm.connected && boar_fm_wait(&fm) == FuriWaitForever && !fm_on_bus);
    fm_present = true;
    fm_registers[0] = 0x1234;
    boar_fm_input(&fm, &ok);
    assert(!fm.connected && fm_registers[2] == 0);
    fm_registers[0] = 0x5804;
    boar_fm_input(&fm, &ok);
    assert(fm.connected && fm_registers[2] == 0xc001 && fm_registers[3] == (101 << 6 | 16));
    assert((fm_registers[5] & 15) == 4 && !fm_on_bus);
    fm.channel = 210;
    boar_fm_input(&fm, &(InputEvent){InputKeyRight, InputTypeShort});
    assert(fm.channel == 5 && fm_registers[3] == (5 << 6 | 16));
    boar_fm_input(&fm, &(InputEvent){InputKeyUp, InputTypeShort});
    assert((fm_registers[5] & 15) == 5);
    fm_registers[11] = (60 << 9) | 0x180;
    tick += 250;
    assert(boar_fm_poll(&fm) && fm.station && fm.level == 60);
    boar_fm_stop(&fm);
    assert(!fm.connected && fm_registers[2] == 0 && !fm_on_bus);
    boar_fm_input(&fm, &ok);
    assert(fm.channel == 5 && fm.volume == 5);
    boar_fm_input(&fm, &(InputEvent){InputKeyRight, InputTypeLong});
    assert(fm.seek == 1 && fm.channel == 6 && fm_registers[2] == 1);
    fm_registers[10] = 5;
    tick += 250;
    assert(boar_fm_poll(&fm) && fm.seek == 1 && fm.channel == 7);
    fm_registers[10] = 7;
    tick += 250;
    assert(boar_fm_poll(&fm) && !fm.seek && fm.station && fm.channel == 7);
    assert(fm_registers[2] == 0xc001);
    boar_fm_input(&fm, &ok);
    boar_fm_input(&fm, &(InputEvent){InputKeyOk, InputTypeLong});
    assert(fm.presets[0] == 7 && !fm.dirty);
    boar_fm_stop(&fm);
    fm = (BoarFm){0};
    boar_fm_input(&fm, &ok);
    assert(fm.connected && fm.channel == 7 && fm.presets[0] == 7);
    boar_fm_input(&fm, &(InputEvent){InputKeyLeft, InputTypeLong});
    boar_fm_input(&fm, &ok);
    assert(!fm.seek && fm.channel == 7);
    fm_present = false;
    tick += 250;
    assert(boar_fm_poll(&fm) && !fm.connected && !fm_on_bus);
}

int main(void) {
    verify_fm();
    remove(FM_SETTINGS);
    tick = 0;
    remove(BOAR_LOG_PATH);
    remove("favorite-0.v1");
    verify_upgrade();
    remove(BOAR_LOG_PATH);
    remove("favorite-0.v1");
    remove("favorite-1.v1");
    remove("favorite-2.v1");
    remove("calc_selection.v1");
    assert(log_append(433920000, -76, false, false));
    BoarAir setup = {.channel = {433920000, false}};
    assert(!strcmp(memory_save(&setup), "Favorite saved"));
    while(strcmp(steps[background_after++].expected, "Sound: RSSI tone")) {
        assert(background_after < COUNT_OF(steps));
    }
    background_samples = 6;
    assert(wildboar_lab_app(NULL) == 0);
    assert(next_step == COUNT_OF(steps));
    assert(rssi_reads == 6 && !background_samples && background_frames == 2);
    assert(!live_file_handles && !open_storage_records && !radio_started && !speaker_owned);

    InputEvent repeat = {InputKeyRight, InputTypeRepeat};
    queue_space = InputQueueReserve;
    lab_input(&repeat, &queue);
    assert(queued == 0);
    InputEvent back = {InputKeyBack, InputTypeShort};
    lab_input(&back, &queue);
    assert(queued == 1);
    queue_space = InputQueueReserve + 1;
    lab_input(&repeat, &queue);
    assert(queued == 2);

    next_step = 0;
    queue_error_after = 0;
    while(strcmp(steps[queue_error_after++].expected, "Sound: RSSI tone")) {
        assert(queue_error_after < COUNT_OF(steps));
    }
    assert(wildboar_lab_app(NULL) == -1);
    assert(!live_file_handles && !open_storage_records && !radio_started && !speaker_owned);
}
