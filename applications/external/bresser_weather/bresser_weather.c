/*
 * Bresser 868.3 MHz weather station scanner for Flipper Zero.
 *
 * Receives the FSK-PCM transmissions of Bresser 5-in-1 and 6-in-1 weather
 * sensors with the internal CC1101 and displays the decoded values.
 */
#include <furi.h>
#include <furi_hal.h>
#include <gui/gui.h>
#include <gui/view.h>
#include <gui/view_dispatcher.h>
#include <notification/notification.h>
#include <notification/notification_messages.h>

/* Must come from the SDK: the CC1101 register file is not laid out in
 * ascending MDMCFG order, so hand-written addresses are easy to get wrong. */
#include <cc1101_regs.h>
#include "bresser_protocol.h"

#define TAG "BresserWeather"

#define SENSOR_MAX        8
#define LIST_ROWS         4
#define PENDING_FRAME_MAX 8
#define STALE_MS          (10 * 60 * 1000)
#define REFRESH_MS        500
#define RX_POLL_MS        20 /* a packet takes 28 ms, the FIFO holds two */

#define BRESSER_FREQUENCY 868300000u

typedef enum {
    ViewIdMain,
    ViewIdDetail,
} ViewId;

typedef enum {
    ListReadingStatus = 0,
    ListReadingTempHum,
    ListReadingWind,
    ListReadingWindDir,
    ListReadingRain,
    ListReadingUv,
    ListReadingCount,
} ListReading;

typedef struct {
    bool used;
    BresserProtocol protocol;
    uint32_t id;
    uint8_t sensor_type;
    uint8_t channel;
    bool battery_ok;
    bool startup;
    uint8_t fields;

    float temp_c;
    uint8_t humidity;
    float wind_avg_ms;
    float wind_gust_ms;
    float wind_dir_deg;
    float rain_mm;
    float uv;
    uint8_t soil_moisture_pct;

    float rssi;
    uint32_t last_seen;
    uint32_t frames;
} Sensor;

typedef struct {
    BresserReading reading;
    float rssi;
    bool is_new;
} PendingFrame;

typedef struct {
    Gui* gui;
    ViewDispatcher* dispatcher;
    View* view_main;
    View* view_detail;
    NotificationApp* notifications;

    FuriMutex* mutex;
    FuriTimer* timer;

    volatile int32_t last_rssi_dbm;
    volatile bool blink_on;
    volatile uint8_t animation_step;

    FuriThread* rx_thread;
    volatile bool rx_running;
    bool radio_ok;

    Sensor sensors[SENSOR_MAX];
    uint8_t sensor_count;
    uint8_t selected;
    uint8_t list_reading;
    uint32_t frames_total;

    PendingFrame pending_frames[PENDING_FRAME_MAX];
    uint8_t pending_head;
    uint8_t pending_tail;
    uint8_t pending_count;
} App;

#define EVENT_FRAME 1

/*
 * CC1101 register set for 868.3 MHz, 2-FSK, 8.21 kBaud, 57 kHz deviation,
 * 270 kHz RX bandwidth.  Packet mode with 16/16-bit sync word AA 2D and a
 * fixed packet length of 27 bytes (0xD4 + 26 payload bytes).
 *
 * Register/value pairs, terminated by 0x00, followed by the 8-byte PATABLE.
 * The values are the proven Flipper Sub-GHz 2-FSK settings; the addresses
 * MUST be taken from cc1101_regs.h because on this chip the modem block runs
 * MDMCFG4 -> MDMCFG0 (descending) and FOCCFG/AGCCTRL sit at 0x19..0x1D.
 */
static const uint8_t bresser_radio_preset[] = {
    CC1101_IOCFG0,
    0x06, // GDO0: assert on sync word, deassert at packet end
    CC1101_FIFOTHR,
    0x47, // RX FIFO threshold 32 bytes
    CC1101_SYNC1,
    0xAA, // sync word high byte
    CC1101_SYNC0,
    0x2D, // sync word low byte
    CC1101_PKTLEN,
    0x1B, // 27 bytes = 0xD4 + 26 byte payload (fixed length)
    CC1101_PKTCTRL1,
    0x04, // append RSSI + LQI status bytes to the RX FIFO
    CC1101_PKTCTRL0,
    0x00, // fixed length, FIFO mode, no CRC, no whitening
    CC1101_FSCTRL1,
    0x06, // IF = 26 MHz / 2^10 * 6 = 152.3 kHz
    CC1101_MDMCFG4,
    0x68, // DRATE_E = 8; RX filter BW 270 kHz (CHANBW_E=1,M=2)
    CC1101_MDMCFG3,
    0x4B, // DRATE_M = 75 -> 8.21 kBaud
    CC1101_MDMCFG2,
    0x02, // 2-FSK, data filter on, 16/16 bit sync word
    CC1101_MDMCFG1,
    0x22, // 4 byte preamble, CHANSPC_E = 2
    CC1101_MDMCFG0,
    0x00, // channel spacing (CHANNR = 0, unused)
    CC1101_DEVIATN,
    0x51, // deviation 57.1 kHz
    CC1101_MCSM1,
    0x0C, // RXOFF_MODE = stay in RX, TXOFF_MODE = IDLE
    CC1101_MCSM0,
    0x18, // autocalibrate on IDLE->RX/TX, PO_TIMEOUT 64
    CC1101_FOCCFG,
    0x16, // frequency offset compensation, limit BW/4
    CC1101_AGCCTRL2,
    0x07, // max LNA/LNA2 gain, MAGN_TARGET 42 dB
    CC1101_AGCCTRL1,
    0x00, // LNA2 gain reduced first, no relative CS offset
    CC1101_AGCCTRL0,
    0x91, // medium hysteresis, 16 sample AGC filter
    CC1101_WORCTRL,
    0xFB, // WOR unused
    CC1101_FREND1,
    0x56, // front end RX current settings
    CC1101_FREND0,
    0x10, // front end TX / PATABLE index
    0x00,
    0x00, // end of register list
    0x00,
    0xC0,
    0x00,
    0x00,
    0x00,
    0x00,
    0x00,
    0x00, // PATABLE (12 dBm entry)
};

/*
 * ViewDispatcher/View passes the view *model* to draw callbacks (input
 * callbacks get view context instead).  The model is therefore a pointer slot
 * holding the App instance; reading the view context in a draw callback would
 * interpret one byte of heap as the whole app state.
 */
static App* app_from_model(void* context) {
    return *(App**)context;
}

static void refresh_view(View* view) {
    with_view_model(view, App * *model, { UNUSED(model); }, true);
}

static const char* sensor_type_short(BresserProtocol protocol, uint8_t type) {
    if(protocol == BresserProtocol5in1) {
        if(type >= 0x39 && type <= 0x3b) return "Rain gauge";
        return "Weather 5in1";
    }
    switch(type) {
    case 0:
    case 1:
        return "Weather station";
    case 2:
        return "Thermo/hygro";
    case 3:
        return "Pool sensor";
    case 4:
        return "Soil sensor";
    case 5:
        return "Leak sensor";
    default:
        return "Unknown sensor";
    }
}

static void format_age(uint32_t ticks, char* out, size_t size) {
    uint32_t age_s = ticks / 1000;
    if(age_s < 60) {
        snprintf(out, size, "%lus", (unsigned long)age_s);
    } else if(age_s < 3600) {
        snprintf(out, size, "%lum", (unsigned long)(age_s / 60));
    } else {
        snprintf(out, size, "%luh", (unsigned long)(age_s / 3600));
    }
}

static void format_temp(const Sensor* sensor, char* out, size_t size) {
    if(sensor->fields & BresserFieldTemp) {
        snprintf(out, size, "%5.1fC", (double)sensor->temp_c);
    } else {
        snprintf(out, size, "%6s", "--.-C");
    }
}

static void format_humidity(const Sensor* sensor, char* out, size_t size) {
    if(sensor->fields & BresserFieldSoilMoisture) {
        snprintf(out, size, "M%2u%%", sensor->soil_moisture_pct);
    } else if(sensor->fields & BresserFieldHumidity) {
        snprintf(out, size, "%3u%%", sensor->humidity);
    } else {
        snprintf(out, size, "%4s", "--%");
    }
}

static const char* wind_dir_cardinal(float deg);

static void format_list_value(const Sensor* sensor, uint8_t mode, char* out, size_t size) {
    switch(mode) {
    case ListReadingWind:
        if(sensor->fields & BresserFieldWind) {
            snprintf(
                out,
                size,
                "%.0f-%.0fkm/h",
                (double)(sensor->wind_avg_ms * 3.6f),
                (double)(sensor->wind_gust_ms * 3.6f));
        } else {
            snprintf(out, size, "--km/h");
        }
        break;
    case ListReadingWindDir:
        if(sensor->fields & BresserFieldWind) {
            snprintf(
                out,
                size,
                "%3s %3.0f",
                wind_dir_cardinal(sensor->wind_dir_deg),
                (double)sensor->wind_dir_deg);
        } else {
            snprintf(out, size, "%3s %3s", "--", "--");
        }
        break;
    case ListReadingRain:
        if(sensor->fields & BresserFieldRain) {
            snprintf(out, size, "%5.1fmm", (double)sensor->rain_mm);
        } else {
            snprintf(out, size, "%5smm", "--");
        }
        break;
    case ListReadingUv:
        if(sensor->fields & BresserFieldUv) {
            snprintf(out, size, "UV %.1f", (double)sensor->uv);
        } else {
            snprintf(out, size, "UV --");
        }
        break;
    case ListReadingStatus: {
        /* A 6-in-1 station may be heard first through a rain frame, which does
         * not carry the battery flag. */
        bool batt_known = sensor->fields & BresserFieldBattery;
        const char* batt = !batt_known ? "--" : sensor->battery_ok ? "OK" : "LO";
        if(sensor->rssi > -99.5f && sensor->rssi < 0.0f) {
            snprintf(out, size, "%s %3.0fdBm", batt, (double)sensor->rssi);
        } else if(sensor->rssi > -200.0f && sensor->rssi <= -99.5f) {
            /* One-character battery flag keeps the spacing at <= -100 dBm. */
            snprintf(out, size, "%c %4.0fdBm", !batt_known ? '-' : batt[0], (double)sensor->rssi);
        } else {
            snprintf(out, size, "%s %3s%s", batt, "--", "dBm");
        }
        break;
    }
    default:
        out[0] = '\0';
        break;
    }
}

static void draw_sensor_row(
    Canvas* canvas,
    const Sensor* sensor,
    uint8_t y,
    bool selected,
    uint8_t reading_mode) {
    char id[10];
    char temp[8];
    char hum[8];
    char value[16];
    char line[32];

    if(sensor->protocol == BresserProtocol6in1) {
        snprintf(id, sizeof(id), "%08lX", (unsigned long)sensor->id);
    } else {
        snprintf(id, sizeof(id), "%02lX", (unsigned long)sensor->id);
    }
    if(reading_mode == ListReadingTempHum) {
        format_temp(sensor, temp, sizeof(temp));
        format_humidity(sensor, hum, sizeof(hum));
        snprintf(
            line,
            sizeof(line),
            "%c %-8s%s%s",
            sensor->protocol == BresserProtocol6in1 ? '6' : '5',
            id,
            temp,
            hum);
    } else {
        format_list_value(sensor, reading_mode, value, sizeof(value));
        int pad = 10 - (int)strlen(value);
        if(pad < 1) pad = 1;
        snprintf(
            line,
            sizeof(line),
            "%c %-8s%*s%s",
            sensor->protocol == BresserProtocol6in1 ? '6' : '5',
            id,
            pad,
            "",
            value);
    }

    if(selected) {
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_rbox(canvas, 0, y - 7, 128, 9, 2);
        canvas_set_color(canvas, ColorWhite);
    }

    /* The selected highlight is one pixel taller below the baseline, so
     * lower its text by one pixel to keep it visually centred. */
    uint8_t text_y = y + (selected ? 1 : 0);
    canvas_draw_str(canvas, 2, text_y, line);

    if((furi_get_tick() - sensor->last_seen) > STALE_MS) {
        canvas_draw_str(canvas, 122, text_y, "!");
    }

    if(selected) {
        canvas_set_color(canvas, ColorBlack);
    }
}

static void draw_main(Canvas* canvas, void* context) {
    App* app = app_from_model(context);
    uint8_t count;
    uint8_t selected;
    uint8_t first = 0;
    uint32_t frames;
    uint8_t list_reading;
    bool radio_ok;
    bool blink_on;
    uint8_t animation_step;
    int32_t last_rssi_dbm;
    Sensor visible[LIST_ROWS] = {0};
    bool visible_valid[LIST_ROWS] = {false};

    furi_mutex_acquire(app->mutex, FuriWaitForever);
    count = app->sensor_count;
    selected = app->selected;
    list_reading = app->list_reading;
    frames = app->frames_total;
    radio_ok = app->radio_ok;
    blink_on = app->blink_on;
    animation_step = app->animation_step;
    last_rssi_dbm = app->last_rssi_dbm;
    if(selected >= LIST_ROWS) first = selected - (LIST_ROWS - 1);
    for(uint8_t row = 0; row < LIST_ROWS; ++row) {
        uint8_t index = first + row;
        if(index >= count) break;
        if(!app->sensors[index].used) continue;
        visible[row] = app->sensors[index];
        visible_valid[row] = true;
    }
    furi_mutex_release(app->mutex);

    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 2, 9, "Bresser 868.3MHz");

    canvas_set_font(canvas, FontSecondary);
    char status[12];
    if(!radio_ok) {
        snprintf(status, sizeof(status), "radio error");
    } else {
        snprintf(status, sizeof(status), "%u found", count);
    }
    canvas_draw_str_aligned(canvas, 126, 9, AlignRight, AlignBottom, status);
    canvas_draw_line(canvas, 0, 11, 127, 11);

    if(count == 0) {
        canvas_set_font(canvas, FontPrimary);
        if(radio_ok) {
            char listening[16];
            snprintf(listening, sizeof(listening), "Listening%.*s", animation_step % 4, "...");
            uint16_t listen_w = canvas_string_width(canvas, "Listening...");
            canvas_draw_str_aligned(
                canvas, 64 - (int32_t)(listen_w / 2), 24, AlignLeft, AlignBottom, listening);
            canvas_set_font(canvas, FontSecondary);
            char rssi_line[32];
            snprintf(rssi_line, sizeof(rssi_line), "868.300 MHz   %ld dBm", (long)last_rssi_dbm);
            canvas_draw_str_aligned(canvas, 64, 35, AlignCenter, AlignBottom, rssi_line);
            canvas_draw_str_aligned(
                canvas, 64, 46, AlignCenter, AlignBottom, "Bresser 5-in-1 / 6-in-1");
        } else {
            canvas_draw_str_aligned(canvas, 64, 36, AlignCenter, AlignBottom, "Radio init failed");
        }
    } else {
        canvas_set_font(canvas, FontKeyboard);
        for(uint8_t row = 0; row < LIST_ROWS; ++row) {
            if(!visible_valid[row]) continue;
            draw_sensor_row(
                canvas, &visible[row], 20 + row * 10, (first + row) == selected, list_reading);
        }
    }

    canvas_set_color(canvas, ColorBlack);
    canvas_draw_line(canvas, 0, 52, 127, 52);
    canvas_set_font(canvas, FontSecondary);
    if(count == 0) {
        canvas_draw_str(canvas, 2, 61, "Waiting for a sensor...");
    } else {
        char footer[32];
        snprintf(footer, sizeof(footer), "%u sensors  %lu frames", count, (unsigned long)frames);
        canvas_draw_str(canvas, 2, 61, footer);
    }

    if(blink_on) {
        canvas_draw_disc(canvas, 124, 58, 2);
    }
}

static int32_t sin_deg_q8(int32_t deg) {
    static const uint8_t qsin[91] = {
        0,   4,   9,   13,  18,  22,  27,  31,  35,  40,  44,  49,  53,  57,  62,  66,
        70,  75,  79,  83,  87,  91,  96,  100, 104, 108, 112, 116, 120, 124, 127, 131,
        135, 139, 143, 146, 150, 153, 157, 160, 164, 167, 171, 174, 177, 180, 183, 186,
        190, 192, 195, 198, 201, 204, 206, 209, 211, 214, 216, 219, 221, 223, 225, 227,
        229, 231, 233, 235, 236, 238, 240, 241, 243, 244, 245, 246, 247, 248, 249, 250,
        251, 252, 253, 253, 254, 254, 254, 255, 255, 255, 255,
    };
    deg %= 360;
    if(deg < 0) deg += 360;
    if(deg <= 90) return qsin[deg];
    if(deg <= 180) return qsin[180 - deg];
    if(deg <= 270) return -(int32_t)qsin[deg - 180];
    return -(int32_t)qsin[360 - deg];
}

static int32_t cos_deg_q8(int32_t deg) {
    return sin_deg_q8(deg + 90);
}

static int32_t round_q8(int32_t val) {
    return (val + (val >= 0 ? 127 : -127)) / 255;
}

/* Tom Thumb 4x6 (CC0 / U8g2) for compact labels. */
static const uint8_t u8g2_font_tom_thumb_4x6_tr[711] =
    "_\0\2\2\2\3\3\4\4\3\6\0\377\5\377\5\0\0\343\1\315\2\252 \5\340\315\0!\6\265\310"
    "\254\0\42\6\213\313$\25#\10\227\310\244\241\206\12$\10\227\310\215\70b\2%\10\227\310d\324F\1"
    "&\10\227\310(\65R\22'\5\251\313\10(\6\266\310\251\62)\10\226\310\304\224\24\0*\6\217\312\244"
    "\16+\7\217\311\245\225\0,\6\212\310)\0-\5\207\312\14.\5\245\310\4/\7\227\310Ve\4\60"
    "\7\227\310-k\1\61\6\226\310\255\6\62\7\227\310\350T\16\63\10\227\310\350\224\27\0\64\10\227\310$"
    "\65b\1\65\10\227\310\214\250\27\0\66\10\227\310\315\221F\0\67\10\227\310\314TF\0\70\10\227\310\214"
    "\64\324\10\71\10\227\310\214\64\342\2:\6\255\311\244\0;\6\222\310e\5<\7\227\310\246\272\0=\6"
    "\217\311\354\1>\7\227\310\344\252\4\77\10\227\310\314\224a\2@\7\227\310UC\13A\10\227\310UC"
    "\251\0B\10\227\310\250\264\322\2C\6\227\310\315ZD\10\227\310\250d-\0E\10\227\310\214\70\342\0"
    "F\10\227\310\214\70b\4G\10\227\310\315\221\222\0H\10\227\310$\65\224\12I\7\227\310\254X\15J"
    "\7\227\310\226\252\2K\10\227\310$\265\222\12L\7\227\310\304\346\0M\10\227\310\244\61\224\12N\10\227"
    "\310\244q\250\0O\7\227\310UV\5P\10\227\310\250\264b\4Q\10\227\310Uj$\1R\10\227\310"
    "\250\64V\1S\7\227\310\355\274\0T\7\227\310\254\330\2U\7\227\310$W\22V\10\227\310$\253L"
    "\0W\10\227\310$\65\206\12X\10\227\310$\325R\1Y\10\227\310$UV\0Z\7\227\310\314T\16"
    "[\7\227\310\214X\16\134\6\217\311\344\2]\7\227\310\314r\4^\5\213\313\65_\5\207\310\14`\6"
    "\212\313\304\0a\7\223\310\310\65\2b\10\227\310D\225\324\2c\6\223\310\315,d\10\227\310\246\245\222"
    "\0e\6\223\310\235\2f\10\227\310\246\264b\2g\10\227\307\35\61%\0h\10\227\310D\225\254\0i"
    "\6\265\310\244\1j\10\233\307f\30U\5k\10\227\310\304\264T\1l\7\227\310\310\326\0m\7\223\310"
    "<R\0n\7\223\310\250d\5o\7\223\310U\252\2p\10\227\307\250\244V\4q\10\227\307-\225d"
    "\0r\6\223\310\315\22s\10\223\310\215\70\22\0t\10\227\310\245\25\243\0u\7\223\310$+\11v\10"
    "\223\310$\65R\2w\7\223\310\244q\4x\7\223\310\244\62\25y\11\227\307$\225dJ\0z\7\223"
    "\310\254\221\6{\7\227\310\251:\12|\6\265\310(\1}\10\227\310\310\234\222\2~\6\213\313\215\4\0"
    "\0\0\4\377\377\0";

static const char* wind_dir_cardinal(float deg) {
    static const char* const dirs[16] = {
        "N",
        "NNE",
        "NE",
        "ENE",
        "E",
        "ESE",
        "SE",
        "SSE",
        "S",
        "SSW",
        "SW",
        "WSW",
        "W",
        "WNW",
        "NW",
        "NNW",
    };
    int32_t d = ((int32_t)(deg + 0.5f)) % 360;
    if(d < 0) d += 360;
    return dirs[((d * 2 + 22) / 45) % 16];
}

static void draw_wind_rose(Canvas* canvas, int32_t cx, int32_t cy, int32_t r, int32_t deg) {
    canvas_draw_circle(canvas, cx, cy, r);

    int32_t s = sin_deg_q8(deg);
    int32_t c = cos_deg_q8(deg);

    int32_t tip_r = r - 3;
    int32_t tail_r = r - 4;
    int32_t tx = cx + round_q8(s * tip_r);
    int32_t ty = cy - round_q8(c * tip_r);
    int32_t bx = cx - round_q8(s * tail_r);
    int32_t by = cy + round_q8(c * tail_r);

    canvas_draw_line(canvas, bx, by, tx, ty);

    for(int32_t side = -1; side <= 1; side += 2) {
        int32_t bdeg = deg + 180 + side * 35;
        int32_t hx = tx + round_q8(sin_deg_q8(bdeg) * 4);
        int32_t hy = ty - round_q8(cos_deg_q8(bdeg) * 4);
        canvas_draw_line(canvas, tx, ty, hx, hy);
    }
}

static void draw_detail(Canvas* canvas, void* context) {
    App* app = app_from_model(context);
    Sensor sensor = {0};
    bool valid = false;

    furi_mutex_acquire(app->mutex, FuriWaitForever);
    if(app->sensor_count > 0 && app->selected < app->sensor_count) {
        sensor = app->sensors[app->selected];
        valid = sensor.used;
    }
    furi_mutex_release(app->mutex);

    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);

    if(!valid) {
        canvas_draw_str_aligned(canvas, 64, 32, AlignCenter, AlignBottom, "No sensor selected");
        return;
    }

    char header[16];
    if(sensor.protocol == BresserProtocol6in1) {
        snprintf(header, sizeof(header), "%08lX", (unsigned long)sensor.id);
    } else {
        snprintf(header, sizeof(header), "ID %02lX", (unsigned long)sensor.id);
    }
    canvas_draw_str(canvas, 2, 10, header);

    char age[12];
    format_age(furi_get_tick() - sensor.last_seen, age, sizeof(age));
    canvas_set_font(canvas, FontSecondary);
    uint16_t age_width = canvas_string_width(canvas, "88s");
    canvas_draw_str_aligned(
        canvas,
        126 - age_width - 4,
        10,
        AlignRight,
        AlignBottom,
        bresser_protocol_name(sensor.protocol));
    canvas_draw_str_aligned(canvas, 126, 10, AlignRight, AlignBottom, age);
    canvas_draw_line(canvas, 0, 13, 127, 13);

    canvas_set_font(canvas, FontKeyboard);

    char temp[8];
    char hum[8];
    format_temp(&sensor, temp, sizeof(temp));
    format_humidity(&sensor, hum, sizeof(hum));
    const char* temp_trim = temp;
    while(*temp_trim == ' ')
        temp_trim++;
    const char* hum_trim = hum;
    while(*hum_trim == ' ')
        hum_trim++;

    static const char* const labels[] = {"Temp:", "Wind:", "Rain:", "Batt:"};
    uint16_t label_w = 0;
    for(size_t i = 0; i < sizeof(labels) / sizeof(labels[0]); ++i) {
        uint16_t w = canvas_string_width(canvas, labels[i]);
        if(w > label_w) label_w = w;
    }
    int32_t val_x = 2 + label_w + 2;

    char line[32];

    /* Temperature / humidity / UV (UV may be absent) */
    canvas_draw_str(canvas, 2, 22, "Temp:");
    if(sensor.fields & BresserFieldUv) {
        snprintf(line, sizeof(line), "%s  %s UV %.1f", temp_trim, hum_trim, (double)sensor.uv);
        if(val_x + (int32_t)canvas_string_width(canvas, line) > 127) {
            snprintf(line, sizeof(line), "%s %s UV%.1f", temp_trim, hum_trim, (double)sensor.uv);
        }
    } else {
        snprintf(line, sizeof(line), "%s  %s", temp_trim, hum_trim);
    }
    canvas_draw_str(canvas, val_x, 22, line);

    /* Wind: left-aligned avg-gust (km/h) + right-side wind rose over degrees */
    canvas_draw_str(canvas, 2, 32, "Wind:");
    if(sensor.fields & BresserFieldWind) {
        char val[24];
        float avg_kmh = sensor.wind_avg_ms * 3.6f;
        float gust_kmh = sensor.wind_gust_ms * 3.6f;
        const int32_t rose_cx = 113;
        const int32_t rose_cy = 26;
        const int32_t rose_r = 9;
        const int32_t rose_left = rose_cx - rose_r;

        snprintf(val, sizeof(val), "%.1f-%.1fkm/h", (double)avg_kmh, (double)gust_kmh);
        if(avg_kmh >= 9.95f || gust_kmh >= 9.95f ||
           val_x + (int32_t)canvas_string_width(canvas, val) + 3 > rose_left) {
            snprintf(val, sizeof(val), "%.0f-%.0fkm/h", (double)avg_kmh, (double)gust_kmh);
        }
        canvas_draw_str(canvas, val_x, 32, val);

        /* Meteorological direction is where the wind comes from; point the
         * arrow where it is blowing to, while the label keeps the source
         * bearing. */
        draw_wind_rose(canvas, rose_cx, rose_cy, rose_r, (int32_t)(sensor.wind_dir_deg + 180.5f));
        snprintf(
            val,
            sizeof(val),
            "%s %.0f",
            wind_dir_cardinal(sensor.wind_dir_deg),
            (double)sensor.wind_dir_deg);
        canvas_set_custom_u8g2_font(canvas, u8g2_font_tom_thumb_4x6_tr);
        canvas_draw_str_aligned(canvas, rose_cx, 42, AlignCenter, AlignBottom, val);
        canvas_set_font(canvas, FontKeyboard);
    } else {
        canvas_draw_str(canvas, val_x, 32, "--");
    }

    /* Rain */
    canvas_draw_str(canvas, 2, 42, "Rain:");
    if(sensor.fields & BresserFieldRain) {
        snprintf(line, sizeof(line), "%.1fmm", (double)sensor.rain_mm);
    } else {
        snprintf(line, sizeof(line), "--");
    }
    canvas_draw_str(canvas, val_x, 42, line);

    /* Battery / RSSI / channel */
    char batt[8];
    bool batt_known = sensor.fields & BresserFieldBattery;
    snprintf(batt, sizeof(batt), "%s", !batt_known ? "--" : sensor.battery_ok ? "OK" : "LOW");
    char channel[6];
    if(sensor.protocol == BresserProtocol6in1) {
        snprintf(channel, sizeof(channel), "ch%u", sensor.channel);
    } else {
        snprintf(channel, sizeof(channel), "ch-");
    }
    canvas_draw_str(canvas, 2, 52, "Batt:");
    if(sensor.rssi > -200.0f && sensor.rssi < 0.0f) {
        snprintf(line, sizeof(line), "%s  %.0fdBm  %s", batt, (double)sensor.rssi, channel);
    } else {
        snprintf(line, sizeof(line), "%s  --dBm  %s", batt, channel);
    }
    canvas_draw_str(canvas, val_x, 52, line);

    /* Type / frame count */
    snprintf(
        line,
        sizeof(line),
        "%s  #%lu",
        sensor_type_short(sensor.protocol, sensor.sensor_type),
        (unsigned long)sensor.frames);
    canvas_draw_str(canvas, 2, 61, line);
}

static uint8_t find_sensor(App* app, BresserProtocol protocol, uint32_t id) {
    for(uint8_t i = 0; i < app->sensor_count; ++i) {
        if(app->sensors[i].used && app->sensors[i].protocol == protocol &&
           app->sensors[i].id == id) {
            return i;
        }
    }
    return SENSOR_MAX;
}

static bool apply_reading(App* app, const BresserReading* reading, float rssi) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);

    uint8_t index = find_sensor(app, reading->protocol, reading->id);
    bool is_new = false;
    if(index == SENSOR_MAX) {
        if(app->sensor_count >= SENSOR_MAX) {
            /* Keep the most recently heard sensors: evict the oldest entry. */
            uint8_t evict = 0;
            for(uint8_t i = 1; i < app->sensor_count; ++i) {
                if(app->sensors[i].last_seen < app->sensors[evict].last_seen) evict = i;
            }
            if(evict + 1 < app->sensor_count) {
                memmove(
                    &app->sensors[evict],
                    &app->sensors[evict + 1],
                    (size_t)(app->sensor_count - evict - 1) * sizeof(Sensor));
            }
            app->sensor_count--;
            memset(&app->sensors[app->sensor_count], 0, sizeof(Sensor));
            if(app->selected > evict) app->selected--;
            if(app->selected >= app->sensor_count) app->selected = app->sensor_count - 1;
        }
        index = app->sensor_count++;
        memset(&app->sensors[index], 0, sizeof(Sensor));
        app->sensors[index].used = true;
        app->sensors[index].protocol = reading->protocol;
        app->sensors[index].id = reading->id;
        is_new = true;
    }

    Sensor* sensor = &app->sensors[index];
    sensor->protocol = reading->protocol;
    sensor->id = reading->id;
    sensor->sensor_type = reading->sensor_type;
    sensor->channel = reading->channel;
    sensor->startup = reading->startup;

    if(reading->fields & BresserFieldBattery) {
        sensor->fields |= BresserFieldBattery;
        sensor->battery_ok = reading->battery_ok;
    }
    if(reading->fields & BresserFieldTemp) {
        sensor->fields |= BresserFieldTemp;
        sensor->temp_c = reading->temp_c;
    }
    if(reading->fields & BresserFieldHumidity) {
        sensor->fields |= BresserFieldHumidity;
        sensor->humidity = reading->humidity;
        sensor->fields &= (uint8_t)~BresserFieldSoilMoisture;
    }
    if(reading->fields & BresserFieldSoilMoisture) {
        sensor->fields |= BresserFieldSoilMoisture;
        sensor->soil_moisture_pct = reading->soil_moisture_pct;
        sensor->fields &= (uint8_t)~BresserFieldHumidity;
    }
    if(reading->fields & BresserFieldWind) {
        sensor->fields |= BresserFieldWind;
        sensor->wind_avg_ms = reading->wind_avg_ms;
        sensor->wind_gust_ms = reading->wind_gust_ms;
        sensor->wind_dir_deg = reading->wind_dir_deg;
    }
    if(reading->fields & BresserFieldRain) {
        sensor->fields |= BresserFieldRain;
        sensor->rain_mm = reading->rain_mm;
    }
    if(reading->fields & BresserFieldUv) {
        sensor->fields |= BresserFieldUv;
        sensor->uv = reading->uv;
    }

    sensor->rssi = rssi;
    sensor->last_seen = furi_get_tick();
    sensor->frames++;
    app->frames_total++;

    furi_mutex_release(app->mutex);
    return is_new;
}

static void handle_packet(App* app, const uint8_t* packet, float rssi) {
    BresserReading reading;
    BresserProtocol protocol = bresser_decode_packet(packet, &reading);
    if(protocol == BresserProtocolNone) {
        return;
    }

    bool is_new = apply_reading(app, &reading, rssi);

    /* Do not log or notify from the Sub-GHz worker thread: its stack is
     * small, and float formatting there can overflow it. */
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    if(app->pending_count >= PENDING_FRAME_MAX) {
        app->pending_head = (uint8_t)((app->pending_head + 1) % PENDING_FRAME_MAX);
        app->pending_count--;
    }
    PendingFrame* pending = &app->pending_frames[app->pending_tail];
    pending->reading = reading;
    pending->rssi = rssi;
    pending->is_new = is_new;
    app->pending_tail = (uint8_t)((app->pending_tail + 1) % PENDING_FRAME_MAX);
    app->pending_count++;
    furi_mutex_release(app->mutex);

    view_dispatcher_send_custom_event(app->dispatcher, EVENT_FRAME);
}

static bool custom_event_callback(void* context, uint32_t event) {
    App* app = context;
    if(event != EVENT_FRAME) return false;

    while(true) {
        PendingFrame pending;
        bool have = false;

        furi_mutex_acquire(app->mutex, FuriWaitForever);
        if(app->pending_count > 0) {
            pending = app->pending_frames[app->pending_head];
            app->pending_head = (uint8_t)((app->pending_head + 1) % PENDING_FRAME_MAX);
            app->pending_count--;
            have = true;
        }
        furi_mutex_release(app->mutex);

        if(!have) break;

        if(pending.is_new) {
            notification_message(app->notifications, &sequence_blink_green_100);
        }

        /* Integer-only log keeps the stack usage predictable. */
        FURI_LOG_I(
            TAG,
            "%s id=%08lX type=%u ch=%u T10=%ld H=%u W10=%ld/%ld dir=%ld rain10=%ld rssi=%ld",
            bresser_protocol_name(pending.reading.protocol),
            (unsigned long)pending.reading.id,
            pending.reading.sensor_type,
            pending.reading.channel,
            (long)(pending.reading.temp_c * 10.0f),
            pending.reading.humidity,
            (long)(pending.reading.wind_avg_ms * 10.0f),
            (long)(pending.reading.wind_gust_ms * 10.0f),
            (long)pending.reading.wind_dir_deg,
            (long)(pending.reading.rain_mm * 10.0f),
            (long)pending.rssi);
    }
    return true;
}

/*
 * The cc1101_ functions expect the caller to have acquired the SPI bus: a read
 * without it crashes, acquiring it twice hangs. Acquire it once for several
 * reads, as that takes longer than a read.
 */
static uint8_t cc1101_read_reg_raw(uint8_t addr, bool status) {
    uint8_t tx[2] = {(uint8_t)(addr | 0x80 | (status ? 0x40 : 0x00)), 0};
    uint8_t rx[2] = {0};
    furi_hal_spi_bus_trx(&furi_hal_spi_bus_handle_subghz, tx, rx, sizeof(tx), 1000);
    return rx[1];
}

/* RXBYTES can be misread while it changes (CC1101 errata): read until two
 * values agree. */
static uint8_t cc1101_rx_bytes(void) {
    uint8_t previous;
    uint8_t value = cc1101_read_reg_raw(CC1101_STATUS_RXBYTES, true);
    do {
        previous = value;
        value = cc1101_read_reg_raw(CC1101_STATUS_RXBYTES, true);
    } while(value != previous);
    return value;
}

static void cc1101_read_rx_fifo(uint8_t* data, uint8_t size) {
    furi_assert(size < 64);
    uint8_t tx[64] = {0};
    uint8_t rx[64] = {0};
    tx[0] = 0xFF; // FIFO, read, burst
    furi_hal_spi_bus_trx(&furi_hal_spi_bus_handle_subghz, tx, rx, (size_t)size + 1, 1000);
    memcpy(data, &rx[1], size);
}

static void log_radio_registers(void) {
    furi_hal_spi_acquire(&furi_hal_spi_bus_handle_subghz);
    uint8_t mdm4 = cc1101_read_reg_raw(CC1101_MDMCFG4, false);
    uint8_t mdm3 = cc1101_read_reg_raw(CC1101_MDMCFG3, false);
    uint8_t d_rate_e = mdm4 & 0x0f;
    uint8_t d_rate_m = mdm3;
    /* DRATE = (256 + DRATE_M) * 2^DRATE_E * f_xosc / 2^28 */
    uint32_t baud =
        (uint32_t)(((uint64_t)(256 + d_rate_m) << d_rate_e) * 26000000ULL / 268435456ULL);

    char msg[160];
    snprintf(
        msg,
        sizeof(msg),
        "regs part=%02X ver=%02X freq=%02X%02X%02X mdm4=%02X mdm3=%02X mdm2=%02X mdm1=%02X mdm0=%02X dev=%02X baud=%lu pkt0=%02X pktlen=%02X sync=%02X%02X marc=%02X",
        cc1101_read_reg_raw(0x30, true),
        cc1101_read_reg_raw(0x31, true),
        cc1101_read_reg_raw(CC1101_FREQ2, false),
        cc1101_read_reg_raw(CC1101_FREQ1, false),
        cc1101_read_reg_raw(CC1101_FREQ0, false),
        mdm4,
        mdm3,
        cc1101_read_reg_raw(CC1101_MDMCFG2, false),
        cc1101_read_reg_raw(CC1101_MDMCFG1, false),
        cc1101_read_reg_raw(CC1101_MDMCFG0, false),
        cc1101_read_reg_raw(CC1101_DEVIATN, false),
        (unsigned long)baud,
        cc1101_read_reg_raw(CC1101_PKTCTRL0, false),
        cc1101_read_reg_raw(CC1101_PKTLEN, false),
        cc1101_read_reg_raw(CC1101_SYNC1, false),
        cc1101_read_reg_raw(CC1101_SYNC0, false),
        cc1101_read_reg_raw(0x35, true));
    furi_hal_spi_release(&furi_hal_spi_bus_handle_subghz);
    FURI_LOG_I(TAG, "%s", msg);
}

/*
 * The packet engine runs with a fixed PKTLEN of 27 bytes (0xD4 + 26 bytes),
 * the length of a Bresser 5-in-1 frame.  A 6-in-1 frame carries only 19 bytes
 * (0xD4 + 18), so the engine pads it with the demodulated background noise
 * that follows every burst.  That completes the packet within milliseconds,
 * long before the next transmission ~12 s later, and measurement on a live
 * 6-in-1 sensor shows every transmission being received (10 frames in 115 s).
 *
 * Do NOT try to accept the short frame early and flush the FIFO: SFRX issued
 * while the packet engine is mid-packet leaves the receiver deaf (verified on
 * hardware - one frame, then nothing).
 *
 * The former "packet[0] == 0x2B, invert everything" branch is gone: the sync
 * word detector is not polarity agnostic, so an inverted frame can never
 * produce a sync match and that code was unreachable.
 */
static int32_t rx_thread_callback(void* context) {
    App* app = context;

    while(app->rx_running) {
        uint8_t packet[29]; /* 27-byte packet, then RSSI and LQI */

        furi_hal_spi_acquire(&furi_hal_spi_bus_handle_subghz);
        uint8_t rx_bytes = cc1101_rx_bytes();
        bool overflow = rx_bytes & 0x80;
        bool received = !overflow && rx_bytes >= sizeof(packet);
        if(received) cc1101_read_rx_fifo(packet, sizeof(packet));
        furi_hal_spi_release(&furi_hal_spi_bus_handle_subghz);

        if(overflow) {
            /* The flush leaves the chip in IDLE. */
            furi_hal_subghz_flush_rx();
            furi_hal_subghz_rx();
        } else if(received && packet[0] == 0xD4) {
            float rssi = (int8_t)packet[27] * 0.5f - 74.0f;
            handle_packet(app, &packet[1], rssi);
        }
        /* Any other packet is noise. Do not flush: in RX that can leave the
         * receiver deaf. */
        furi_delay_ms(RX_POLL_MS);
    }
    return 0;
}

static void refresh_timer_callback(void* context) {
    App* app = context;
    int32_t rssi = (int32_t)furi_hal_subghz_get_rssi();
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    app->last_rssi_dbm = rssi;
    app->blink_on = !app->blink_on;
    app->animation_step = (uint8_t)((app->animation_step + 1) % 4);
    furi_mutex_release(app->mutex);
    refresh_view(app->view_main);
    refresh_view(app->view_detail);
}

static void radio_start(App* app) {
    if(!furi_hal_subghz_is_frequency_valid(BRESSER_FREQUENCY)) {
        FURI_LOG_E(TAG, "Frequency %lu is not valid", (unsigned long)BRESSER_FREQUENCY);
        app->radio_ok = false;
        return;
    }

    furi_hal_subghz_load_custom_preset(bresser_radio_preset);
    furi_hal_subghz_set_frequency_and_path(BRESSER_FREQUENCY);
    furi_hal_subghz_flush_rx();
    furi_hal_subghz_rx();

    app->rx_running = true;
    /* 550 bytes used, measured with known packets. */
    app->rx_thread = furi_thread_alloc_ex("BresserRx", 1536, rx_thread_callback, app);
    furi_thread_start(app->rx_thread);

    log_radio_registers();
    app->radio_ok = true;
    FURI_LOG_I(TAG, "Listening on 868.300 MHz, 2-FSK 8.21 kBaud (packet mode)");
}

static void radio_stop(App* app) {
    if(app->rx_thread) {
        app->rx_running = false;
        furi_thread_join(app->rx_thread);
        furi_thread_free(app->rx_thread);
        app->rx_thread = NULL;
    }
    if(app->radio_ok) {
        furi_hal_subghz_idle();
        furi_hal_subghz_sleep();
    }
}

static void clear_sensors(App* app) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    memset(app->sensors, 0, sizeof(app->sensors));
    app->sensor_count = 0;
    app->selected = 0;
    app->frames_total = 0;
    furi_mutex_release(app->mutex);
}

static void remove_selected_sensor(App* app) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    if(app->sensor_count > 0 && app->selected < app->sensor_count) {
        for(uint8_t i = app->selected; i + 1 < app->sensor_count; ++i) {
            app->sensors[i] = app->sensors[i + 1];
        }
        app->sensor_count--;
        memset(&app->sensors[app->sensor_count], 0, sizeof(Sensor));
        if(app->sensor_count == 0) {
            app->selected = 0;
        } else if(app->selected >= app->sensor_count) {
            app->selected = app->sensor_count - 1;
        }
    }
    furi_mutex_release(app->mutex);
}

static void select_previous(App* app) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    if(app->sensor_count > 0) {
        app->selected = (app->selected + app->sensor_count - 1) % app->sensor_count;
    }
    furi_mutex_release(app->mutex);
}

static void select_next(App* app) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    if(app->sensor_count > 0) {
        app->selected = (app->selected + 1) % app->sensor_count;
    }
    furi_mutex_release(app->mutex);
}

static void cycle_list_reading(App* app, int8_t delta) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    int next = (int)app->list_reading + delta;
    if(next < 0) next += ListReadingCount;
    app->list_reading = (uint8_t)(next % ListReadingCount);
    furi_mutex_release(app->mutex);
}

static bool main_input_callback(InputEvent* event, void* context) {
    App* app = context;

    if(event->key == InputKeyBack) {
        if(event->type == InputTypeShort || event->type == InputTypeLong) {
            view_dispatcher_stop(app->dispatcher);
            return true;
        }
        return false;
    }

    if(event->type == InputTypeShort || event->type == InputTypeRepeat) {
        switch(event->key) {
        case InputKeyUp:
            select_previous(app);
            refresh_view(app->view_main);
            return true;
        case InputKeyDown:
            select_next(app);
            refresh_view(app->view_main);
            return true;
        case InputKeyLeft:
            cycle_list_reading(app, -1);
            refresh_view(app->view_main);
            return true;
        case InputKeyRight:
            cycle_list_reading(app, 1);
            refresh_view(app->view_main);
            return true;
        case InputKeyOk: {
            furi_mutex_acquire(app->mutex, FuriWaitForever);
            bool has_sensors = app->sensor_count > 0;
            furi_mutex_release(app->mutex);
            if(has_sensors) {
                refresh_view(app->view_detail);
                view_dispatcher_switch_to_view(app->dispatcher, ViewIdDetail);
            }
            return true;
        }
        default:
            break;
        }
    } else if(event->type == InputTypeLong && event->key == InputKeyOk) {
        clear_sensors(app);
        refresh_view(app->view_main);
        return true;
    }

    return false;
}

static bool detail_input_callback(InputEvent* event, void* context) {
    App* app = context;

    if(event->key == InputKeyBack) {
        if(event->type == InputTypeShort || event->type == InputTypeLong) {
            refresh_view(app->view_main);
            view_dispatcher_switch_to_view(app->dispatcher, ViewIdMain);
            return true;
        }
        return false;
    }

    if(event->type == InputTypeShort || event->type == InputTypeRepeat) {
        switch(event->key) {
        case InputKeyUp:
        case InputKeyLeft:
            select_previous(app);
            refresh_view(app->view_detail);
            return true;
        case InputKeyDown:
        case InputKeyRight:
            select_next(app);
            refresh_view(app->view_detail);
            return true;
        default:
            break;
        }
    } else if(event->type == InputTypeLong && event->key == InputKeyOk) {
        remove_selected_sensor(app);
        refresh_view(app->view_main);
        view_dispatcher_switch_to_view(app->dispatcher, ViewIdMain);
        return true;
    }

    return false;
}

static View* create_view(App* app, ViewDrawCallback draw, ViewInputCallback input) {
    View* view = view_alloc();
    view_set_context(view, app); /* input callbacks receive this */
    view_allocate_model(view, ViewModelTypeLockFree, sizeof(App*));
    with_view_model(view, App * *model, { *model = app; }, false);
    view_set_draw_callback(view, draw);
    view_set_input_callback(view, input);
    return view;
}

static App* app_alloc(void) {
    App* app = malloc(sizeof(App));
    memset(app, 0, sizeof(App));

    app->mutex = furi_mutex_alloc(FuriMutexTypeNormal);

    app->notifications = furi_record_open(RECORD_NOTIFICATION);
    app->gui = furi_record_open(RECORD_GUI);

    app->view_main = create_view(app, draw_main, main_input_callback);
    app->view_detail = create_view(app, draw_detail, detail_input_callback);

    app->dispatcher = view_dispatcher_alloc();
    view_dispatcher_set_event_callback_context(app->dispatcher, app);
    view_dispatcher_set_custom_event_callback(app->dispatcher, custom_event_callback);
    view_dispatcher_add_view(app->dispatcher, ViewIdMain, app->view_main);
    view_dispatcher_add_view(app->dispatcher, ViewIdDetail, app->view_detail);
    view_dispatcher_attach_to_gui(app->dispatcher, app->gui, ViewDispatcherTypeFullscreen);

    /* Bring the radio up *before* the main view is shown: radio_start() takes
     * tens of milliseconds and nothing repaints until the 500 ms timer tick,
     * so switching first paints "radio error" for about half a second. */
    radio_start(app);

    view_dispatcher_switch_to_view(app->dispatcher, ViewIdMain);

    app->timer = furi_timer_alloc(refresh_timer_callback, FuriTimerTypePeriodic, app);
    furi_timer_start(app->timer, furi_ms_to_ticks(REFRESH_MS));

    return app;
}

static void app_free(App* app) {
    furi_timer_stop(app->timer);
    furi_timer_free(app->timer);

    radio_stop(app);

    view_dispatcher_remove_view(app->dispatcher, ViewIdMain);
    view_dispatcher_remove_view(app->dispatcher, ViewIdDetail);
    view_free(app->view_main);
    view_free(app->view_detail);
    view_dispatcher_free(app->dispatcher);

    furi_record_close(RECORD_GUI);
    furi_record_close(RECORD_NOTIFICATION);
    furi_mutex_free(app->mutex);
    free(app);
}

int32_t bresser_weather_app(void* p) {
    UNUSED(p);
    App* app = app_alloc();

    if(app->radio_ok) {
        FURI_LOG_I(TAG, "Bresser weather scanner started");
    }

    view_dispatcher_run(app->dispatcher);
    app_free(app);
    return 0;
}
