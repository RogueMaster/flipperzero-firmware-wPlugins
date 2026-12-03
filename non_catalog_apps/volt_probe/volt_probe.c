/*
 * volt_probe.c — "Volt Probe" Flipper Zero app (.fap, uFBT).
 *
 * Three tools in one, all built on what the Flipper Zero hardware
 * can actually do — no fake ohms, no fake high-voltage range:
 *
 *  1. VOLTMETER — reads the ADC on a selectable GPIO pin.
 *     Direct range is 0 - 2.048 V only (the ADC reference). Higher
 *     voltages need the external resistor divider described in
 *     the Wiring screen (x6 for 12 V car systems, x11 for 24 V).
 *     NEVER put more than 3.3 V straight on a pin.
 *
 *  2. FUSE TESTER — voltage-presence test, NOT a resistance meter.
 *     The Flipper has no ohms mode. Feed is 3V3 (pin 9) through a
 *     1k series resistor and the fuse under test to the sense pin
 *     (PA7, pin 2), with a 10k pull-down from sense to GND.
 *     Good fuse -> sense near 3.3 V (ADC saturates) -> GOOD.
 *     Blown fuse -> sense pulled to GND (~0 V) -> BLOWN.
 *     In between -> SUSPECT (high resistance / corrosion).
 *     Test with the circuit POWER OFF and the fuse isolated.
 *
 *  3. POWER PROBE — switchable power / signal outputs:
 *       5 V on pin 1 via OTG (furi_hal_power_enable_otg).
 *       3.3 V on pin 9 is ON by default — shown, not toggled,
 *         because that rail also powers the SD card.
 *       Signal pin PB2 (pin 6) driven LOW / HIGH / 1 Hz PULSE,
 *         3.3 V logic, 20 mA max per GPIO pin.
 *     This is a low-current probe: trigger a relay, feed a sensor,
 *     or drive a logic input. It will NOT run a motor, lamp,
 *     injector or starter. Outputs auto-off when the app exits.
 *
 * ADC pin map — verified against the official GPIO pinout and the
 * Momentum JS ADC table (js_gpio.c):
 *   PA7 pin 2  Ch12 | PA6 pin 3 Ch11 | PA4 pin 4 Ch9
 *   PC3 pin 7  Ch4  | PC1 pin 15 Ch2 | PC0 pin 16 Ch1
 *
 * TESTED ON REAL HARDWARE — Dec 1, 2026, by Anthony Lee.
 * Verify with a known source (a AA battery, ~1.5 V direct)
 * before trusting it on a car.
 */
#include <furi.h>
#include <furi_hal_adc.h>
#include <furi_hal_gpio.h>
#include <furi_hal_power.h>
#include <furi_hal_resources.h>
#include <gui/gui.h>
#include <gui/view_dispatcher.h>
#include <gui/modules/submenu.h>
#include <gui/modules/text_box.h>
#include <gui/canvas.h>
#include <notification/notification.h>
#include <notification/notification_messages.h>
#include <string.h>

#include "volt_logic.h"

#define TAG              "VoltProbe"
#define VOLT_TIMER_MS    100
#define VOLT_PULSE_TICKS 5 /* 5 x 100 ms = 500 ms half-period = 1 Hz */

typedef enum {
    VoltViewMenu,
    VoltViewLive,
    VoltViewPower,
    VoltViewInfo,
} VoltView;

typedef enum {
    VoltLiveVoltmeter,
    VoltLiveFuse,
} VoltLiveMode;

typedef enum {
    VoltSignalOff,
    VoltSignalLow,
    VoltSignalHigh,
    VoltSignalPulse,
} VoltSignalMode;

/* ADC-capable GPIO pins, in header-pin order. */
typedef struct {
    const GpioPin* pin;
    const char* name;
    uint8_t header_pin;
    FuriHalAdcChannel channel;
} VoltPin;

static const VoltPin volt_pins[] = {
    {.pin = &gpio_ext_pa7, .name = "PA7", .header_pin = 2, .channel = FuriHalAdcChannel12},
    {.pin = &gpio_ext_pa6, .name = "PA6", .header_pin = 3, .channel = FuriHalAdcChannel11},
    {.pin = &gpio_ext_pa4, .name = "PA4", .header_pin = 4, .channel = FuriHalAdcChannel9},
    {.pin = &gpio_ext_pc3, .name = "PC3", .header_pin = 7, .channel = FuriHalAdcChannel4},
    {.pin = &gpio_ext_pc1, .name = "PC1", .header_pin = 15, .channel = FuriHalAdcChannel2},
    {.pin = &gpio_ext_pc0, .name = "PC0", .header_pin = 16, .channel = FuriHalAdcChannel1},
};
#define VOLT_PIN_COUNT (sizeof(volt_pins) / sizeof(volt_pins[0]))

typedef struct {
    Gui* gui;
    ViewDispatcher* view_dispatcher;
    Submenu* submenu;
    TextBox* text_box;
    View* live_view;
    View* power_view;
    FuriHalAdcHandle* adc_handle;
    NotificationApp* notification;
    bool adc_ok;

    uint8_t pin_idx;
    VoltRange range;
    uint8_t live_mode;
    bool hold;
    VoltMinMax minmax;
    float last_raw_mv;
    float last_volts;
    bool saturated;
    VoltFuseVerdict last_fuse;
    bool live_active;

    bool v5_on;
    bool otg_fault;
    uint8_t signal_mode;
    bool signal_level;
    uint32_t pulse_ticks;
    uint32_t tick_count;
    float battery_v;
} VoltProbeApp;

/* Live view model (locking: written by the timer, drawn by GUI). */
typedef struct {
    VoltProbeApp* app;
    float raw_mv;
    float volts;
    float min_v;
    float max_v;
    bool have_minmax;
    bool hold;
    bool saturated;
    uint8_t fuse_verdict;
    bool v5_on;
    bool otg_fault;
} VoltLiveModel;

/* Power view model. */
typedef struct {
    VoltProbeApp* app;
    uint8_t selected; /* 0 = 5V, 1 = signal, 2 = all off */
    bool v5_on;
    uint8_t signal_mode;
    bool signal_level;
    bool otg_fault;
    float sense_mv;
    float sense_v;
    float battery_v;
} VoltPowerModel;

static const char* volt_signal_label(uint8_t mode) {
    switch(mode) {
    case VoltSignalOff:
        return "OFF";
    case VoltSignalLow:
        return "LOW 0V";
    case VoltSignalHigh:
        return "HIGH 3.3V";
    case VoltSignalPulse:
        return "PULSE 1Hz";
    default:
        return "OFF";
    }
}

/* ------------------------------------------------------------------ */
/* Hardware helpers                                                    */
/* ------------------------------------------------------------------ */

static void volt_pin_to_analog(uint8_t idx) {
    furi_hal_gpio_init(volt_pins[idx].pin, GpioModeAnalog, GpioPullNo, GpioSpeedLow);
}

static void volt_set_pin(VoltProbeApp* app, uint8_t idx) {
    if(idx >= VOLT_PIN_COUNT) idx = 0;
    app->pin_idx = idx;
    if(app->adc_ok) volt_pin_to_analog(idx);
    volt_minmax_reset(&app->minmax);
    app->hold = false;
}

static void volt_set_5v(VoltProbeApp* app, bool on) {
    if(on) {
        if(furi_hal_power_enable_otg()) {
            app->v5_on = true;
            app->otg_fault = false;
        } else {
            app->v5_on = false;
            app->otg_fault = true;
        }
    } else {
        furi_hal_power_disable_otg();
        app->v5_on = false;
    }
}

static void volt_set_signal(VoltProbeApp* app, uint8_t mode) {
    app->signal_mode = mode;
    app->signal_level = false;
    app->pulse_ticks = 0;
    if(mode == VoltSignalOff) {
        furi_hal_gpio_init(&gpio_ext_pb2, GpioModeAnalog, GpioPullNo, GpioSpeedLow);
    } else {
        furi_hal_gpio_init(&gpio_ext_pb2, GpioModeOutputPushPull, GpioPullNo, GpioSpeedLow);
        furi_hal_gpio_write(&gpio_ext_pb2, mode == VoltSignalHigh);
        app->signal_level = (mode == VoltSignalHigh);
    }
}

static void volt_all_outputs_off(VoltProbeApp* app) {
    volt_set_5v(app, false);
    volt_set_signal(app, VoltSignalOff);
}

/* ------------------------------------------------------------------ */
/* Sampling timer (100 ms): ADC read, fuse verdict, pulse, OTG fault  */
/* ------------------------------------------------------------------ */

static void volt_tick_callback(void* context) {
    VoltProbeApp* app = context;
    app->tick_count++;

    /* Pulse output: toggle every 500 ms while in PULSE mode. */
    if(app->signal_mode == VoltSignalPulse) {
        if(++app->pulse_ticks >= VOLT_PULSE_TICKS) {
            app->pulse_ticks = 0;
            app->signal_level = !app->signal_level;
            furi_hal_gpio_write(&gpio_ext_pb2, app->signal_level);
        }
    }

    /* OTG fault: check ~every 500 ms while 5 V is on. */
    if(app->v5_on && (app->tick_count % 5) == 0) {
        if(furi_hal_power_check_otg_fault()) {
            furi_hal_power_check_otg_status(); /* disables OTG on fault */
            app->v5_on = false;
            app->otg_fault = true;
        }
    }

    /* Battery voltage, ~once a second (cheap enough to skip often). */
    if((app->tick_count % 10) == 0) {
        app->battery_v = furi_hal_power_get_battery_voltage(FuriHalPowerICFuelGauge);
    }

    if(!app->adc_ok || app->adc_handle == NULL) return;

    uint16_t raw = furi_hal_adc_read(app->adc_handle, volt_pins[app->pin_idx].channel);
    float raw_mv = furi_hal_adc_convert_to_voltage(app->adc_handle, raw);
    if(raw_mv < 0.0f) raw_mv = 0.0f;
    app->last_raw_mv = raw_mv;
    app->saturated = (raw >= 4090);
    float volts = volt_scale_mv_to_v(raw_mv, app->range);
    if(!app->hold) {
        app->last_volts = volts;
        if(app->live_mode == VoltLiveVoltmeter) {
            volt_minmax_update(&app->minmax, volts);
        }
    }

    /* Fuse verdict + transition beep (live fuse view only). */
    VoltFuseVerdict verdict = volt_fuse_verdict(raw_mv);
    if(app->live_active && app->live_mode == VoltLiveFuse && !app->hold) {
        if(verdict == VoltFuseGood && app->last_fuse != VoltFuseGood) {
            notification_message(app->notification, &sequence_success);
        } else if(verdict == VoltFuseBlown && app->last_fuse != VoltFuseBlown) {
            notification_message(app->notification, &sequence_error);
        }
    }
    app->last_fuse = verdict;

    with_view_model(
        app->live_view,
        VoltLiveModel * model,
        {
            model->raw_mv = app->last_raw_mv;
            model->volts = app->last_volts;
            model->min_v = app->minmax.min_v;
            model->max_v = app->minmax.max_v;
            model->have_minmax = app->minmax.have;
            model->hold = app->hold;
            model->saturated = app->saturated;
            model->fuse_verdict = (uint8_t)verdict;
            model->v5_on = app->v5_on;
            model->otg_fault = app->otg_fault;
        },
        true);

    with_view_model(
        app->power_view,
        VoltPowerModel * model,
        {
            model->v5_on = app->v5_on;
            model->signal_mode = app->signal_mode;
            model->signal_level = app->signal_level;
            model->otg_fault = app->otg_fault;
            model->sense_mv = app->last_raw_mv;
            model->sense_v = app->last_volts;
            model->battery_v = app->battery_v;
        },
        true);
}

/* Format a voltage with 2 decimals without %f: the firmware build
 * treats float->double promotion in variadic calls as an error, so
 * snprintf("%.2f") is not allowed here. */
static void volt_fmt_2dp(char* dst, size_t size, float v) {
    if(v < 0.0f) v = 0.0f;
    int whole = (int)v;
    int frac = (int)((v - (float)whole) * 100.0f + 0.5f);
    if(frac >= 100) {
        whole++;
        frac -= 100;
    }
    snprintf(dst, size, "%d.%02d", whole, frac);
}

/* ------------------------------------------------------------------ */
/* Live view (voltmeter + fuse tester)                                 */
/* ------------------------------------------------------------------ */

static void volt_live_draw(Canvas* canvas, void* context) {
    VoltLiveModel* model = context;
    VoltProbeApp* app = model->app;
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);

    const VoltPin* pin = &volt_pins[app->pin_idx];
    char buf[48];

    if(app->live_mode == VoltLiveVoltmeter) {
        /* Header: mode, pin, range, hold / 5V flags. */
        canvas_set_font(canvas, FontSecondary);
        snprintf(
            buf,
            sizeof(buf),
            "VOLT %s pin%d %s",
            pin->name,
            pin->header_pin,
            volt_range_label(app->range));
        canvas_draw_str(canvas, 2, 10, buf);
        if(model->hold) canvas_draw_str(canvas, 100, 10, "HOLD");
        if(model->v5_on) canvas_draw_str(canvas, 2, 20, "5V ON");

        /* Big voltage. */
        canvas_set_font(canvas, FontPrimary);
        {
            char vbuf[16];
            volt_fmt_2dp(
                vbuf,
                sizeof(vbuf),
                model->saturated ? volt_range_full_scale_v(app->range) : model->volts);
            if(model->saturated) {
                snprintf(buf, sizeof(buf), ">%s V", vbuf);
            } else {
                snprintf(buf, sizeof(buf), "%s V", vbuf);
            }
        }
        canvas_draw_str(canvas, 2, 34, buf);

        /* Raw + min/max. */
        canvas_set_font(canvas, FontSecondary);
        snprintf(buf, sizeof(buf), "Pin: %d mV (max 2048)", (int)model->raw_mv);
        canvas_draw_str(canvas, 2, 44, buf);
        if(model->have_minmax) {
            char minbuf[16], maxbuf[16];
            volt_fmt_2dp(minbuf, sizeof(minbuf), model->min_v);
            volt_fmt_2dp(maxbuf, sizeof(maxbuf), model->max_v);
            snprintf(buf, sizeof(buf), "Min %s  Max %s", minbuf, maxbuf);
        } else {
            snprintf(buf, sizeof(buf), "Min --  Max --");
        }
        canvas_draw_str(canvas, 2, 53, buf);

        /* Bar graph, scaled to the range full-scale. */
        float fs = volt_range_full_scale_v(app->range);
        float frac = (fs > 0.0f) ? (model->volts / fs) : 0.0f;
        if(frac > 1.0f) frac = 1.0f;
        if(frac < 0.0f) frac = 0.0f;
        canvas_draw_frame(canvas, 2, 55, 124, 6);
        uint8_t fill = (uint8_t)(frac * 122.0f);
        if(fill > 0) canvas_draw_box(canvas, 3, 56, fill, 4);
    } else {
        /* Fuse tester: big verdict. */
        canvas_set_font(canvas, FontSecondary);
        snprintf(buf, sizeof(buf), "FUSE %s pin%d", pin->name, pin->header_pin);
        canvas_draw_str(canvas, 2, 10, buf);
        if(model->hold) canvas_draw_str(canvas, 100, 10, "HOLD");

        canvas_set_font(canvas, FontPrimary);
        const char* label = volt_fuse_label((VoltFuseVerdict)model->fuse_verdict);
        canvas_draw_str(canvas, 2, 30, label);
        if(model->fuse_verdict == VoltFuseGood) {
            canvas_draw_str(canvas, 70, 30, "OK");
        }

        canvas_set_font(canvas, FontSecondary);
        snprintf(buf, sizeof(buf), "Sense: %d mV", (int)model->raw_mv);
        canvas_draw_str(canvas, 2, 42, buf);
        if(model->fuse_verdict == VoltFuseGood) {
            canvas_draw_str(canvas, 2, 52, "Voltage present - good");
        } else if(model->fuse_verdict == VoltFuseBlown) {
            canvas_draw_str(canvas, 2, 52, "No voltage - blown/open");
        } else {
            canvas_draw_str(canvas, 2, 52, "Partial - check fuse");
        }
        snprintf(buf, sizeof(buf), "3V3-1k-fuse-%s 10k-GND", pin->name);
        canvas_draw_str(canvas, 2, 62, buf);
    }
    (void)model;
}

static bool volt_live_input(InputEvent* event, void* context) {
    VoltProbeApp* app = context;
    bool press = (event->type == InputTypeShort || event->type == InputTypeRepeat);
    if(!press) return false;

    if(event->key == InputKeyUp) {
        uint8_t next = (uint8_t)((app->pin_idx + 1) % VOLT_PIN_COUNT);
        volt_set_pin(app, next);
        return true;
    }
    if(event->key == InputKeyDown) {
        uint8_t next = (uint8_t)((app->pin_idx + VOLT_PIN_COUNT - 1) % VOLT_PIN_COUNT);
        volt_set_pin(app, next);
        return true;
    }
    if(event->key == InputKeyLeft || event->key == InputKeyRight) {
        if(app->live_mode != VoltLiveVoltmeter) return true;
        if(event->key == InputKeyRight) {
            app->range = (VoltRange)((app->range + 1) % VoltRangeCount);
        } else {
            app->range = (VoltRange)((app->range + VoltRangeCount - 1) % VoltRangeCount);
        }
        volt_minmax_reset(&app->minmax);
        app->hold = false;
        return true;
    }
    if(event->type == InputTypeShort && event->key == InputKeyOk) {
        app->hold = !app->hold;
        return true;
    }
    return false;
}

static void volt_live_enter(void* context) {
    VoltProbeApp* app = context;
    app->live_active = true;
    if(app->live_mode == VoltLiveFuse) {
        /* Fuse test is always direct range — the verdict is on
         * the raw sense voltage, not a divided one. */
        app->range = VoltRangeDirect;
    }
    volt_minmax_reset(&app->minmax);
    app->hold = false;
}

static void volt_live_exit(void* context) {
    VoltProbeApp* app = context;
    app->live_active = false;
}

static uint32_t volt_live_previous(void* context) {
    (void)context;
    return VoltViewMenu;
}

/* ------------------------------------------------------------------ */
/* Power probe view                                                    */
/* ------------------------------------------------------------------ */

static void volt_power_draw(Canvas* canvas, void* context) {
    VoltPowerModel* model = context;
    const VoltPin* pin = &volt_pins[model->app->pin_idx];
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 2, 10, "Power Probe");

    canvas_set_font(canvas, FontSecondary);
    char buf[48];
    const char* rows[3];
    char row0[32], row1[40], row2[24];
    snprintf(row0, sizeof(row0), "5V (pin 1): %s", model->v5_on ? "ON" : "OFF");
    snprintf(row1, sizeof(row1), "PB2 (pin 6): %s", volt_signal_label(model->signal_mode));
    snprintf(row2, sizeof(row2), "All outputs OFF");
    rows[0] = row0;
    rows[1] = row1;
    rows[2] = row2;

    for(uint8_t i = 0; i < 3; i++) {
        uint8_t y = 13 + i * 10;
        if(i == model->selected) {
            canvas_draw_box(canvas, 0, y, 128, 10);
            canvas_set_color(canvas, ColorWhite);
            canvas_draw_str(canvas, 2, y + 8, rows[i]);
            canvas_set_color(canvas, ColorBlack);
        } else {
            canvas_draw_str(canvas, 2, y + 8, rows[i]);
        }
    }

    {
        char vbuf[16];
        volt_fmt_2dp(vbuf, sizeof(vbuf), model->sense_v);
        snprintf(buf, sizeof(buf), "Sense %s: %s V", pin->name, vbuf);
    }
    canvas_draw_str(canvas, 2, 53, buf);
    if(model->otg_fault) {
        canvas_draw_str(canvas, 2, 63, "OTG FAULT - 5V shut off");
    } else {
        char bbuf[16];
        volt_fmt_2dp(bbuf, sizeof(bbuf), model->battery_v);
        snprintf(buf, sizeof(buf), "3.3V p9: ON  Bat %sV", bbuf);
        canvas_draw_str(canvas, 2, 63, buf);
    }
}

static bool volt_power_input(InputEvent* event, void* context) {
    VoltProbeApp* app = context;
    if(event->type == InputTypeShort || event->type == InputTypeRepeat) {
        if(event->key == InputKeyUp || event->key == InputKeyDown) {
            with_view_model(
                app->power_view,
                VoltPowerModel * model,
                {
                    if(event->key == InputKeyUp) {
                        model->selected = (uint8_t)((model->selected + 2) % 3);
                    } else {
                        model->selected = (uint8_t)((model->selected + 1) % 3);
                    }
                },
                true);
            return true;
        }
    }
    if(event->type == InputTypeShort && event->key == InputKeyOk) {
        VoltPowerModel* model = view_get_model(app->power_view);
        uint8_t selected = model->selected;
        view_commit_model(app->power_view, false);
        if(selected == 0) {
            volt_set_5v(app, !app->v5_on);
        } else if(selected == 1) {
            volt_set_signal(app, (uint8_t)((app->signal_mode + 1) % 4));
        } else {
            volt_all_outputs_off(app);
        }
        with_view_model(
            app->power_view,
            VoltPowerModel * m,
            {
                m->v5_on = app->v5_on;
                m->signal_mode = app->signal_mode;
                m->signal_level = app->signal_level;
                m->otg_fault = app->otg_fault;
            },
            true);
        return true;
    }
    return false;
}

static uint32_t volt_power_previous(void* context) {
    (void)context;
    return VoltViewMenu;
}

/* ------------------------------------------------------------------ */
/* Info / wiring / about text                                          */
/* ------------------------------------------------------------------ */

static void volt_show_info(VoltProbeApp* app, const char* text) {
    text_box_reset(app->text_box);
    text_box_set_text(app->text_box, text);
    text_box_set_focus(app->text_box, TextBoxFocusStart);
    view_dispatcher_switch_to_view(app->view_dispatcher, VoltViewInfo);
}

static uint32_t volt_info_previous(void* context) {
    (void)context;
    return VoltViewMenu;
}

static const char* volt_wiring_text = "Wiring & Safety\n"
                                      "\n"
                                      "VOLTMETER\n"
                                      "Black lead: GND pin\n"
                                      "8, 11 or 18.\n"
                                      "Red lead: sense pin\n"
                                      "(default PA7, pin 2).\n"
                                      "Up/Down changes pin.\n"
                                      "Left/Right changes\n"
                                      "range. OK holds.\n"
                                      "\n"
                                      "DIRECT x1: 0-2.05 V\n"
                                      "only. NEVER put more\n"
                                      "than 3.3 V straight\n"
                                      "on a pin - it will\n"
                                      "damage the Flipper.\n"
                                      "\n"
                                      "12 V CAR x6: 10k from\n"
                                      "source to tap, 2k tap\n"
                                      "to GND, tap to PA7.\n"
                                      "Max about 12.3 V.\n"
                                      "\n"
                                      "24 V x11: 10k + 1k\n"
                                      "divider, same wiring.\n"
                                      "Max about 22.5 V.\n"
                                      "\n"
                                      "Check the divider on\n"
                                      "a known source first\n"
                                      "(AA battery = 1.5 V\n"
                                      "direct, x1).\n"
                                      "\n"
                                      "FUSE TESTER\n"
                                      "Circuit POWER OFF,\n"
                                      "fuse isolated.\n"
                                      "3V3 pin 9 -> 1k\n"
                                      "resistor -> fuse ->\n"
                                      "PA7 pin 2.\n"
                                      "PA7 -> 10k resistor\n"
                                      "-> GND.\n"
                                      "GOOD: voltage present\n"
                                      "BLOWN: 0 V\n"
                                      "SUSPECT: in between,\n"
                                      "corroded / high\n"
                                      "resistance. This is\n"
                                      "NOT an ohms meter -\n"
                                      "it cannot read\n"
                                      "resistance, only\n"
                                      "whether voltage gets\n"
                                      "through the fuse.\n"
                                      "\n"
                                      "POWER PROBE\n"
                                      "5V pin 1: toggle in\n"
                                      "Power Probe. 1.2 A\n"
                                      "max on USB, less on\n"
                                      "battery. App shuts\n"
                                      "it off on a fault.\n"
                                      "3.3V pin 9: always\n"
                                      "on, low current.\n"
                                      "Signal PB2 pin 6:\n"
                                      "3.3 V logic, 20 mA\n"
                                      "max. Use it to\n"
                                      "trigger a relay, feed\n"
                                      "a sensor, or drive a\n"
                                      "logic input - NOT a\n"
                                      "motor, lamp, injector\n"
                                      "or starter. Fuse your\n"
                                      "probe lead. Outputs\n"
                                      "turn off when the app\n"
                                      "exits.\n"
                                      "\n"
                                      "NEVER probe airbag\n"
                                      "wiring, and never\n"
                                      "backfeed an ECU power\n"
                                      "pin with 5 V.\n";

static const char* volt_about_text = "Volt Probe v1.0\n"
                                     "\n"
                                     "Voltmeter + fuse\n"
                                     "tester + power probe\n"
                                     "for the Flipper Zero.\n"
                                     "\n"
                                     "Voltmeter: ADC on\n"
                                     "PA7/PA6/PA4/PC3/PC1/\n"
                                     "PC0, 0-2.048 V direct,\n"
                                     "x6 / x11 with an\n"
                                     "external divider.\n"
                                     "\n"
                                     "Fuse tester: 3V3 feed\n"
                                     "through the fuse to\n"
                                     "the sense pin. Good /\n"
                                     "Blown / Suspect. Not\n"
                                     "an ohms meter.\n"
                                     "\n"
                                     "Power probe: 5 V out,\n"
                                     "3.3 V out, PB2 signal\n"
                                     "LOW / HIGH / 1 Hz\n"
                                     "pulse. 20 mA max per\n"
                                     "GPIO pin.\n"
                                     "\n"
                                     "TESTED on real\n"
                                     "hardware Dec 1, 2026.\n"
                                     "Check it on a known\n"
                                     "1.5 V battery before\n"
                                     "trusting it on a car.\n";

/* ------------------------------------------------------------------ */
/* Menu + dispatcher                                                   */
/* ------------------------------------------------------------------ */

static void volt_submenu_callback(void* context, uint32_t index) {
    VoltProbeApp* app = context;
    if(index == 0) {
        app->live_mode = VoltLiveVoltmeter;
        view_dispatcher_switch_to_view(app->view_dispatcher, VoltViewLive);
    } else if(index == 1) {
        app->live_mode = VoltLiveFuse;
        view_dispatcher_switch_to_view(app->view_dispatcher, VoltViewLive);
    } else if(index == 2) {
        view_dispatcher_switch_to_view(app->view_dispatcher, VoltViewPower);
    } else if(index == 3) {
        volt_show_info(app, volt_wiring_text);
    } else if(index == 4) {
        volt_show_info(app, volt_about_text);
    }
}

static bool volt_navigation_callback(void* context) {
    (void)context;
    return false; /* Back from the menu exits the app. */
}

/* ------------------------------------------------------------------ */
/* Alloc / free / entry point                                          */
/* ------------------------------------------------------------------ */

static VoltProbeApp* volt_probe_app_alloc(void) {
    VoltProbeApp* app = malloc(sizeof(VoltProbeApp));
    memset(app, 0, sizeof(VoltProbeApp));
    app->pin_idx = 0;
    app->range = VoltRangeDirect;
    app->live_mode = VoltLiveVoltmeter;
    app->last_fuse = VoltFuseBlown;
    app->battery_v = 0.0f;
    volt_minmax_reset(&app->minmax);

    app->gui = furi_record_open(RECORD_GUI);
    app->notification = furi_record_open(RECORD_NOTIFICATION);
    app->view_dispatcher = view_dispatcher_alloc();
    view_dispatcher_set_event_callback_context(app->view_dispatcher, app);
    view_dispatcher_set_navigation_event_callback(app->view_dispatcher, volt_navigation_callback);
    view_dispatcher_set_tick_event_callback(
        app->view_dispatcher, volt_tick_callback, furi_ms_to_ticks(VOLT_TIMER_MS));
    view_dispatcher_attach_to_gui(app->view_dispatcher, app->gui, ViewDispatcherTypeFullscreen);

    app->submenu = submenu_alloc();
    submenu_add_item(app->submenu, "Voltmeter", 0, volt_submenu_callback, app);
    submenu_add_item(app->submenu, "Fuse Tester", 1, volt_submenu_callback, app);
    submenu_add_item(app->submenu, "Power Probe", 2, volt_submenu_callback, app);
    submenu_add_item(app->submenu, "Wiring & Safety", 3, volt_submenu_callback, app);
    submenu_add_item(app->submenu, "About", 4, volt_submenu_callback, app);
    submenu_set_header(app->submenu, "Volt Probe");
    view_dispatcher_add_view(app->view_dispatcher, VoltViewMenu, submenu_get_view(app->submenu));

    /* Live view (voltmeter + fuse). */
    app->live_view = view_alloc();
    view_allocate_model(app->live_view, ViewModelTypeLocking, sizeof(VoltLiveModel));
    with_view_model(app->live_view, VoltLiveModel * model, { model->app = app; }, false);
    view_set_context(app->live_view, app);
    view_set_draw_callback(app->live_view, volt_live_draw);
    view_set_input_callback(app->live_view, volt_live_input);
    view_set_previous_callback(app->live_view, volt_live_previous);
    view_set_enter_callback(app->live_view, volt_live_enter);
    view_set_exit_callback(app->live_view, volt_live_exit);
    view_dispatcher_add_view(app->view_dispatcher, VoltViewLive, app->live_view);

    /* Power probe view. */
    app->power_view = view_alloc();
    view_allocate_model(app->power_view, ViewModelTypeLocking, sizeof(VoltPowerModel));
    with_view_model(
        app->power_view,
        VoltPowerModel * model,
        {
            model->app = app;
            model->selected = 0;
        },
        false);
    view_set_context(app->power_view, app);
    view_set_draw_callback(app->power_view, volt_power_draw);
    view_set_input_callback(app->power_view, volt_power_input);
    view_set_previous_callback(app->power_view, volt_power_previous);
    view_dispatcher_add_view(app->view_dispatcher, VoltViewPower, app->power_view);

    /* Info text box. */
    app->text_box = text_box_alloc();
    text_box_set_font(app->text_box, TextBoxFontText);
    view_set_previous_callback(text_box_get_view(app->text_box), volt_info_previous);
    view_dispatcher_add_view(app->view_dispatcher, VoltViewInfo, text_box_get_view(app->text_box));

    /* ADC: 2.048 V scale, oversample 64 — the parameters the ADC
     * header documents as optimised for 0-2.048 V at ~0.1%. */
    app->adc_handle = furi_hal_adc_acquire();
    if(app->adc_handle != NULL) {
        furi_hal_adc_configure_ex(
            app->adc_handle,
            FuriHalAdcScale2048,
            FuriHalAdcClockSync64,
            FuriHalAdcOversample64,
            FuriHalAdcSamplingtime247_5);
        volt_pin_to_analog(app->pin_idx);
        app->adc_ok = true;
    } else {
        FURI_LOG_W(TAG, "ADC acquire failed - readings will stay at 0");
    }

    /* Signal pin starts Hi-Z; 3.3 V rail is on by default. */
    furi_hal_gpio_init(&gpio_ext_pb2, GpioModeAnalog, GpioPullNo, GpioSpeedLow);
    app->battery_v = furi_hal_power_get_battery_voltage(FuriHalPowerICFuelGauge);

    return app;
}

static void volt_probe_app_free(VoltProbeApp* app) {
    /* Outputs off before anything else. */
    volt_all_outputs_off(app);

    if(app->adc_handle != NULL) {
        volt_pin_to_analog(app->pin_idx);
        furi_hal_adc_release(app->adc_handle);
        app->adc_handle = NULL;
    }

    view_dispatcher_remove_view(app->view_dispatcher, VoltViewMenu);
    view_dispatcher_remove_view(app->view_dispatcher, VoltViewLive);
    view_dispatcher_remove_view(app->view_dispatcher, VoltViewPower);
    view_dispatcher_remove_view(app->view_dispatcher, VoltViewInfo);
    submenu_free(app->submenu);
    view_free(app->live_view);
    view_free(app->power_view);
    text_box_free(app->text_box);
    view_dispatcher_free(app->view_dispatcher);
    furi_record_close(RECORD_NOTIFICATION);
    furi_record_close(RECORD_GUI);
    free(app);
}

int32_t volt_probe_app(void* p) {
    (void)p;
    VoltProbeApp* app = volt_probe_app_alloc();
    view_dispatcher_switch_to_view(app->view_dispatcher, VoltViewMenu);
    view_dispatcher_run(app->view_dispatcher);
    volt_probe_app_free(app);
    return 0;
}
