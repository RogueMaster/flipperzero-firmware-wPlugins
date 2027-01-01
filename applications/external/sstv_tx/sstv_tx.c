/* header noise with newer GCC */
#pragma GCC diagnostic ignored "-Wstrict-aliasing"
#include <furi.h>
#include <furi_hal.h>
#include <gui/gui.h>
#include <gui/elements.h>
#include <gui/view_holder.h>
#include <gui/modules/text_input.h>
#include <dialogs/dialogs.h>
#include <storage/storage.h>
#include <flipper_format/flipper_format.h>
#include <lib/subghz/devices/cc1101_configs.h>
#include <lib/drivers/cc1101_regs.h>
#include <stdio.h>
#include <string.h>
#include "convert.h"
#include "overlay.h"
#include "sstv.h"

#define TITLE            "SSTV TX 1.16"
#define IMAGES_PATH      EXT_PATH("sstv") /* created for the pictures of the user */
#define CONVERTED_PATH   APP_DATA_PATH("image.bmp")
#define SETTINGS_PATH    APP_DATA_PATH("settings.txt")
#define SETTINGS_TYPE    "SSTV TX settings"
#define SETTINGS_VERSION 1
#define HEAP_RESERVE     8192 /* left to the system during a conversion */

#define QUEUE_LEN 1024

enum {
    RowImage,
    RowFraming,
    RowText,
    RowMode,
    RowFreq,
    RowPower,
    RowSend,
    RowCount
};
#define VISIBLE_ROWS 4

/* Presets in kHz, in increasing order. Any other frequency can be typed in. */
static const uint32_t freqs[] = {433400, 434000, 434500};
#define FREQ_COUNT  ((int)(sizeof(freqs) / sizeof(freqs[0])))
#define FREQ_DIGITS 6 /* kHz */

/* CC1101 PATABLE values: 300-464 MHz, then 779-928 MHz */
static const uint8_t pa_values[2][3] = {{0x12, 0x0E, 0x34}, {0x03, 0x17, 0x26}};
static const int32_t pa_dbm[] = {-30, -20, -10};
static const char* const position_names[OverlayCount] = {"Off", "Top", "Middle", "Bottom"};
#define POWER_COUNT ((int)(sizeof(pa_dbm) / sizeof(pa_dbm[0])))

typedef struct {
    int mode, power;
    uint32_t khz;
    bool crop;
    int text_position;
    char text[OVERLAY_MAX + 1];
} Settings;

typedef struct {
    Settings saved; /* as in the settings file */
    FuriMessageQueue* input;
    FuriStreamBuffer* stream;
    FuriString* path; /* empty: built-in test card */
    FuriString* browse; /* where the file browser opens: folder or last picture */
    File* file;
    File* converted; /* output of the conversion */
    int converted_mode; /* mode the converted image is made for, -1: none */
    bool converted_crop;
    bool crop; /* fill the picture, instead of showing all of the image */
    int text_position;
    char text[OVERLAY_MAX + 1]; /* written over the picture */
    ViewPort* view_port;
    uint32_t last_draw;
    int percent;
    uint32_t data_offset;
    int bytes_pp;
    bool bottom_up;
    uint8_t raw[SSTV_MAX_W * 4];
    Sstv sstv;
    int row, mode, power;
    uint32_t khz;
    bool editing;
    uint32_t edit_khz;
    int edit_digit; /* 0 = hundreds of MHz */
    bool sending, converting;
    volatile bool done;
    const char* message;
} App;

/* NULL when the firmware lets us transmit there, else the reason. */
static const char* freq_error(uint32_t khz) {
    if(!furi_hal_subghz_is_frequency_valid(khz * 1000)) return "Outside Flipper range";
    if(!furi_hal_region_is_frequency_allowed(khz * 1000)) return "Blocked by firmware";
    return NULL;
}

static void draw_title(Canvas* canvas, const char* title) {
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 2, 9, title);
    canvas_draw_line(canvas, 0, 11, 127, 11);
    canvas_set_font(canvas, FontSecondary);
}

static void draw_freq_editor(Canvas* canvas, App* app) {
    char digit[2] = {0};
    uint32_t khz = app->edit_khz;
    draw_title(canvas, "Frequency (MHz)");
    canvas_set_font(canvas, FontBigNumbers);
    for(int i = FREQ_DIGITS - 1; i >= 0; i--, khz /= 10) {
        int x = 20 + i * 13 + (i > 2 ? 8 : 0);
        digit[0] = '0' + khz % 10;
        canvas_draw_str(canvas, x, 30, digit);
        if(i == app->edit_digit) canvas_draw_box(canvas, x, 33, 11, 2);
    }
    canvas_draw_box(canvas, 60, 28, 2, 2); /* decimal point */
    canvas_set_font(canvas, FontSecondary);
    const char* error = freq_error(app->edit_khz);
    canvas_draw_str(canvas, 2, 44, error ? error : "Transmission possible");
    canvas_draw_str(canvas, 2, 54, "Up/Down: change digit");
    canvas_draw_str(canvas, 2, 63, "OK: confirm");
}

static void draw(Canvas* canvas, void* ctx) {
    App* app = ctx;
    char line[48];
    if(app->editing) {
        draw_freq_editor(canvas, app);
        return;
    }
    draw_title(canvas, TITLE);
    const SstvMode* mode = &sstv_modes[app->mode];
    if(app->converting) {
        snprintf(line, sizeof(line), "Converting... %d%%", app->percent);
        canvas_draw_str(canvas, 2, 33, line);
        canvas_draw_frame(canvas, 2, 38, 124, 8);
        canvas_draw_box(canvas, 4, 40, app->percent * 120 / 100, 4);
        canvas_draw_str(canvas, 2, 60, "Back: cancel");
        return;
    }
    if(app->sending) {
        snprintf(line, sizeof(line), "%s, %u s", mode->name, mode->seconds);
        canvas_draw_str(canvas, 2, 22, line);
        snprintf(line, sizeof(line), "Sending... line %d/%u", app->sstv.line, mode->height);
        canvas_draw_str(canvas, 2, 33, line);
        canvas_draw_frame(canvas, 2, 38, 124, 8);
        canvas_draw_box(canvas, 4, 40, app->sstv.line * 120 / mode->height, 4);
        canvas_draw_str(canvas, 2, 60, "Back: stop");
        return;
    }
    const char* name = "test card";
    if(!furi_string_empty(app->path)) {
        const char* full = furi_string_get_cstr(app->path);
        const char* slash = strrchr(full, '/');
        name = slash ? slash + 1 : full;
    }
    int first = CLAMP(app->row - 1, RowCount - VISIBLE_ROWS, 0);
    for(int i = first; i < first + VISIBLE_ROWS; i++) {
        int y = 22 + (i - first) * 13;
        if(i == RowImage)
            snprintf(line, sizeof(line), "Image: %.30s", name);
        else if(i == RowFraming)
            snprintf(line, sizeof(line), "Framing: < %s >", app->crop ? "Crop" : "Fit");
        else if(i == RowText)
            snprintf(
                line,
                sizeof(line),
                "Text: < %s > %s",
                position_names[app->text_position],
                app->text_position == OverlayOff ? "" : app->text);
        else if(i == RowMode)
            snprintf(line, sizeof(line), "Mode: < %s > %u s", mode->name, mode->seconds);
        else if(i == RowFreq)
            snprintf(line, sizeof(line), "Freq: < %lu.%03lu >", app->khz / 1000, app->khz % 1000);
        else if(i == RowPower)
            snprintf(line, sizeof(line), "Power: < %ld dBm >", pa_dbm[app->power]);
        else
            snprintf(line, sizeof(line), "[ TRANSMIT ]");
        if(app->row == i) canvas_draw_str(canvas, 2, y, ">");
        /* long names and texts must not reach the scrollbar */
        while(canvas_string_width(canvas, line) > 112)
            line[strlen(line) - 1] = 0;
        canvas_draw_str(canvas, 10, y, line);
    }
    elements_scrollbar_pos(canvas, 128, 14, 50, app->row, RowCount);
    const char* message = app->message; /* may be cleared by the main thread meanwhile */
    if(message) {
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_box(canvas, 1, 24, 126, 27);
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_rframe(canvas, 2, 25, 124, 25, 3);
        elements_multiline_text_aligned(canvas, 64, 38, AlignCenter, AlignCenter, message);
    }
}

static void on_input(InputEvent* event, void* ctx) {
    App* app = ctx;
    furi_message_queue_put(app->input, event, 0);
}

static uint32_t le32(const uint8_t* p) {
    return p[0] | (p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

/* Opens a BMP that can be sent as it is, already at the size of the mode. */
static bool open_bmp(App* app, const char* path) {
    uint8_t h[54];
    const SstvMode* mode = &sstv_modes[app->mode];
    if(!storage_file_open(app->file, path, FSAM_READ, FSOM_OPEN_EXISTING)) return false;
    if(storage_file_read(app->file, h, sizeof(h)) != sizeof(h)) return false;
    int32_t width = le32(h + 18), height = le32(h + 22);
    int bpp = h[28];
    uint32_t compression = le32(h + 30);
    app->data_offset = le32(h + 10);
    app->bytes_pp = bpp / 8;
    app->bottom_up = height > 0;
    return h[0] == 'B' && h[1] == 'M' && width == mode->width &&
           (height == mode->height || height == -mode->height) &&
           ((bpp == 24 && compression == 0) ||
            (bpp == 32 && (compression == 0 || compression == 3)));
}

static size_t convert_read(void* ctx, void* data, size_t size) {
    App* app = ctx;
    return storage_file_read(app->file, data, size);
}

static bool convert_seek(void* ctx, uint32_t position) {
    App* app = ctx;
    return storage_file_seek(app->file, position, true);
}

static bool convert_write(void* ctx, const void* data, size_t size) {
    App* app = ctx;
    return storage_file_write(app->converted, data, size) == size;
}

static bool convert_progress(void* ctx, int percent) {
    App* app = ctx;
    app->percent = percent;
    if(furi_get_tick() - app->last_draw > furi_ms_to_ticks(250)) {
        app->last_draw = furi_get_tick();
        view_port_update(app->view_port);
    }
    InputEvent event;
    while(furi_message_queue_get(app->input, &event, 0) == FuriStatusOk)
        if(event.key == InputKeyBack && event.type == InputTypeShort) return false;
    return true;
}

/* malloc stops the Flipper when it fails: check first. */
static void* convert_alloc(size_t size) {
    return memmgr_heap_get_max_free_block() < size + HEAP_RESERVE ? NULL : malloc(size);
}

static const char* const convert_messages[] = {
    [ConvertOk] = NULL,
    [ConvertUnsupported] = "Unsupported format",
    [ConvertInterlaced] = "Interlaced PNG: no support",
    [ConvertProgressive] = "Progressive JPEG: use PNG",
    [ConvertTooBig] = "Image too large",
    [ConvertNoMemory] = "Not enough memory\nRestart the Flipper",
    [ConvertCorrupt] = "Unreadable image",
    [ConvertWriteError] = "SD card write error",
    [ConvertCancelled] = "Conversion cancelled",
};

/* Converts the selected image for the current mode, or only checks its headers.
   Returns NULL or an error message. */
static const char* convert(App* app, bool check_only) {
    const ConvertIo io = {
        .ctx = app,
        .read = convert_read,
        .seek = convert_seek,
        .write = convert_write,
        .progress = convert_progress,
        .alloc = convert_alloc,
    };
    ConvertResult result = ConvertCorrupt;
    if(storage_file_open(
           app->file, furi_string_get_cstr(app->path), FSAM_READ, FSOM_OPEN_EXISTING)) {
        if(check_only) {
            result = convert_check(&io);
        } else {
            const SstvMode* mode = &sstv_modes[app->mode];
            app->percent = 0;
            app->converting = true;
            app->converted_mode = -1;
            view_port_update(app->view_port);
            result = ConvertWriteError;
            if(storage_file_open(app->converted, CONVERTED_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS))
                result = convert_image(&io, mode->width, mode->height, app->crop);
            if(!storage_file_close(app->converted) && result == ConvertOk)
                result = ConvertWriteError;
            if(result == ConvertOk) {
                app->converted_mode = app->mode;
                app->converted_crop = app->crop;
            }
            app->converting = false;
        }
    }
    storage_file_close(app->file);
    return convert_messages[result];
}

/* Leaves app->file open on a BMP of the right size. Returns NULL or an error message. */
static const char* prepare_image(App* app) {
    if(open_bmp(app, furi_string_get_cstr(app->path))) return NULL;
    storage_file_close(app->file);
    if(app->converted_mode != app->mode || app->converted_crop != app->crop) {
        const char* error = convert(app, false);
        if(error) return error;
    }
    if(open_bmp(app, CONVERTED_PATH)) return NULL;
    storage_file_close(app->file);
    app->converted_mode = -1;
    return "Read error";
}

static void test_card_row(int width, int y, uint8_t* rgb) {
    /* colour bars, grey ramp, then a checkerboard */
    static const uint8_t bars[8][3] = {
        {255, 255, 255},
        {255, 255, 0},
        {0, 255, 255},
        {0, 255, 0},
        {255, 0, 255},
        {255, 0, 0},
        {0, 0, 255},
        {0, 0, 0}};
    int scale = width / 320;
    y /= scale;
    for(int x = 0; x < width; x++) {
        uint8_t* p = &rgb[x * 3];
        if(y < 160) {
            memcpy(p, bars[x * 8 / width], 3);
        } else {
            uint8_t v = y < 200 ? x * 255 / (width - 1) : ((x / scale / 20 + y / 20) & 1) * 255;
            p[0] = p[1] = p[2] = v;
        }
    }
}

static bool read_image_row(void* ctx, int y, uint8_t* rgb) {
    App* app = ctx;
    const SstvMode* mode = &sstv_modes[app->mode];
    if(furi_string_empty(app->path)) {
        test_card_row(mode->width, y, rgb);
        return true;
    }
    size_t stride = mode->width * app->bytes_pp;
    int file_row = app->bottom_up ? mode->height - 1 - y : y;
    if(!storage_file_seek(app->file, app->data_offset + file_row * stride, true)) return false;
    if(storage_file_read(app->file, app->raw, stride) != stride) return false;
    for(int x = 0; x < mode->width; x++) {
        const uint8_t* p = &app->raw[x * app->bytes_pp];
        rgb[x * 3] = p[2];
        rgb[x * 3 + 1] = p[1];
        rgb[x * 3 + 2] = p[0];
    }
    return true;
}

static bool read_row(void* ctx, int y, uint8_t* rgb) {
    App* app = ctx;
    const SstvMode* mode = &sstv_modes[app->mode];
    if(!read_image_row(ctx, y, rgb)) return false;
    overlay_row(app->text, app->text_position, mode->width, mode->height, y, rgb);
    return true;
}

/* Interrupt context: only touches the stream buffer. */
static LevelDuration tx_yield(void* ctx) {
    App* app = ctx;
    LevelDuration ld;
    if(furi_stream_buffer_bytes_available(app->stream) >= sizeof(ld)) {
        furi_stream_buffer_receive(app->stream, &ld, sizeof(ld), 0);
        return ld;
    }
    return app->done ? level_duration_reset() : level_duration_wait();
}

/* Queue pulses until the buffer is full or the picture ends. */
static void fill(App* app, bool* level) {
    while(!app->done &&
          furi_stream_buffer_spaces_available(app->stream) >= sizeof(LevelDuration)) {
        uint32_t us = sstv_next(&app->sstv);
        if(!us) {
            app->done = true;
            break;
        }
        *level = !*level;
        LevelDuration ld = level_duration_make(*level, us);
        furi_stream_buffer_send(app->stream, &ld, sizeof(ld), 0);
    }
}

static void transmit(App* app) {
    app->message = freq_error(app->khz);
    if(app->message) {
        return;
    }
    if(!furi_string_empty(app->path)) {
        app->message = prepare_image(app);
        if(app->message) return;
    }

    /* 2-FSK, 2.38 kHz deviation, with our own output power */
    uint8_t preset[128];
    const uint8_t* src = subghz_device_cc1101_preset_2fsk_dev2_38khz_async_regs;
    size_t n = 0;
    while(src[n])
        n += 2;
    furi_check(n + 10 <= sizeof(preset));
    memset(preset, 0, sizeof(preset));
    memcpy(preset, src, n);
    preset[n + 2] = pa_values[app->khz > 600000][app->power];
    /* The pin is sampled at 8x the data rate: raise 4.8 to 153 kBaud (26 us -> 0.8 us) */
    for(size_t i = 0; i < n; i += 2) {
        if(preset[i] == CC1101_MDMCFG4) preset[i + 1] = (preset[i + 1] & 0xF0) | 0x0C;
    }

    sstv_init(&app->sstv, &sstv_modes[app->mode], read_row, app);
    furi_stream_buffer_reset(app->stream);
    app->done = false;
    app->sending = true;
    bool level = false;
    fill(app, &level);

    furi_hal_power_suppress_charge_enter();
    furi_hal_subghz_reset();
    furi_hal_subghz_load_custom_preset(preset);
    furi_hal_subghz_set_frequency_and_path(app->khz * 1000);

    if(!app->sstv.error && furi_hal_subghz_start_async_tx(tx_yield, app)) {
        furi_hal_light_set(LightRed, 255);
        InputEvent event;
        while(!furi_hal_subghz_is_async_tx_complete()) {
            fill(app, &level);
            if(furi_message_queue_get(app->input, &event, 10) == FuriStatusOk &&
               event.key == InputKeyBack && event.type == InputTypeShort) {
                app->message = "Transmission cancelled";
                break;
            }
            if(furi_get_tick() - app->last_draw > furi_ms_to_ticks(500)) {
                app->last_draw = furi_get_tick();
                view_port_update(app->view_port);
            }
        }
        furi_hal_subghz_stop_async_tx();
        furi_hal_light_set(LightRed, 0);
        if(!app->message) app->message = app->sstv.error ? "Read error" : "Image sent";
    } else {
        app->message = app->sstv.error ? "Read error" : "Transmission refused";
    }

    furi_hal_subghz_sleep();
    furi_hal_power_suppress_charge_exit();
    storage_file_close(app->file);
    app->sending = false;
}

/* Next preset above or below the current frequency, wrapping around. */
static uint32_t next_preset(uint32_t khz, bool up) {
    if(up) {
        for(int i = 0; i < FREQ_COUNT; i++)
            if(freqs[i] > khz) return freqs[i];
        return freqs[0];
    }
    for(int i = FREQ_COUNT - 1; i >= 0; i--)
        if(freqs[i] < khz) return freqs[i];
    return freqs[FREQ_COUNT - 1];
}

static void edit_freq(App* app, InputKey key) {
    uint32_t unit = 1;
    for(int i = app->edit_digit; i < FREQ_DIGITS - 1; i++)
        unit *= 10;
    uint32_t digit = app->edit_khz / unit % 10;
    if(key == InputKeyUp) app->edit_khz += digit == 9 ? -9 * unit : unit;
    if(key == InputKeyDown) app->edit_khz -= digit == 0 ? -9 * unit : unit;
    if(key == InputKeyLeft) app->edit_digit = (app->edit_digit + FREQ_DIGITS - 1) % FREQ_DIGITS;
    if(key == InputKeyRight) app->edit_digit = (app->edit_digit + 1) % FREQ_DIGITS;
    if(key == InputKeyBack) app->editing = false;
    /* the reason is already on screen when the frequency is refused */
    if(key == InputKeyOk && !freq_error(app->edit_khz)) {
        app->khz = app->edit_khz;
        app->message = NULL;
        app->editing = false;
    }
}

static Settings current_settings(const App* app) {
    Settings settings = {
        .mode = app->mode,
        .power = app->power,
        .khz = app->khz,
        .crop = app->crop,
        .text_position = app->text_position,
    };
    strcpy(settings.text, app->text);
    return settings;
}

/* Anything missing or not valid keeps its default value. */
static void load_settings(App* app, Storage* storage) {
    FlipperFormat* file = flipper_format_file_alloc(storage);
    FuriString* type = furi_string_alloc();
    uint32_t version, value;
    int32_t dbm;
    bool crop;
    if(flipper_format_file_open_existing(file, SETTINGS_PATH) &&
       flipper_format_read_header(file, type, &version) &&
       furi_string_equal_str(type, SETTINGS_TYPE) && version == SETTINGS_VERSION) {
        if(flipper_format_rewind(file) && flipper_format_read_uint32(file, "VIS code", &value, 1))
            for(int i = 0; i < SSTV_MODE_COUNT; i++)
                if(sstv_modes[i].vis == value) app->mode = i;
        if(flipper_format_rewind(file) &&
           flipper_format_read_uint32(file, "Frequency kHz", &value, 1) && value < 1000000 &&
           !freq_error(value))
            app->khz = value;
        if(flipper_format_rewind(file) && flipper_format_read_int32(file, "Power dBm", &dbm, 1))
            for(int i = 0; i < POWER_COUNT; i++)
                if(pa_dbm[i] == dbm) app->power = i;
        if(flipper_format_rewind(file) && flipper_format_read_bool(file, "Crop", &crop, 1))
            app->crop = crop;
        if(flipper_format_rewind(file) && flipper_format_read_string(file, "Text", type)) {
            strncpy(app->text, furi_string_get_cstr(type), OVERLAY_MAX);
            if(flipper_format_rewind(file) &&
               flipper_format_read_uint32(file, "Text position", &value, 1) &&
               value < OverlayCount && app->text[0])
                app->text_position = value;
        }
    }
    app->saved = current_settings(app);
    furi_string_free(type);
    flipper_format_free(file);
}

static void save_settings(App* app, Storage* storage) {
    Settings now = current_settings(app);
    const Settings* old = &app->saved;
    if(now.mode == old->mode && now.power == old->power && now.khz == old->khz &&
       now.crop == old->crop && now.text_position == old->text_position &&
       !strcmp(now.text, old->text))
        return;
    FlipperFormat* file = flipper_format_file_alloc(storage);
    uint32_t vis = sstv_modes[now.mode].vis, position = now.text_position;
    if(flipper_format_file_open_always(file, SETTINGS_PATH) &&
       flipper_format_write_header_cstr(file, SETTINGS_TYPE, SETTINGS_VERSION) &&
       flipper_format_write_uint32(file, "VIS code", &vis, 1) &&
       flipper_format_write_uint32(file, "Frequency kHz", &now.khz, 1) &&
       flipper_format_write_int32(file, "Power dBm", &pa_dbm[now.power], 1) &&
       flipper_format_write_bool(file, "Crop", &now.crop, 1) &&
       flipper_format_write_uint32(file, "Text position", &position, 1) &&
       (!now.text[0] || flipper_format_write_string_cstr(file, "Text", now.text)))
        app->saved = now;
    flipper_format_free(file);
}

typedef struct {
    FuriSemaphore* closed;
    bool accepted;
} Keyboard;

static void keyboard_accept(void* ctx) {
    Keyboard* keyboard = ctx;
    keyboard->accepted = true;
    furi_semaphore_release(keyboard->closed);
}

static void keyboard_cancel(void* ctx) {
    Keyboard* keyboard = ctx;
    furi_semaphore_release(keyboard->closed);
}

/* Opens the keyboard of the firmware on top of the application, and waits for it. */
static void edit_text(App* app, Gui* gui) {
    char text[OVERLAY_MAX + 1]; /* changed while typing, even when cancelled in the end */
    strcpy(text, app->text);
    Keyboard keyboard = {.closed = furi_semaphore_alloc(1, 0), .accepted = false};
    TextInput* input = text_input_alloc();
    text_input_set_header_text(input, "Callsign or text");
    text_input_set_minimum_length(input, 0);
    text_input_set_result_callback(input, keyboard_accept, &keyboard, text, sizeof(text), false);
    ViewHolder* holder = view_holder_alloc();
    view_holder_attach_to_gui(holder, gui);
    view_holder_set_back_callback(holder, keyboard_cancel, &keyboard);
    view_holder_set_view(holder, text_input_get_view(input));
    furi_semaphore_acquire(keyboard.closed, FuriWaitForever);
    view_holder_set_view(holder, NULL);
    view_holder_free(holder);
    text_input_free(input);
    furi_semaphore_free(keyboard.closed);
    if(!keyboard.accepted) return;
    strcpy(app->text, text);
    if(!text[0])
        app->text_position = OverlayOff;
    else if(app->text_position == OverlayOff)
        app->text_position = OverlayTop;
}

int32_t sstv_tx_app(void* p) {
    UNUSED(p);
    App* app = malloc(sizeof(App));
    memset(app, 0, sizeof(App));
    app->khz = freqs[0];
    app->converted_mode = -1;
    app->input = furi_message_queue_alloc(8, sizeof(InputEvent));
    app->stream =
        furi_stream_buffer_alloc(QUEUE_LEN * sizeof(LevelDuration), sizeof(LevelDuration));
    app->path = furi_string_alloc();
    app->browse = furi_string_alloc_set(IMAGES_PATH);
    Storage* storage = furi_record_open(RECORD_STORAGE);
    storage_simply_mkdir(storage, IMAGES_PATH);
    load_settings(app, storage);
    app->file = storage_file_alloc(storage);
    app->converted = storage_file_alloc(storage);
    DialogsApp* dialogs = furi_record_open(RECORD_DIALOGS);
    Gui* gui = furi_record_open(RECORD_GUI);
    ViewPort* view_port = view_port_alloc();
    app->view_port = view_port;
    view_port_draw_callback_set(view_port, draw, app);
    view_port_input_callback_set(view_port, on_input, app);
    gui_add_view_port(gui, view_port, GuiLayerFullscreen);

    InputEvent event;
    while(true) {
        if(furi_message_queue_get(app->input, &event, FuriWaitForever) != FuriStatusOk) continue;
        if(app->editing && event.type == InputTypeRepeat &&
           (event.key == InputKeyUp || event.key == InputKeyDown))
            event.type = InputTypeShort;
        if(event.type != InputTypeShort) continue;
        if(app->editing) {
            edit_freq(app, event.key);
            view_port_update(view_port);
            continue;
        }
        if(app->message) { /* any key closes the message */
            app->message = NULL;
            view_port_update(view_port);
            continue;
        }
        if(event.key == InputKeyBack) break;
        if(event.key == InputKeyUp) app->row = (app->row + RowCount - 1) % RowCount;
        if(event.key == InputKeyDown) app->row = (app->row + 1) % RowCount;
        if(event.key == InputKeyLeft || event.key == InputKeyRight) {
            bool right = event.key == InputKeyRight;
            int d = right ? 1 : 2;
            if(app->row == RowImage) furi_string_reset(app->path); /* back to test card */
            if(app->row == RowFraming) app->crop = !app->crop;
            if(app->row == RowText) {
                if(app->text[0])
                    app->text_position =
                        (app->text_position + (right ? 1 : OverlayCount - 1)) % OverlayCount;
                else
                    app->message = "Press OK to type a text";
            }
            if(app->row == RowMode)
                app->mode = (app->mode + (right ? 1 : SSTV_MODE_COUNT - 1)) % SSTV_MODE_COUNT;
            if(app->row == RowFreq) app->khz = next_preset(app->khz, right);
            if(app->row == RowPower) app->power = (app->power + d) % POWER_COUNT;
        }
        if(event.key == InputKeyOk) {
            if(app->row == RowImage) {
                DialogsFileBrowserOptions options;
                dialog_file_browser_set_basic_options(&options, ".bmp|.png|.jpg|.jpeg", NULL);
                options.base_path = STORAGE_EXT_PATH_PREFIX;
                FuriString* picked = furi_string_alloc();
                if(dialog_file_browser_show(dialogs, picked, app->browse, &options)) {
                    furi_string_set(app->path, picked);
                    furi_string_set(app->browse, picked);
                    app->converted_mode = -1;
                    app->message = convert(app, true);
                    if(app->message) furi_string_reset(app->path);
                }
                furi_string_free(picked);
            } else if(app->row == RowText) {
                edit_text(app, gui);
            } else if(app->row == RowFreq) {
                app->edit_khz = app->khz;
                app->editing = true;
            } else if(app->row == RowSend) {
                save_settings(app, storage);
                view_port_update(view_port);
                transmit(app);
                furi_message_queue_reset(app->input);
            }
        }
        view_port_update(view_port);
    }

    save_settings(app, storage);
    gui_remove_view_port(gui, view_port);
    view_port_free(view_port);
    furi_record_close(RECORD_GUI);
    furi_record_close(RECORD_DIALOGS);
    storage_file_free(app->file);
    storage_file_free(app->converted);
    storage_simply_remove(storage, CONVERTED_PATH);
    furi_record_close(RECORD_STORAGE);
    furi_string_free(app->path);
    furi_string_free(app->browse);
    furi_stream_buffer_free(app->stream);
    furi_message_queue_free(app->input);
    free(app);
    return 0;
}
