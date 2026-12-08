#include <furi.h>
#include <furi_hal.h>
#include <string.h>
#include <stdlib.h>
#include <gui/gui.h>
#include <gui/view_dispatcher.h>
#include <gui/view.h>
#include <gui/modules/submenu.h>
#include <gui/modules/widget.h>
#include <input/input.h>
#include <lib/subghz/devices/devices.h>
#include <storage/storage.h>
#include <expansion/expansion.h>

/* Momentum firmware exposes the NRF24 CS pin and the ESP32 UART as settings.
 * On the official firmware aura uses the defaults and probes both CS pins. */
#if __has_include(<momentum/settings.h>)
#include <momentum/settings.h>
#define AURA_MOMENTUM 1
#else
#define AURA_MOMENTUM 0
#endif

#define AURA_VERSION "v0.9"

/* ===== Language: 0 = English, 1 = German. Stored on the SD card. ===== */
static uint8_t aura_lang = 0;
#define L(en, de)      (aura_lang ? (de) : (en))
#define AURA_LANG_FILE APP_DATA_PATH("lang.txt")
static void aura_lang_load(void) {
    Storage* st = furi_record_open(RECORD_STORAGE);
    File* f = storage_file_alloc(st);
    char c = 'e';
    if(storage_file_open(f, AURA_LANG_FILE, FSAM_READ, FSOM_OPEN_EXISTING)) {
        storage_file_read(f, &c, 1);
    }
    storage_file_close(f);
    storage_file_free(f);
    furi_record_close(RECORD_STORAGE);
    aura_lang = (c == 'd') ? 1 : 0;
}
static void aura_lang_save(void) {
    Storage* st = furi_record_open(RECORD_STORAGE);
    File* f = storage_file_alloc(st);
    if(storage_file_open(f, AURA_LANG_FILE, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        storage_file_write(f, aura_lang ? "de" : "en", 2);
    }
    storage_file_close(f);
    storage_file_free(f);
    furi_record_close(RECORD_STORAGE);
}

#define TAG "haito_aura"

/* ===== Sub-GHz ===== */
static const uint32_t haito_aura_freqs[] = {
    433420000,
    433920000,
    434420000,
    434775000,
    868350000,
    868950000,
    869850000,
};
#define FREQ_COUNT (sizeof(haito_aura_freqs) / sizeof(haito_aura_freqs[0]))
#define RSSI_MIN   -110.0f
#define RSSI_MAX   -50.0f

/* ===== NRF24 (2.4 GHz) ueber externen SPI ===== */
#define NRF_CH_COUNT 126
#define NRF_SPI      nrf_spi
#define NRF_CE       (&gpio_ext_pb2)
/* Aktiver SPI-Handle: CSN an Pin 4 (PA4) oder Pin 7 (PC3), siehe nrf_open() */
static const FuriHalSpiBusHandle* nrf_spi = NULL;
/* Second CS pin (pin 7, PC3). Momentum has a ready-made handle for it; on the
 * official firmware aura copies the external handle and swaps the CS pin. */
#if AURA_MOMENTUM
#define NRF_SPI_EXTRA (&furi_hal_spi_bus_handle_external_extra)
#else
static FuriHalSpiBusHandle nrf_spi_pc3;
static bool nrf_spi_pc3_ready = false;
static const FuriHalSpiBusHandle* nrf_spi_extra(void) {
    if(!nrf_spi_pc3_ready) {
        memcpy(&nrf_spi_pc3, &furi_hal_spi_bus_handle_external, sizeof(nrf_spi_pc3));
        nrf_spi_pc3.cs = &gpio_ext_pc3;
        nrf_spi_pc3_ready = true;
    }
    return &nrf_spi_pc3;
}
#define NRF_SPI_EXTRA (nrf_spi_extra())
#endif

/* 5 V an Pin 1 fuer Erweiterungsboards. Nur ausschalten, was aura selbst
 * eingeschaltet hat. Mehrere Versuche, wie in der Marauder-Begleit-App. */
static bool otg_by_app = false;
static void aura_5v_on(void) {
    if(furi_hal_power_is_otg_enabled()) return;
    for(int i = 0; i < 5 && !furi_hal_power_is_otg_enabled(); i++) {
        furi_hal_power_enable_otg();
        furi_delay_ms(10);
    }
    otg_by_app = furi_hal_power_is_otg_enabled();
    furi_delay_ms(50);
}
static void aura_5v_off(void) {
    if(otg_by_app) {
        furi_hal_power_disable_otg();
        otg_by_app = false;
    }
}
#define NRF_REG_CONFIG   0x00
#define NRF_REG_EN_AA    0x01
#define NRF_REG_RF_CH    0x05
#define NRF_REG_RF_SETUP 0x06
#define NRF_REG_RPD      0x09
#define NRF_CMD_W        0x20

typedef enum {
    ViewSubmenu,
    ViewSubghz,
    ViewNrf24,
    ViewPeil,
    ViewWifi,
    ViewAbout,
} HaitoAuraViewId;

typedef enum {
    ItemSubghz,
    ItemNrf24,
    ItemPeil,
    ItemWifi,
    ItemLang,
    ItemAbout,
} HaitoAuraItem;

#define EventToggleLang 100

typedef struct {
    float rssi[FREQ_COUNT];
    float baseline[FREQ_COUNT];
    float peak[FREQ_COUNT]; /* Abweichung ueber Rauschen, mit Decay */
    uint8_t active[FREQ_COUNT]; /* Hervorhebungs-Timer */
    bool init_done;
    bool device_ok;
} SubghzModel;

typedef struct {
    uint8_t activity[NRF_CH_COUNT];
    bool device_ok;
    uint32_t sweeps;
} Nrf24Model;

#define WIFI_MAX      24
#define WIFI_SSID_LEN 32
typedef struct {
    char ssid[WIFI_MAX][WIFI_SSID_LEN + 1];
    int8_t rssi[WIFI_MAX];
    uint8_t count;
    uint8_t scroll; /* erste sichtbare Zeile */
    bool esp_seen;
} WifiModel;
#define WIFI_ROWS 6

typedef struct {
    uint8_t freq_idx;
    float rssi;
    float peak;
    bool sound;
} PeilModel;

typedef struct {
    ViewDispatcher* view_dispatcher;
    Submenu* submenu;
    View* subghz_view;
    View* nrf24_view;
    View* peil_view;
    View* wifi_view;
    FuriHalSerialHandle* wifi_serial;
    Expansion* expansion;
    FuriStreamBuffer* wifi_rx_stream;
    Widget* widget_about;
    FuriThread* worker;
    volatile bool worker_running;
    const SubGhzDevice* device;
} HaitoAura;

static uint32_t cb_exit(void* ctx) {
    UNUSED(ctx);
    return VIEW_NONE;
}
static uint32_t cb_back_submenu(void* ctx) {
    UNUSED(ctx);
    return ViewSubmenu;
}

static int bar_len(float rssi, int maxpx) {
    if(rssi <= RSSI_MIN) return 0;
    float v = (rssi - RSSI_MIN) / (RSSI_MAX - RSSI_MIN);
    if(v < 0) v = 0;
    if(v > 1) v = 1;
    return (int)(v * maxpx);
}

/* ---------- Sub-GHz View ---------- */
#define DELTA_MAX 25.0f
static int delta_len(float delta, int maxpx) {
    if(delta <= 0.0f) return 0;
    float v = delta / DELTA_MAX;
    if(v > 1.0f) v = 1.0f;
    return (int)(v * maxpx);
}

/* Misc-Fixed 4x6, numbers only, from the u8g2 library (public domain font).
 * Used for the frequency labels, so seven rows fit with a gap between them. */
static const uint8_t aura_font_4x6_tn[154] =
    "\22\0\2\2\2\3\2\4\4\3\6\0\377\5\377\5\377\0\0\0\0\0} \4\300f*\7WdR"
    "\265\32+\10W\344bZ\61\1,\6\312\343\24\0-\5Ge\6.\5ed\2/\7Wd\253\62"
    "\2\60\10W\344\252\241*\0\61\7W\344\222\254\6\62\7W\344\232)\15\63\10Wdf\312`\1\64"
    "\10Wd\222\32\261\0\65\10WdF\324`\1\66\7W\344\246j\1\67\10Wdf*#\0\70\7"
    "W\344Vk\1\71\7W\344Zr\1:\6qdb\0\0\0\0\4\377\377\0";

static void subghz_draw(Canvas* canvas, void* model) {
    SubghzModel* m = model;
    canvas_clear(canvas);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 2, 9, "Sub-GHz");
    canvas_set_font(canvas, FontSecondary);
    bool any = false;
    for(size_t i = 0; i < FREQ_COUNT; i++)
        if(m->active[i] > 0) any = true;
    canvas_draw_str_aligned(
        canvas,
        127,
        9,
        AlignRight,
        AlignBottom,
        any ? L("active!", "aktiv!") : L("quiet", "ruhig"));
    canvas_draw_line(canvas, 0, 11, 127, 11);
    if(!m->device_ok) {
        canvas_draw_str(canvas, 2, 34, L("CC1101 not ready", "CC1101 nicht bereit"));
        return;
    }
    const int bx = 28, bw = 96;
    canvas_set_custom_u8g2_font(canvas, aura_font_4x6_tn);
    for(size_t i = 0; i < FREQ_COUNT; i++) {
        uint8_t y = 19 + i * 7;
        bool act = m->active[i] > 0;
        if(act) {
            canvas_draw_box(canvas, 0, y - 6, 128, 7);
            canvas_set_color(canvas, ColorWhite);
        }
        char fbuf[9];
        snprintf(
            fbuf,
            sizeof(fbuf),
            "%lu.%02lu",
            (unsigned long)(haito_aura_freqs[i] / 1000000UL),
            (unsigned long)((haito_aura_freqs[i] % 1000000UL) / 10000UL));
        canvas_draw_str(canvas, 2, y, fbuf);
        float delta = m->rssi[i] - m->baseline[i];
        canvas_draw_frame(canvas, bx, y - 5, bw + 2, 6);
        int len = delta_len(delta, bw);
        if(len > 0) canvas_draw_box(canvas, bx + 1, y - 4, len, 4);
        int pk = delta_len(m->peak[i], bw);
        if(pk > 0) canvas_draw_line(canvas, bx + 1 + pk, y - 5, bx + 1 + pk, y);
        if(act) canvas_set_color(canvas, ColorBlack);
    }
}

static int32_t subghz_worker(void* ctx) {
    HaitoAura* app = ctx;
    const SubGhzDevice* dev = app->device;
    while(app->worker_running) {
        for(size_t i = 0; i < FREQ_COUNT && app->worker_running; i++) {
            uint32_t f = haito_aura_freqs[i];
            if(!subghz_devices_is_frequency_valid(dev, f)) continue;
            subghz_devices_idle(dev);
            subghz_devices_set_frequency(dev, f);
            subghz_devices_set_rx(dev);
            furi_delay_ms(3);
            float rssi = subghz_devices_get_rssi(dev);
            subghz_devices_idle(dev);
            with_view_model(
                app->subghz_view,
                SubghzModel * m,
                {
                    m->rssi[i] = rssi;
                    if(!m->init_done) m->baseline[i] = rssi;
                    float delta = rssi - m->baseline[i];
                    /* Rauschen folgen (schnell runter, sehr langsam hoch), Signale ignorieren */
                    if(rssi < m->baseline[i])
                        m->baseline[i] = m->baseline[i] * 0.8f + rssi * 0.2f;
                    else
                        m->baseline[i] = m->baseline[i] * 0.995f + rssi * 0.005f;
                    if(delta > m->peak[i]) m->peak[i] = delta;
                    if(delta > 8.0f) m->active[i] = 25;
                },
                false);
        }
        with_view_model(
            app->subghz_view,
            SubghzModel * m,
            {
                m->init_done = true;
                for(size_t j = 0; j < FREQ_COUNT; j++) {
                    if(m->peak[j] > 0.5f)
                        m->peak[j] -= 0.5f;
                    else
                        m->peak[j] = 0.0f;
                    if(m->active[j] > 0) m->active[j]--;
                }
            },
            true);
        furi_delay_ms(40);
    }
    return 0;
}

static void subghz_enter(void* ctx) {
    HaitoAura* app = ctx;
    subghz_devices_init();
    app->device = subghz_devices_get_by_name("cc1101_int");
    bool ok = false;
    if(app->device) {
        subghz_devices_begin(app->device);
        subghz_devices_reset(app->device);
        subghz_devices_load_preset(app->device, FuriHalSubGhzPresetOok650Async, NULL);
        subghz_devices_idle(app->device);
        ok = true;
    }
    with_view_model(
        app->subghz_view,
        SubghzModel * m,
        {
            for(size_t i = 0; i < FREQ_COUNT; i++) {
                m->rssi[i] = -110.0f;
                m->baseline[i] = 0.0f;
                m->peak[i] = 0.0f;
                m->active[i] = 0;
            }
            m->init_done = false;
            m->device_ok = ok;
        },
        true);
    if(ok) {
        app->worker_running = true;
        app->worker = furi_thread_alloc_ex("haito_aura_sg", 4096, subghz_worker, app);
        furi_thread_start(app->worker);
    }
}

static void worker_stop(HaitoAura* app) {
    if(app->worker) {
        app->worker_running = false;
        furi_thread_join(app->worker);
        furi_thread_free(app->worker);
        app->worker = NULL;
    }
}

static void subghz_exit(void* ctx) {
    HaitoAura* app = ctx;
    worker_stop(app);
    if(app->device) {
        subghz_devices_idle(app->device);
        subghz_devices_sleep(app->device);
        subghz_devices_end(app->device);
        app->device = NULL;
    }
    subghz_devices_deinit();
}

/* ---------- NRF24 Treiber (minimal, passiv) ---------- */
static void nrf_write_reg(uint8_t reg, uint8_t val) {
    uint8_t tx[2] = {(uint8_t)(NRF_CMD_W | (reg & 0x1F)), val};
    uint8_t rx[2] = {0};
    furi_hal_spi_acquire(NRF_SPI);
    furi_hal_spi_bus_trx(NRF_SPI, tx, rx, 2, 100);
    furi_hal_spi_release(NRF_SPI);
}
static uint8_t nrf_read_reg(uint8_t reg) {
    uint8_t tx[2] = {(uint8_t)(reg & 0x1F), 0xFF};
    uint8_t rx[2] = {0};
    furi_hal_spi_acquire(NRF_SPI);
    furi_hal_spi_bus_trx(NRF_SPI, tx, rx, 2, 100);
    furi_hal_spi_release(NRF_SPI);
    return rx[1];
}
static bool nrf_present(void) {
    nrf_write_reg(NRF_REG_RF_CH, 0x53);
    return nrf_read_reg(NRF_REG_RF_CH) == 0x53;
}
/* Probiert einen SPI-Handle. Der CS-Pin des anderen Steckplatzes wird
 * dabei high gehalten, damit kein zweites Modul am Bus antwortet. */
static bool nrf_try_bus(const FuriHalSpiBusHandle* bus, const GpioPin* other_cs) {
    furi_hal_gpio_init_simple(other_cs, GpioModeOutputPushPull);
    furi_hal_gpio_write(other_cs, true);
    furi_hal_spi_bus_handle_init(bus); /* ohne Init bleibt CSN unbeschaltet */
    nrf_spi = bus;
    furi_delay_ms(2);
    if(nrf_present()) return true;
    furi_hal_spi_bus_handle_deinit(bus);
    furi_hal_gpio_init_simple(other_cs, GpioModeAnalog);
    nrf_spi = NULL;
    return false;
}
static void nrf_deinit(void) {
    if(nrf_spi) {
        nrf_write_reg(NRF_REG_CONFIG, 0x00); /* power down */
        furi_hal_spi_bus_handle_deinit(nrf_spi);
        nrf_spi = NULL;
    }
    furi_hal_gpio_write(NRF_CE, false);
    furi_hal_gpio_init(NRF_CE, GpioModeAnalog, GpioPullNo, GpioSpeedLow);
    furi_hal_gpio_init_simple(&gpio_ext_pa4, GpioModeAnalog);
    furi_hal_gpio_init_simple(&gpio_ext_pc3, GpioModeAnalog);
    aura_5v_off();
}
/* Sucht das NRF24 an beiden ueblichen CSN-Pins, zuerst am Pin aus den
 * Momentum-Einstellungen (GPIO > SPI NRF24). Gibt true zurueck, wenn gefunden. */
static bool nrf_init(void) {
    aura_5v_on();
    furi_hal_gpio_init(NRF_CE, GpioModeOutputPushPull, GpioPullNo, GpioSpeedVeryHigh);
    furi_hal_gpio_write(NRF_CE, false);
    furi_delay_ms(5);

    /* Das NRF24 braucht nach dem Einschalten bis zu 100 ms Power-on-Reset.
     * Ohne USB schaltet aura die 5 V erst hier ein, darum bis ca. 600 ms
     * lang wiederholt suchen statt nur einmal. */
#if AURA_MOMENTUM
    bool extra_first = momentum_settings.spi_nrf24_handle == SpiExtra;
#else
    bool extra_first = false;
#endif
    bool found = false;
    for(int attempt = 0; attempt < 12 && !found; attempt++) {
        if(attempt) furi_delay_ms(50);
        if(extra_first) {
            found = nrf_try_bus(NRF_SPI_EXTRA, &gpio_ext_pa4) ||
                    nrf_try_bus(&furi_hal_spi_bus_handle_external, &gpio_ext_pc3);
        } else {
            found = nrf_try_bus(&furi_hal_spi_bus_handle_external, &gpio_ext_pc3) ||
                    nrf_try_bus(NRF_SPI_EXTRA, &gpio_ext_pa4);
        }
    }
    if(!found) return false;

    nrf_write_reg(NRF_REG_EN_AA, 0x00);
    nrf_write_reg(NRF_REG_RF_SETUP, 0x06); /* 1 Mbps, 0 dBm */
    nrf_write_reg(NRF_REG_CONFIG, 0x73); /* IRQ maskiert, PWR_UP, PRX */
    furi_delay_ms(2);
    return true;
}
static int nrf_scan_channel(uint8_t ch) {
    furi_hal_gpio_write(NRF_CE, false);
    nrf_write_reg(NRF_REG_RF_CH, ch);
    furi_hal_gpio_write(NRF_CE, true);
    furi_delay_us(300);
    furi_hal_gpio_write(NRF_CE, false);
    return nrf_read_reg(NRF_REG_RPD) & 0x01;
}

/* ---------- NRF24 View ---------- */
static void nrf24_draw(Canvas* canvas, void* model) {
    Nrf24Model* m = model;
    canvas_clear(canvas);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 2, 9, "2.4 GHz");
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 127, 9, AlignRight, AlignBottom, "NRF24");
    canvas_draw_line(canvas, 0, 11, 127, 11);
    if(!m->device_ok) {
        canvas_draw_str(canvas, 2, 26, L("NRF24 not found.", "NRF24 nicht gefunden."));
        canvas_draw_str(canvas, 2, 38, L("AIO board: set the", "AIO-Board: Schalter"));
        canvas_draw_str(canvas, 2, 50, L("switch to NRF24.", "auf NRF24 stellen."));
        return;
    }
    const int base = 56;
    for(int ch = 0; ch < NRF_CH_COUNT; ch++) {
        int h = (m->activity[ch] * 42) / 100;
        if(h > 0) canvas_draw_line(canvas, 1 + ch, base, 1 + ch, base - h);
    }
    canvas_draw_line(canvas, 0, base + 1, 127, base + 1);
    /* WLAN 1/6/11 -> NRF-Kanal 12/37/62 */
    const int wlan[] = {12, 37, 62};
    for(int i = 0; i < 3; i++) {
        int x = 1 + wlan[i];
        canvas_draw_line(canvas, x, base + 2, x, base + 3);
    }
    canvas_draw_str(canvas, 2, 64, "2400");
    canvas_draw_str_aligned(canvas, 127, 64, AlignRight, AlignBottom, "2525 MHz");
}

/* Each channel keeps a smoothed hit rate (time constant about 32 sweeps,
 * roughly 2.5 s). The bars are scaled to the busiest channel, but never
 * below a 10 % hit rate, so a single burst does not fill the screen and
 * sparse traffic still shows. A fresh hit shows at once as a short bar. */
#define NRF_RATE_FULL     65535u
#define NRF_RATE_FLOOR    (NRF_RATE_FULL * 10u / 100u)
#define NRF_RECENT_SWEEPS 12
static int32_t nrf24_worker(void* ctx) {
    HaitoAura* app = ctx;
    uint16_t rate[NRF_CH_COUNT] = {0};
    uint8_t recent[NRF_CH_COUNT] = {0};
    while(app->worker_running) {
        for(int ch = 0; ch < NRF_CH_COUNT && app->worker_running; ch++) {
            int rpd = nrf_scan_channel((uint8_t)ch);
            /* kurz abgeben, sonst kommen Menue und Zurueck-Taste nicht mehr dran */
            if((ch & 0x0F) == 0x0F) furi_delay_ms(1);
            if(rpd) {
                rate[ch] += (uint16_t)((NRF_RATE_FULL - rate[ch]) >> 5);
                recent[ch] = NRF_RECENT_SWEEPS;
            } else {
                rate[ch] -= (uint16_t)(rate[ch] >> 5);
                if(recent[ch]) recent[ch]--;
            }
        }
        uint32_t scale = NRF_RATE_FLOOR;
        for(int ch = 0; ch < NRF_CH_COUNT; ch++)
            if(rate[ch] > scale) scale = rate[ch];
        with_view_model(
            app->nrf24_view,
            Nrf24Model * m,
            {
                for(int ch = 0; ch < NRF_CH_COUNT; ch++) {
                    uint32_t a = (uint32_t)rate[ch] * 100u / scale;
                    if(a > 100) a = 100;
                    if(recent[ch] && a < 12) a = 12;
                    m->activity[ch] = (uint8_t)a;
                }
                m->sweeps++;
            },
            true);
        furi_delay_ms(15);
    }
    return 0;
}

static void nrf24_enter(void* ctx) {
    HaitoAura* app = ctx;
    bool ok = nrf_init();
    with_view_model(
        app->nrf24_view,
        Nrf24Model * m,
        {
            memset(m->activity, 0, sizeof(m->activity));
            m->device_ok = ok;
            m->sweeps = 0;
        },
        true);
    if(ok) {
        app->worker_running = true;
        app->worker = furi_thread_alloc_ex("haito_aura_nrf", 2048, nrf24_worker, app);
        furi_thread_start(app->worker);
    } else {
        nrf_deinit();
    }
}

static void nrf24_exit(void* ctx) {
    HaitoAura* app = ctx;
    worker_stop(app);
    nrf_deinit();
}

/* ---------- Peil-Modus (Sub-GHz) ---------- */
static const char* peil_typ(uint32_t f) {
    return (f < 500000000UL) ? L("433 MHz: remotes", "433 MHz: Fernbedienungen") :
                               L("868 MHz: sensors/alarms", "868 MHz: Sensoren/Melder");
}

static void peil_draw(Canvas* canvas, void* model) {
    PeilModel* m = model;
    canvas_clear(canvas);
    uint32_t f = haito_aura_freqs[m->freq_idx];
    canvas_set_font(canvas, FontPrimary);
    char fbuf[16];
    snprintf(
        fbuf,
        sizeof(fbuf),
        "%lu.%02lu MHz",
        (unsigned long)(f / 1000000UL),
        (unsigned long)((f % 1000000UL) / 10000UL));
    canvas_draw_str(canvas, 2, 11, fbuf);
    canvas_draw_str_aligned(canvas, 126, 11, AlignRight, AlignBottom, "< >");
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, 2, 22, peil_typ(f));
    /* grosser Pegelbalken */
    int len = bar_len(m->rssi, 122);
    canvas_draw_frame(canvas, 2, 26, 124, 17);
    if(len > 0) canvas_draw_box(canvas, 3, 27, len, 15);
    int pk = bar_len(m->peak, 122);
    if(pk > 0) canvas_draw_line(canvas, 3 + pk, 26, 3 + pk, 42);
    /* grosser dBm-Wert */
    char v[8];
    if(m->rssi > RSSI_MIN) {
        snprintf(v, sizeof(v), "%d", (int)m->rssi);
        canvas_set_font(canvas, FontBigNumbers);
        canvas_draw_str(canvas, 2, 63, v);
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, 52, 63, "dBm");
    } else {
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, 2, 60, L("no signal", "kein Signal"));
    }
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(
        canvas,
        126,
        63,
        AlignRight,
        AlignBottom,
        m->sound ? L("Tone on", "Ton an") : L("Tone off", "Ton aus"));
}

static bool peil_input(InputEvent* event, void* ctx) {
    HaitoAura* app = ctx;
    if(event->type != InputTypeShort) return false;
    if(event->key == InputKeyLeft) {
        with_view_model(
            app->peil_view,
            PeilModel * m,
            {
                m->freq_idx = (m->freq_idx == 0) ? (uint8_t)(FREQ_COUNT - 1) :
                                                   (uint8_t)(m->freq_idx - 1);
                m->peak = -127.0f;
            },
            true);
        return true;
    } else if(event->key == InputKeyRight) {
        with_view_model(
            app->peil_view,
            PeilModel * m,
            {
                m->freq_idx = (uint8_t)((m->freq_idx + 1) % FREQ_COUNT);
                m->peak = -127.0f;
            },
            true);
        return true;
    } else if(event->key == InputKeyOk) {
        with_view_model(app->peil_view, PeilModel * m, { m->sound = !m->sound; }, true);
        return true;
    }
    return false;
}

static int32_t peil_worker(void* ctx) {
    HaitoAura* app = ctx;
    const SubGhzDevice* dev = app->device;
    int phase = 0;
    bool spk = false;
    while(app->worker_running) {
        uint8_t idx = 0;
        bool snd = false;
        with_view_model(
            app->peil_view,
            PeilModel * m,
            {
                idx = m->freq_idx;
                snd = m->sound;
            },
            false);
        uint32_t f = haito_aura_freqs[idx];
        subghz_devices_idle(dev);
        subghz_devices_set_frequency(dev, f);
        subghz_devices_set_rx(dev);
        furi_delay_ms(5);
        float rssi = subghz_devices_get_rssi(dev);
        subghz_devices_idle(dev);
        with_view_model(
            app->peil_view,
            PeilModel * m,
            {
                m->rssi = rssi;
                if(rssi > m->peak) m->peak = rssi;
            },
            true);
        /* Staerke 0..100 */
        int str = 0;
        if(rssi > -92.0f) {
            str = (int)((rssi + 92.0f) * (100.0f / 42.0f));
            if(str > 100) str = 100;
        }
        /* Vibration: Puls-Rate proportional */
        if(str > 5) {
            phase += str;
            if(phase >= 260) {
                phase = 0;
                furi_hal_vibro_on(true);
                furi_delay_ms(8);
                furi_hal_vibro_on(false);
            }
        } else {
            phase = 0;
        }
        /* Ton: Tonhoehe proportional */
        if(snd && str > 5) {
            if(!spk) spk = furi_hal_speaker_acquire(30);
            if(spk) furi_hal_speaker_start(220.0f + str * 16.0f, 0.4f);
        } else if(spk) {
            furi_hal_speaker_stop();
            furi_hal_speaker_release();
            spk = false;
        }
        furi_delay_ms(25);
    }
    if(spk) {
        furi_hal_speaker_stop();
        furi_hal_speaker_release();
    }
    furi_hal_vibro_on(false);
    return 0;
}

static void peil_enter(void* ctx) {
    HaitoAura* app = ctx;
    subghz_devices_init();
    app->device = subghz_devices_get_by_name("cc1101_int");
    bool ok = false;
    if(app->device) {
        subghz_devices_begin(app->device);
        subghz_devices_reset(app->device);
        subghz_devices_load_preset(app->device, FuriHalSubGhzPresetOok650Async, NULL);
        subghz_devices_idle(app->device);
        ok = true;
    }
    with_view_model(
        app->peil_view,
        PeilModel * m,
        {
            m->rssi = -127.0f;
            m->peak = -127.0f;
        },
        true);
    if(ok) {
        app->worker_running = true;
        app->worker = furi_thread_alloc_ex("haito_aura_peil", 4096, peil_worker, app);
        furi_thread_start(app->worker);
    }
}

static void peil_exit(void* ctx) {
    HaitoAura* app = ctx;
    worker_stop(app);
    furi_hal_vibro_on(false);
    if(app->device) {
        subghz_devices_idle(app->device);
        subghz_devices_sleep(app->device);
        subghz_devices_end(app->device);
        app->device = NULL;
    }
    subghz_devices_deinit();
}

/* ---------- WLAN (ESP32 / Marauder) ---------- */
#define WIFI_RSSI_UNKNOWN (-128)

/* Marauder liefert die Signalstaerke je nach Version als "-67 Ch: 6 ... ESSID: x"
 * oder als "RSSI: <x> ...", wobei <x> in manchen Versionen (u. a. 0.13.9) ein
 * rohes Byte statt einer Zahl ist (Marauder-Issue #533). Beides wird erkannt. */
static int wifi_parse_rssi(const char* line, const char* end) {
    const char* r = strstr(line, "RSSI:");
    if(r && r < end) {
        const char* p = r + 5;
        if(*p == ' ') p++;
        if(*p == '-' && p[1] >= '0' && p[1] <= '9') {
            int v = atoi(p);
            if(v < 0 && v > WIFI_RSSI_UNKNOWN) return v;
        } else if((uint8_t)*p >= 0x80) {
            return (int)(int8_t)(uint8_t)*p;
        }
    }
    for(const char* p = line; p < end; p++) {
        if(*p == '-' && p[1] >= '0' && p[1] <= '9') {
            int v = atoi(p);
            if(v < 0 && v > WIFI_RSSI_UNKNOWN) return v;
        }
    }
    return WIFI_RSSI_UNKNOWN;
}

static int wifi_bar(int rssi, int maxpx) {
    int v = rssi + 90; /* -90..-30 */
    if(v < 0) v = 0;
    if(v > 60) v = 60;
    return v * maxpx / 60;
}

static void wifi_rx_cb(FuriHalSerialHandle* handle, FuriHalSerialRxEvent event, void* context) {
    HaitoAura* app = context;
    if(event == FuriHalSerialRxEventData) {
        uint8_t data = furi_hal_serial_async_rx(handle);
        furi_stream_buffer_send(app->wifi_rx_stream, &data, 1, 0);
    }
}

/* Staerkstes Netz zuerst. Insertion Sort, stabil bei gleichen Werten. */
static void wifi_sort(WifiModel* m) {
    for(int i = 1; i < m->count; i++) {
        int8_t r = m->rssi[i];
        char s[WIFI_SSID_LEN + 1];
        memcpy(s, m->ssid[i], sizeof(s));
        int j = i - 1;
        while(j >= 0 && m->rssi[j] < r) {
            m->rssi[j + 1] = m->rssi[j];
            memcpy(m->ssid[j + 1], m->ssid[j], sizeof(s));
            j--;
        }
        m->rssi[j + 1] = r;
        memcpy(m->ssid[j + 1], s, sizeof(s));
    }
}

static int wifi_max_scroll(const WifiModel* m) {
    return (m->count > WIFI_ROWS) ? m->count - WIFI_ROWS : 0;
}

static bool wifi_input(InputEvent* event, void* ctx);

static void wifi_draw(Canvas* canvas, void* model) {
    WifiModel* m = model;
    canvas_clear(canvas);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 2, 9, L("Wi-Fi", "WLAN"));
    canvas_set_font(canvas, FontSecondary);
    char hdr[32];
    int first = m->scroll;
    if(first > wifi_max_scroll(m)) first = wifi_max_scroll(m);
    if(m->count > WIFI_ROWS)
        snprintf(
            hdr,
            sizeof(hdr),
            "%d-%d/%d %s",
            first + 1,
            first + WIFI_ROWS,
            (int)m->count,
            L("networks", "Netze"));
    else
        snprintf(
            hdr,
            sizeof(hdr),
            "%d %s",
            (int)m->count,
            m->count == 1 ? L("network", "Netz") : L("networks", "Netze"));
    canvas_draw_str_aligned(canvas, 127, 9, AlignRight, AlignBottom, hdr);
    canvas_draw_line(canvas, 0, 11, 127, 11);
    if(!m->esp_seen) {
        canvas_draw_str(canvas, 2, 23, L("ESP32 not responding.", "ESP32 antwortet nicht."));
        canvas_draw_str(canvas, 2, 33, L("AIO board: set the", "AIO-Board: Schalter"));
        canvas_draw_str(canvas, 2, 43, L("switch to ESP32.", "auf ESP32 stellen."));
        canvas_draw_str(canvas, 2, 53, L("Marauder firmware on?", "Marauder-Firmware aktiv?"));
        return;
    }
    if(m->count == 0) {
        canvas_draw_str(canvas, 2, 30, L("Scanning networks ...", "Scanne Netze ..."));
        return;
    }
    for(int r = 0; r < WIFI_ROWS; r++) {
        int i = first + r;
        if(i >= m->count) break;
        uint8_t y = 19 + r * 8;
        char name[14];
        strncpy(name, m->ssid[i], 13);
        name[13] = 0;
        canvas_draw_str(canvas, 2, y, name);
        const int bx = 80, bw = 24; /* Platz fuer den dBm-Wert rechts */
        canvas_draw_frame(canvas, bx, y - 5, bw + 2, 6);
        int len = wifi_bar(m->rssi[i], bw);
        if(len > 0) canvas_draw_box(canvas, bx + 1, y - 4, len, 4);
        char v[6];
        if(m->rssi[i] == WIFI_RSSI_UNKNOWN)
            snprintf(v, sizeof(v), "?");
        else
            snprintf(v, sizeof(v), "%d", (int)m->rssi[i]);
        canvas_draw_str_aligned(canvas, 127, y, AlignRight, AlignBottom, v);
    }
}

static int32_t wifi_worker(void* ctx) {
    HaitoAura* app = ctx;
    char line[160];
    size_t pos = 0;
    uint32_t kick = furi_get_tick();
    bool got_ap = false;
    while(app->worker_running) {
        /* Ein frisch eingeschaltetes ESP32 braucht Zeit zum Booten und
         * verpasst den ersten Befehl: Scan anstossen, bis Netze kommen. */
        if(!got_ap && app->wifi_serial && furi_get_tick() - kick > 3000) {
            furi_hal_serial_tx(app->wifi_serial, (const uint8_t*)"scanap\n", 7);
            kick = furi_get_tick();
        }
        uint8_t b;
        size_t n = furi_stream_buffer_receive(app->wifi_rx_stream, &b, 1, 50);
        if(n == 0) continue;
        if(b == '\n' || b == '\r') {
            if(pos > 0) {
                line[pos] = 0;
                pos = 0;
                char* e = strstr(line, "ESSID: ");
                if(e) {
                    char* ssid = e + 7;
                    if(*ssid == 0) continue;
                    got_ap = true;
                    int rssi = wifi_parse_rssi(line, e);
                    with_view_model(
                        app->wifi_view,
                        WifiModel * m,
                        {
                            m->esp_seen = true;
                            int found = -1;
                            for(int i = 0; i < m->count; i++)
                                if(strncmp(m->ssid[i], ssid, WIFI_SSID_LEN) == 0) {
                                    found = i;
                                    break;
                                }
                            if(found >= 0) {
                                if(rssi != WIFI_RSSI_UNKNOWN) m->rssi[found] = (int8_t)rssi;
                            } else if(m->count < WIFI_MAX) {
                                strncpy(m->ssid[m->count], ssid, WIFI_SSID_LEN);
                                m->ssid[m->count][WIFI_SSID_LEN] = 0;
                                m->rssi[m->count] = (int8_t)rssi;
                                m->count++;
                            }
                            wifi_sort(m);
                        },
                        true);
                } else {
                    with_view_model(app->wifi_view, WifiModel * m, { m->esp_seen = true; }, false);
                }
            } else {
                pos = 0;
            }
        } else if(pos < sizeof(line) - 1) {
            line[pos++] = b;
        }
    }
    return 0;
}

/* Hoch/Runter blaettert durch die Liste */
static bool wifi_input(InputEvent* event, void* ctx) {
    HaitoAura* app = ctx;
    if(event->type != InputTypeShort && event->type != InputTypeRepeat) return false;
    if(event->key != InputKeyUp && event->key != InputKeyDown) return false;
    with_view_model(
        app->wifi_view,
        WifiModel * m,
        {
            int max = wifi_max_scroll(m);
            int s = m->scroll > max ? max : m->scroll;
            if(event->key == InputKeyUp && s > 0) s--;
            if(event->key == InputKeyDown && s < max) s++;
            m->scroll = (uint8_t)s;
        },
        true);
    return true;
}

static void wifi_tx(HaitoAura* app, const char* cmd) {
    if(app->wifi_serial) furi_hal_serial_tx(app->wifi_serial, (const uint8_t*)cmd, strlen(cmd));
}

static void wifi_enter(void* ctx) {
    HaitoAura* app = ctx;
    with_view_model(
        app->wifi_view,
        WifiModel * m,
        {
            m->count = 0;
            m->scroll = 0;
            m->esp_seen = false;
        },
        true);
    aura_5v_on();
    app->wifi_rx_stream = furi_stream_buffer_alloc(2048, 1);
    /* Expansion-Dienst vom UART fernhalten, solange aura ihn nutzt */
    app->expansion = furi_record_open(RECORD_EXPANSION);
    expansion_disable(app->expansion);
#if AURA_MOMENTUM
    app->wifi_serial = furi_hal_serial_control_acquire(momentum_settings.uart_esp_channel);
#else
    app->wifi_serial = furi_hal_serial_control_acquire(FuriHalSerialIdUsart);
#endif
    if(app->wifi_serial) {
        furi_hal_serial_init(app->wifi_serial, 115200);
        furi_hal_serial_async_rx_start(app->wifi_serial, wifi_rx_cb, app, false);
        wifi_tx(app, "stopscan\n");
        furi_delay_ms(100);
        wifi_tx(app, "scanap\n");
    }
    app->worker_running = true;
    app->worker = furi_thread_alloc_ex("haito_aura_wifi", 2048, wifi_worker, app);
    furi_thread_start(app->worker);
}

static void wifi_exit(void* ctx) {
    HaitoAura* app = ctx;
    if(app->wifi_serial) {
        wifi_tx(app, "stopscan\n");
        furi_hal_serial_tx_wait_complete(app->wifi_serial);
    }
    worker_stop(app);
    if(app->wifi_serial) {
        furi_hal_serial_async_rx_stop(app->wifi_serial);
        furi_hal_serial_deinit(app->wifi_serial);
        furi_hal_serial_control_release(app->wifi_serial);
        app->wifi_serial = NULL;
    }
    if(app->expansion) {
        expansion_enable(app->expansion);
        furi_record_close(RECORD_EXPANSION);
        app->expansion = NULL;
    }
    if(app->wifi_rx_stream) {
        furi_stream_buffer_free(app->wifi_rx_stream);
        app->wifi_rx_stream = NULL;
    }
    aura_5v_off();
}

static void submenu_cb(void* ctx, uint32_t index) {
    HaitoAura* app = ctx;
    switch(index) {
    case ItemSubghz:
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewSubghz);
        break;
    case ItemNrf24:
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewNrf24);
        break;
    case ItemPeil:
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewPeil);
        break;
    case ItemWifi:
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewWifi);
        break;
    case ItemLang:
        /* Rebuild the menu outside the submenu callback */
        view_dispatcher_send_custom_event(app->view_dispatcher, EventToggleLang);
        break;
    case ItemAbout:
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewAbout);
        break;
    default:
        break;
    }
}

static void build_about(HaitoAura* app) {
    widget_reset(app->widget_about);
    widget_add_string_element(
        app->widget_about, 64, 6, AlignCenter, AlignTop, FontPrimary, "[haito] aura");
    widget_add_string_element(
        app->widget_about,
        64,
        22,
        AlignCenter,
        AlignTop,
        FontSecondary,
        L("See the radio around you", "Funkfeld sichtbar machen"));
    widget_add_string_element(
        app->widget_about,
        64,
        36,
        AlignCenter,
        AlignTop,
        FontSecondary,
        AURA_VERSION "  -  haito.ch");
    widget_add_string_element(
        app->widget_about,
        64,
        52,
        AlignCenter,
        AlignTop,
        FontSecondary,
        L("Use with permission only", "Nur eigenes Netz/Freigabe"));
}

static void build_submenu(HaitoAura* app) {
    submenu_reset(app->submenu);
    submenu_set_header(app->submenu, "[haito] aura");
    submenu_add_item(app->submenu, "Sub-GHz 433/868", ItemSubghz, submenu_cb, app);
    submenu_add_item(app->submenu, "2.4 GHz (NRF24)", ItemNrf24, submenu_cb, app);
    submenu_add_item(
        app->submenu, L("Locator (Sub-GHz)", "Peilen (Sub-GHz)"), ItemPeil, submenu_cb, app);
    submenu_add_item(app->submenu, L("Wi-Fi (ESP32)", "WLAN (ESP32)"), ItemWifi, submenu_cb, app);
    submenu_add_item(
        app->submenu, L("Language: English", "Sprache: Deutsch"), ItemLang, submenu_cb, app);
    submenu_add_item(app->submenu, "Info", ItemAbout, submenu_cb, app);
}

static bool custom_event_cb(void* ctx, uint32_t event) {
    HaitoAura* app = ctx;
    if(event == EventToggleLang) {
        aura_lang = aura_lang ? 0 : 1;
        aura_lang_save();
        build_submenu(app);
        submenu_set_selected_item(app->submenu, ItemLang);
        build_about(app);
        return true;
    }
    return false;
}

static HaitoAura* app_alloc(void) {
    HaitoAura* app = malloc(sizeof(HaitoAura));
    app->worker = NULL;
    app->worker_running = false;
    app->device = NULL;
    app->expansion = NULL;

    Gui* gui = furi_record_open(RECORD_GUI);
    app->view_dispatcher = view_dispatcher_alloc();
    view_dispatcher_attach_to_gui(app->view_dispatcher, gui, ViewDispatcherTypeFullscreen);

    app->submenu = submenu_alloc();
    build_submenu(app);
    view_dispatcher_set_event_callback_context(app->view_dispatcher, app);
    view_dispatcher_set_custom_event_callback(app->view_dispatcher, custom_event_cb);
    view_set_previous_callback(submenu_get_view(app->submenu), cb_exit);
    view_dispatcher_add_view(app->view_dispatcher, ViewSubmenu, submenu_get_view(app->submenu));

    app->subghz_view = view_alloc();
    view_allocate_model(app->subghz_view, ViewModelTypeLocking, sizeof(SubghzModel));
    view_set_context(app->subghz_view, app);
    view_set_draw_callback(app->subghz_view, subghz_draw);
    view_set_enter_callback(app->subghz_view, subghz_enter);
    view_set_exit_callback(app->subghz_view, subghz_exit);
    view_set_previous_callback(app->subghz_view, cb_back_submenu);
    view_dispatcher_add_view(app->view_dispatcher, ViewSubghz, app->subghz_view);

    app->nrf24_view = view_alloc();
    view_allocate_model(app->nrf24_view, ViewModelTypeLocking, sizeof(Nrf24Model));
    view_set_context(app->nrf24_view, app);
    view_set_draw_callback(app->nrf24_view, nrf24_draw);
    view_set_enter_callback(app->nrf24_view, nrf24_enter);
    view_set_exit_callback(app->nrf24_view, nrf24_exit);
    view_set_previous_callback(app->nrf24_view, cb_back_submenu);
    view_dispatcher_add_view(app->view_dispatcher, ViewNrf24, app->nrf24_view);

    app->peil_view = view_alloc();
    view_allocate_model(app->peil_view, ViewModelTypeLocking, sizeof(PeilModel));
    view_set_context(app->peil_view, app);
    view_set_draw_callback(app->peil_view, peil_draw);
    view_set_input_callback(app->peil_view, peil_input);
    view_set_enter_callback(app->peil_view, peil_enter);
    view_set_exit_callback(app->peil_view, peil_exit);
    view_set_previous_callback(app->peil_view, cb_back_submenu);
    view_dispatcher_add_view(app->view_dispatcher, ViewPeil, app->peil_view);

    app->wifi_view = view_alloc();
    view_allocate_model(app->wifi_view, ViewModelTypeLocking, sizeof(WifiModel));
    view_set_context(app->wifi_view, app);
    view_set_draw_callback(app->wifi_view, wifi_draw);
    view_set_input_callback(app->wifi_view, wifi_input);
    view_set_enter_callback(app->wifi_view, wifi_enter);
    view_set_exit_callback(app->wifi_view, wifi_exit);
    view_set_previous_callback(app->wifi_view, cb_back_submenu);
    view_dispatcher_add_view(app->view_dispatcher, ViewWifi, app->wifi_view);

    app->widget_about = widget_alloc();
    build_about(app);
    view_set_previous_callback(widget_get_view(app->widget_about), cb_back_submenu);
    view_dispatcher_add_view(app->view_dispatcher, ViewAbout, widget_get_view(app->widget_about));

    return app;
}

static void app_free(HaitoAura* app) {
    view_dispatcher_remove_view(app->view_dispatcher, ViewSubmenu);
    view_dispatcher_remove_view(app->view_dispatcher, ViewSubghz);
    view_dispatcher_remove_view(app->view_dispatcher, ViewNrf24);
    view_dispatcher_remove_view(app->view_dispatcher, ViewPeil);
    view_dispatcher_remove_view(app->view_dispatcher, ViewWifi);
    view_dispatcher_remove_view(app->view_dispatcher, ViewAbout);
    submenu_free(app->submenu);
    view_free(app->subghz_view);
    view_free(app->nrf24_view);
    view_free(app->peil_view);
    view_free(app->wifi_view);
    widget_free(app->widget_about);
    view_dispatcher_free(app->view_dispatcher);
    furi_record_close(RECORD_GUI);
    free(app);
}

int32_t haito_aura_app(void* p) {
    UNUSED(p);
    aura_lang_load();
    HaitoAura* app = app_alloc();
    view_dispatcher_switch_to_view(app->view_dispatcher, ViewSubmenu);
    view_dispatcher_run(app->view_dispatcher);
    app_free(app);
    return 0;
}
