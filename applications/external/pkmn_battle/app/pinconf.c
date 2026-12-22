// SPDX-License-Identifier: BSD-2-Clause
// Adapted from flipper_gblink gblink/gblink_pinconf.c, Copyright (c) 2023 KBEmbedded
#include "pinconf.h"

#include <flipper_format/flipper_format.h>
#include <furi.h>
#include <gblink.h>
#include <gblink/include/gblink_pinconf.h>

#define PINCONF_PATH    APP_DATA_PATH(".gblink_pinconf")
#define PINCONF_TYPE    "Flipper GB Link Pinconf"
#define PINCONF_VERSION 1

static const char* const default_modes[PINOUT_COUNT] = {
    [PINOUT_ORIGINAL] = "Original",
    [PINOUT_MALVEKE_EXT1] = "MLVK2.5",
};

static const struct {
    const char* key;
    gblink_bus_pins pin;
} custom_pins[] = {
    {"SI", PIN_SERIN},
    {"SO", PIN_SEROUT},
    {"CLK", PIN_CLK},
};

void pkb_pinconf_load(Storage* storage, void* gblink) {
    FlipperFormat* ff = flipper_format_file_alloc(storage);
    FuriString* str = furi_string_alloc();
    uint32_t val;

    if(flipper_format_file_open_existing(ff, PINCONF_PATH) &&
       flipper_format_read_header(ff, str, &val) && furi_string_equal_str(str, PINCONF_TYPE) &&
       val == PINCONF_VERSION && flipper_format_read_string(ff, "Mode", str)) {
        int mode = -1;
        for(int i = 0; i < PINOUT_COUNT; i++) {
            if(furi_string_equal_str(str, default_modes[i])) mode = i;
        }
        if(mode >= 0) {
            gblink_pin_set_default(gblink, mode);
        } else {
            for(size_t i = 0; i < COUNT_OF(custom_pins); i++) {
                if(!flipper_format_read_uint32(ff, custom_pins[i].key, &val, 1) ||
                   val >= gpio_pins_count)
                    break;
                gblink_pin_set(gblink, custom_pins[i].pin, val);
            }
        }
    }
    furi_string_free(str);
    flipper_format_free(ff);
}

void pkb_pinconf_save(Storage* storage, void* gblink) {
    FlipperFormat* ff = flipper_format_file_alloc(storage);
    int mode = gblink_pin_get_default(gblink);

    if(flipper_format_file_open_always(ff, PINCONF_PATH) &&
       flipper_format_write_header_cstr(ff, PINCONF_TYPE, PINCONF_VERSION) &&
       flipper_format_write_string_cstr(ff, "Mode", mode >= 0 ? default_modes[mode] : "Custom") &&
       mode < 0) {
        for(size_t i = 0; i < COUNT_OF(custom_pins); i++) {
            uint32_t val = gblink_pin_get(gblink, custom_pins[i].pin);
            if(!flipper_format_write_uint32(ff, custom_pins[i].key, &val, 1)) break;
        }
    }
    flipper_format_free(ff);
}
