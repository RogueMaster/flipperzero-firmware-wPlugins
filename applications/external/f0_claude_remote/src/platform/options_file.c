#include "options_file.h"

#include <flipper_format/flipper_format.h>
#include <furi.h>
#include <storage/storage.h>

#include "../core/option_toggle.h"
#include "../core/unassigned_look.h"

struct OptionsFile {
    Storage* storage;

    size_t options[OptionMAX];
    FuriString* layout;
};

typedef struct {
    const char* const* words;
    size_t word_count;
} OptionsFileWordList;

static const char* const options_file_path = APP_DATA_PATH("options.txt");
static const char* const options_file_type = "Claude Remote Options";
static const uint32_t options_file_version = 1;
static const char* const options_file_layout_key = "Layout";

static const char* const options_file_keys[OptionMAX] = {
    [OptionVibration] = "Vibration",
    [OptionBacklight] = "Backlight",
    [OptionUnassigned] = "Unassigned",
};

/* The words flipper_format_write_bool writes (flipper_format_stream.c:315), so a file written
 * before Unassigned reads the same. */
static const char* const options_file_toggle_words[OptionToggleMAX] = {
    [OptionToggleOff] = "false",
    [OptionToggleOn] = "true",
};

static const char* const options_file_look_words[UnassignedLookMAX] = {
    [UnassignedLookDots] = "Dots",
    [UnassignedLookTread] = "Tread",
    [UnassignedLookCross] = "Cross",
};

/* Each option's words in its values' order: a value is written as its word and read as its index. */
static const OptionsFileWordList options_file_word_lists[OptionMAX] = {
    [OptionVibration] = {options_file_toggle_words, COUNT_OF(options_file_toggle_words)},
    [OptionBacklight] = {options_file_toggle_words, COUNT_OF(options_file_toggle_words)},
    [OptionUnassigned] = {options_file_look_words, COUNT_OF(options_file_look_words)},
};

/* Each read opens the file anew, since a key is sought forward from where the last read stopped
 * (flipper_format_stream.c:101). */
static bool options_file_open_existing(FlipperFormat* format) {
    FuriString* type = furi_string_alloc();
    uint32_t version = 0;
    bool opened = flipper_format_file_open_existing(format, options_file_path) &&
                  flipper_format_read_header(format, type, &version) &&
                  furi_string_equal_str(type, options_file_type) &&
                  version == options_file_version;
    furi_string_free(type);

    return opened;
}

static void options_file_write(const OptionsFile* options_file) {
    FlipperFormat* format = flipper_format_file_alloc(options_file->storage);

    if(flipper_format_file_open_always(format, options_file_path) &&
       flipper_format_write_header_cstr(format, options_file_type, options_file_version)) {
        /* An empty value would read back as none (flipper_format_stream.c:231). */
        if(!furi_string_empty(options_file->layout)) {
            flipper_format_write_string(format, options_file_layout_key, options_file->layout);
        }

        for(Option option = 0; option < OptionMAX; option++) {
            size_t value = options_file->options[option];
            flipper_format_write_string_cstr(
                format, options_file_keys[option], options_file_word_lists[option].words[value]);
        }
    }

    flipper_format_file_close(format);
    flipper_format_free(format);
}

OptionsFile* options_file_alloc(void) {
    OptionsFile* options_file = malloc(sizeof(OptionsFile));
    options_file->storage = furi_record_open(RECORD_STORAGE);

    for(Option option = 0; option < OptionMAX; option++) {
        options_file->options[option] = 0;
    }

    options_file->layout = furi_string_alloc();

    return options_file;
}

void options_file_free(OptionsFile* options_file) {
    furi_string_free(options_file->layout);
    furi_record_close(RECORD_STORAGE);
    free(options_file);
}

/* The file is closed whatever the open answered (storage.h:80). */
size_t options_file_read_option(OptionsFile* options_file, Option option, size_t fallback) {
    const OptionsFileWordList* word_list = &options_file_word_lists[option];

    options_file->options[option] = fallback;

    FlipperFormat* format = flipper_format_file_alloc(options_file->storage);
    FuriString* saved = furi_string_alloc();

    if(options_file_open_existing(format) &&
       flipper_format_read_string(format, options_file_keys[option], saved)) {
        for(size_t value = 0; value < word_list->word_count; value++) {
            if(furi_string_equal_str(saved, word_list->words[value])) {
                options_file->options[option] = value;
            }
        }
    }

    furi_string_free(saved);
    flipper_format_file_close(format);
    flipper_format_free(format);

    return options_file->options[option];
}

/* Held before the write, which gets one attempt: held after it, a write cut short would leave the
 * card with no value, and a change back would meet the held one and write nothing. */
void options_file_set_option(OptionsFile* options_file, Option option, size_t value) {
    if(value == options_file->options[option]) {
        return;
    }

    options_file->options[option] = value;
    options_file_write(options_file);
}

const char* options_file_read_layout(OptionsFile* options_file) {
    FlipperFormat* format = flipper_format_file_alloc(options_file->storage);

    if(!options_file_open_existing(format) ||
       !flipper_format_read_string(format, options_file_layout_key, options_file->layout)) {
        furi_string_reset(options_file->layout);
    }

    flipper_format_file_close(format);
    flipper_format_free(format);

    return furi_string_get_cstr(options_file->layout);
}

/* Written at every call: after a move the name always differs from the one held. */
void options_file_set_layout(OptionsFile* options_file, const char* name) {
    furi_string_set_str(options_file->layout, name);
    options_file_write(options_file);
}
