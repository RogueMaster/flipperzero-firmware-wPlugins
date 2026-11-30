#include "radio.h"

#include <furi_hal.h>
#include <lib/drivers/cc1101_regs.h>
#include <lib/subghz/devices/cc1101_int/cc1101_int_interconnect.h>
#include <lib/subghz/devices/devices.h>

#define TAG "DStarRadio"

// TX is only ever allowed inside the US 70 cm amateur band.
#define TX_MIN_HZ 420000000UL
#define TX_MAX_HZ 450000000UL

// A short run of the opposite level before and after the stream: the async
// TX engine drops the first and last run (Morse Beacon lesson).
#define TX_GUARD_US 400UL

const char* const ds_power_names[DsPowerCount] =
    {"-30 dBm", "-20 dBm", "-15 dBm", "-10 dBm", "0 dBm", "+5 dBm", "+10 dBm"};
static const uint8_t ds_patable[DsPowerCount] = {0x12, 0x0E, 0x1D, 0x34, 0x60, 0x84, 0xC0};

typedef enum {
    TxLead,
    TxStream,
    TxTail,
    TxEnd,
} TxPhase;

struct DsRadio {
    const SubGhzDevice* device;
    uint8_t preset[96]; // ds_regs + 8 PA bytes (checked in build_preset)
    DsPower power;
    uint32_t frequency;
    bool rx_running;
    bool tx_running;
    DsRadioRunCallback rx_cb;
    void* rx_ctx;
    // Start/stop of TX: the worker and the stuck-carrier watchdog thread both may.
    FuriMutex* tx_lock;
    // TX, touched from the DMA interrupt
    DsRadioRunSource next;
    void* src;
    bool lead_level;
    TxPhase phase;
    bool last_level;
};

// Base: the stock async 2-FSK preset (GDO0 = async data, 152 kHz IF,
// 4797.9 baud, AFC on), switched to GFSK with the narrowest filter and deviation.
static const uint8_t ds_regs[] = {
    CC1101_IOCFG0,
    0x0D, // GDO0: async serial data in/out
    CC1101_FSCTRL1,
    0x06, // IF 152 kHz
    CC1101_FSCTRL0,
    0x00,
    CC1101_PKTCTRL0,
    0x32, // async serial, infinite length, no whitening, no CRC
    CC1101_PKTCTRL1,
    0x04,
    CC1101_MDMCFG0,
    0x00,
    CC1101_MDMCFG1,
    0x02,
    CC1101_MDMCFG2,
    0x14, // GFSK (BT 0.5), no preamble/sync detection
    CC1101_MDMCFG3,
    0x83, // DRATE_M 131
    CC1101_MDMCFG4,
    0xF7, // RX filter 58 kHz, DRATE_E 7 -> 4797.9 baud
    CC1101_DEVIATN,
    0x00, // 1.587 kHz, the minimum (D-STAR wants 1.2 kHz)
    CC1101_MCSM0,
    0x18, // calibrate on idle -> RX/TX
    CC1101_FOCCFG,
    0x16, // AFC: pre-sync K 3, post-sync K/2, limit +-BW/4
    CC1101_AGCCTRL0,
    0x91,
    CC1101_AGCCTRL1,
    0x00,
    CC1101_AGCCTRL2,
    0x07,
    CC1101_WORCTRL,
    0xFB,
    CC1101_FREND0,
    0x10, // PA table entry 0
    CC1101_FREND1,
    0x56,
    0x00,
    0x00,
};

static void build_preset(DsRadio* radio) {
    _Static_assert(
        sizeof(ds_regs) + 8 <= sizeof(((DsRadio*)0)->preset), "preset buffer too small");
    size_t n = sizeof(ds_regs);
    memcpy(radio->preset, ds_regs, n);
    memset(radio->preset + n, 0, 8);
    radio->preset[n] = ds_patable[radio->power];
}

DsRadio* ds_radio_alloc(void) {
    DsRadio* radio = malloc(sizeof(DsRadio));
    memset(radio, 0, sizeof(DsRadio));
    radio->power = DsPowerP10; // the app sets it before the first transmission anyway
    radio->tx_lock = furi_mutex_alloc(FuriMutexTypeNormal);
    subghz_devices_init();
    return radio;
}

void ds_radio_free(DsRadio* radio) {
    ds_radio_close(radio);
    subghz_devices_deinit();
    furi_mutex_free(radio->tx_lock);
    free(radio);
}

bool ds_radio_open(DsRadio* radio) {
    if(radio->device) return true;
    const SubGhzDevice* device = subghz_devices_get_by_name(SUBGHZ_DEVICE_CC1101_INT_NAME);
    if(!device) return false;
    // The internal CC1101 has no begin(): false here is normal for it.
    subghz_devices_begin(device);
    subghz_devices_reset(device);
    subghz_devices_idle(device);
    radio->device = device;
    build_preset(radio);
    subghz_devices_load_preset(device, FuriHalSubGhzPresetCustom, radio->preset);
    return true;
}

void ds_radio_close(DsRadio* radio) {
    if(!radio->device) return;
    ds_radio_stop_tx(radio);
    ds_radio_stop_rx(radio);
    subghz_devices_idle(radio->device);
    subghz_devices_sleep(radio->device);
    subghz_devices_end(radio->device);
    radio->device = NULL;
}

uint32_t ds_radio_tune(DsRadio* radio, uint32_t hz) {
    if(!radio->device) return 0;
    // furi_hal's check, not subghz_devices_is_frequency_valid(): the latter
    // crashes the firmware on an out-of-range value for the internal radio.
    if(!furi_hal_subghz_is_frequency_valid(hz)) return 0;
    bool rx = radio->rx_running;
    if(rx) ds_radio_stop_rx(radio);
    subghz_devices_idle(radio->device);
    radio->frequency = subghz_devices_set_frequency(radio->device, hz);
    if(rx) ds_radio_start_rx(radio, radio->rx_cb, radio->rx_ctx);
    return radio->frequency;
}

void ds_radio_set_power(DsRadio* radio, DsPower power) {
    if(power >= DsPowerCount) power = DsPowerM10;
    radio->power = power;
    if(!radio->device) return;
    bool rx = radio->rx_running;
    if(rx) ds_radio_stop_rx(radio);
    subghz_devices_idle(radio->device);
    build_preset(radio);
    subghz_devices_load_preset(radio->device, FuriHalSubGhzPresetCustom, radio->preset);
    if(radio->frequency) subghz_devices_set_frequency(radio->device, radio->frequency);
    if(rx) ds_radio_start_rx(radio, radio->rx_cb, radio->rx_ctx);
}

static void rx_capture(bool level, uint32_t duration, void* ctx) {
    DsRadio* radio = ctx;
    if(radio->rx_cb) radio->rx_cb(radio->rx_ctx, level, duration);
}

bool ds_radio_start_rx(DsRadio* radio, DsRadioRunCallback cb, void* ctx) {
    if(!radio->device || radio->tx_running) return false;
    radio->rx_cb = cb;
    radio->rx_ctx = ctx;
    if(radio->rx_running) return true;
    subghz_devices_idle(radio->device);
    subghz_devices_flush_rx(radio->device);
    subghz_devices_set_rx(radio->device);
    subghz_devices_start_async_rx(radio->device, rx_capture, radio);
    radio->rx_running = true;
    return true;
}

void ds_radio_stop_rx(DsRadio* radio) {
    if(!radio->device || !radio->rx_running) return;
    subghz_devices_stop_async_rx(radio->device);
    subghz_devices_idle(radio->device);
    radio->rx_running = false;
}

bool ds_radio_rx_running(const DsRadio* radio) {
    return radio->rx_running;
}

// The whole signal has to fit, not just its centre: D-STAR occupies about 6.25 kHz, and the
// synthesizer rounds down by up to 0.4 kHz, so a carrier closer than 3.6 kHz to a band edge
// (420.000, 450.000, or an edge of the firmware's region band) is refused.
#define TX_HALF_WIDTH_HZ 3600UL
bool ds_radio_tx_frequency_ok(uint32_t hz) {
    // Compared this way round so that 0 (not tuned yet) and other small values can't wrap.
    if(hz < TX_MIN_HZ + TX_HALF_WIDTH_HZ || hz > TX_MAX_HZ - TX_HALF_WIDTH_HZ) return false;
    return furi_hal_region_is_frequency_allowed(hz - TX_HALF_WIDTH_HZ) &&
           furi_hal_region_is_frequency_allowed(hz) &&
           furi_hal_region_is_frequency_allowed(hz + TX_HALF_WIDTH_HZ);
}

static LevelDuration tx_feed(void* ctx) {
    DsRadio* radio = ctx;
    bool level;
    uint32_t us;
    switch(radio->phase) {
    case TxLead:
        radio->phase = TxStream;
        // The opposite of the stream's first level.
        return level_duration_make(radio->lead_level, TX_GUARD_US);
    case TxStream:
        if(radio->next(radio->src, &level, &us)) {
            radio->last_level = level;
            return level_duration_make(level, us);
        }
        radio->phase = TxTail;
        return level_duration_make(!radio->last_level, TX_GUARD_US);
    case TxTail:
        radio->phase = TxEnd;
        return level_duration_make(radio->last_level, TX_GUARD_US);
    case TxEnd:
    default:
        return level_duration_reset();
    }
}

static bool start_tx_locked(DsRadio* radio, DsRadioRunSource next, void* src, bool lead_level) {
    if(!radio->device || radio->tx_running) return false;
    if(!ds_radio_tx_frequency_ok(radio->frequency)) {
        FURI_LOG_W(TAG, "TX refused on %lu Hz", radio->frequency);
        return false;
    }
    ds_radio_stop_rx(radio);
    radio->next = next;
    radio->src = src;
    radio->lead_level = lead_level;
    radio->phase = TxLead;
    radio->last_level = false;
    subghz_devices_idle(radio->device);
    furi_hal_power_suppress_charge_enter();
    if(!subghz_devices_set_tx(radio->device)) {
        FURI_LOG_W(TAG, "set_tx refused");
        subghz_devices_idle(radio->device);
        furi_hal_power_suppress_charge_exit();
        return false;
    }
    if(!subghz_devices_start_async_tx(radio->device, tx_feed, radio)) {
        FURI_LOG_W(TAG, "async TX did not start");
        subghz_devices_idle(radio->device);
        furi_hal_power_suppress_charge_exit();
        return false;
    }
    radio->tx_running = true;
    return true;
}

bool ds_radio_start_tx_runs(DsRadio* radio, DsRadioRunSource next, void* src, bool lead_level) {
    furi_mutex_acquire(radio->tx_lock, FuriWaitForever);
    bool ok = start_tx_locked(radio, next, src, lead_level);
    furi_mutex_release(radio->tx_lock);
    return ok;
}

static bool dstar_next(void* src, bool* level, uint32_t* duration_us) {
    return dstar_tx_next_run((DStarTx*)src, level, duration_us);
}

bool ds_radio_start_tx(DsRadio* radio, DStarTx* tx) {
    // The preamble starts 1-0 (0-1 inverted): lead with the opposite level.
    return ds_radio_start_tx_runs(radio, dstar_next, tx, tx->invert ? true : false);
}

bool ds_radio_tx_done(DsRadio* radio) {
    return !radio->tx_running || subghz_devices_is_async_complete_tx(radio->device);
}

void ds_radio_stop_tx(DsRadio* radio) {
    furi_mutex_acquire(radio->tx_lock, FuriWaitForever);
    if(radio->device && radio->tx_running) {
        subghz_devices_stop_async_tx(radio->device);
        subghz_devices_idle(radio->device);
        furi_hal_power_suppress_charge_exit();
        radio->tx_running = false;
    }
    furi_mutex_release(radio->tx_lock);
}

bool ds_radio_tx_running(const DsRadio* radio) {
    return radio->tx_running;
}

float ds_radio_rssi(DsRadio* radio) {
    if(!radio->device) return -127.0f;
    return subghz_devices_get_rssi(radio->device);
}

int32_t ds_radio_freqest_hz(DsRadio* radio) {
    if(!radio->device || !radio->rx_running) return 0;
    uint8_t tx[2] = {CC1101_STATUS_FREQEST | 0xC0, 0x00}; // status register: read + burst
    uint8_t rx[2] = {0, 0};
    furi_hal_spi_acquire(&furi_hal_spi_bus_handle_subghz);
    furi_hal_spi_bus_trx(&furi_hal_spi_bus_handle_subghz, tx, rx, 2, 100);
    furi_hal_spi_release(&furi_hal_spi_bus_handle_subghz);
    // Two's complement, F_XOSC / 2^14 per step (1.587 kHz)
    return (int32_t)(int8_t)rx[1] * 26000000 / 16384;
}
