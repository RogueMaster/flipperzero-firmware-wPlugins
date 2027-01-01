/* Receiver: CC1101 settings and the thread that reads it. */
#include "app.h"

/* Must come from the SDK: the CC1101 register file is not laid out in
 * ascending MDMCFG order, so hand-written addresses are easy to get wrong. */
#include <cc1101_regs.h>

const Band bands[BAND_COUNT] = {
    /* Measured on a real station.  Often given as 868.95 MHz, but the EU declarations of the
     * heating devices list 868.9 to 869.1 MHz, so it is probably 869.0. */
    {868990000, 0, false, "EU", "869.0", NULL},
    /* Perhaps door and window sensors: see section 10 of docs/protocol.md.  Never tried with one. */
    {869400000, 0, true, "EU 869.4", "869.4", "Door sensors: experimental"},
    /* Probably for pairing */
    {869800000, 0, true, "EU 869.8", "869.8", "Pairing: experimental"},
    {0, 3, false, "EU all", "EU all", "Searching 3 frequencies"},
    /* Never tried with a US station.  The FCC filings give 916.0 MHz for normal operation;
     * a weather station of 2016 pairs at 916.8 MHz. */
    {916000000, 0, false, "US", "916.0", "US band: experimental"},
    {916400000, 0, true, "US 916.4", "916.4", "Door sensors: experimental"},
    {916800000, 0, true, "US 916.8", "916.8", "Pairing: experimental"},
    {922400000, 0, true, "US 922.4", "922.4", "Door sensors: experimental"},
    {0, 4, false, "US all", "US all", "Searching 4 frequencies"},
};

/* A search stays for a whole cycle of a heating system (10.8 s) where those and weather
 * stations send, and for one of a weather station (6.4 s) on the others.  Longer, and devices
 * would seem out of reach in between, see IN_REACH_MS. */
#define SEARCH_MS     11000
#define SEARCH_RAW_MS 6500

#define STREAM_STALL_MS 3000

/*
 * CC1101 register set, 2-FSK, 50 kHz deviation.
 *
 * The sync word differs between stations, so the chip cannot match on it.
 * Sync detection is off and the packet length infinite, so it delivers a
 * continuous bit stream in which netatmo_stream_feed() finds the frames.
 * (Syncing on the 0xAAAA preamble instead was tried on hardware: the start is
 * delayed until a match, and the RSSI register freezes after it.)
 *
 * The bit rate was measured on a real station: only 100.8k gets the long runs of zeros in
 * the reading frames across without losing (100.4k) or gaining (101.4k) a bit.  Published
 * figures differ (97.6k to 117.6k).  The US version is assumed to differ in frequency only.
 *
 * Register/value pairs, terminated by 0x00, followed by the 8-byte PATABLE.
 */
static const uint8_t netatmo_radio_preset[] = {
    CC1101_IOCFG0,
    0x06, // GDO0: sync detected (not used by the app)
    CC1101_FIFOTHR,
    0x47, // ADC retention for RX filters below 325 kHz
    CC1101_PKTCTRL1,
    0x00, // no status bytes, no address check
    CC1101_PKTCTRL0,
    0x02, // infinite length, FIFO mode, no CRC, no whitening
    CC1101_MDMCFG4,
    0x6B, // RX filter 270 kHz, bit rate: exponent
    CC1101_MDMCFG3,
    0xFC, // bit rate: 100.8k
    CC1101_FSCTRL1,
    0x06, // IF 152.3 kHz
    CC1101_MDMCFG2,
    0x00, // 2-FSK, no preamble/sync detection
    CC1101_MDMCFG1,
    0x22,
    CC1101_MDMCFG0,
    0x00,
    CC1101_DEVIATN,
    0x50, // deviation 50.8 kHz
    CC1101_MCSM1,
    0x0C, // stay in RX
    CC1101_MCSM0,
    0x18, // autocalibrate on IDLE->RX
    CC1101_FOCCFG,
    0x14, // AFC off: long runs of zeros drag it away from the carrier
    CC1101_BSCFG,
    0x6C, // bit clock recovery, no data rate offset compensation
    CC1101_AGCCTRL2,
    0x07,
    CC1101_AGCCTRL1,
    0x00,
    CC1101_AGCCTRL0,
    0x91, // AGC never frozen: every burst has its own level
    CC1101_WORCTRL,
    0xFB,
    CC1101_FREND1,
    0x56,
    CC1101_FREND0,
    0x10,
    0x00,
    0x00, // end of register list
    0x00,
    0x00,
    0x00,
    0x00,
    0x00,
    0x00,
    0x00,
    0x00, // PATABLE: the app never transmits
};

/* The cc1101_ functions are called with the SPI bus acquired. */
static uint8_t cc1101_read_status(uint8_t addr) {
    uint8_t tx[2] = {(uint8_t)(addr | 0xC0), 0};
    uint8_t rx[2] = {0};
    furi_hal_spi_bus_trx(&furi_hal_spi_bus_handle_subghz, tx, rx, sizeof(tx), 1000);
    return rx[1];
}

/* RXBYTES can be misread while the chip updates it (CC1101 errata), so read
 * it until two values agree. */
static uint8_t cc1101_rx_bytes(void) {
    uint8_t value = cc1101_read_status(CC1101_STATUS_RXBYTES);
    for(int i = 0; i < 4; ++i) {
        uint8_t again = cc1101_read_status(CC1101_STATUS_RXBYTES);
        if(again == value) break;
        value = again;
    }
    return value;
}

static void cc1101_read_rx_fifo(uint8_t* data, uint8_t size) {
    uint8_t tx[64] = {0};
    uint8_t rx[64] = {0};
    furi_check(size < sizeof(tx));
    tx[0] = 0xFF; // FIFO, read, burst
    furi_hal_spi_bus_trx(&furi_hal_spi_bus_handle_subghz, tx, rx, (size_t)size + 1, 1000);
    memcpy(data, &rx[1], size);
}

/* SFRX is only allowed in IDLE or RXFIFO_OVERFLOW; flushing while receiving
 * leaves the CC1101 deaf. */
static void radio_restart_rx(App* app) {
    furi_hal_subghz_idle();
    furi_hal_subghz_flush_rx();
    netatmo_stream_restart(&app->stream);
    furi_hal_subghz_rx();
}

/* The next frequency of a search, otherwise the chosen one */
static uint8_t next_channel(uint8_t band, uint8_t channel) {
    if(!bands[band].search) return band;
    const uint8_t first = band - bands[band].search;
    return channel >= first && channel + 1 < band ? channel + 1 : first;
}

static void radio_configure(App* app, uint8_t channel) {
    app->channel = channel;
    /* Resets the chip first, so any previous state (even sleep) is fine. */
    furi_hal_subghz_load_custom_preset(netatmo_radio_preset);
    const uint32_t frequency = bands[channel].hz;
    app->stream.raw_only = bands[channel].raw_only;
    furi_hal_subghz_set_frequency_and_path(frequency);
    FURI_LOG_I(TAG, "tuned to %lu Hz", (unsigned long)frequency);
    radio_restart_rx(app);
}

/* Runs in the receiver thread, which must never wait for the GUI: the FIFO
 * overflows after about 5 ms. */
static void on_frame(const NetatmoReading* reading, void* context) {
    App* app = context;
    RxFrame frame = {
        .reading = *reading,
        .rssi = -200,
        .tick = furi_get_tick(),
        .channel = app->channel,
    };
    /* The burst may just have ended, so use the strongest recent sample. */
    for(int i = 0; i < RSSI_HISTORY; ++i) {
        if(app->rssi_history[i] > frame.rssi) frame.rssi = app->rssi_history[i];
    }

    if(furi_message_queue_put(app->rx_queue, &frame, 0) != FuriStatusOk) return;
    /* One pending event drains the whole queue. */
    if(furi_message_queue_get_count(app->rx_queue) == 1) {
        view_dispatcher_send_custom_event(app->dispatcher, EVENT_FRAME);
    }
}

static int32_t rx_thread_callback(void* context) {
    App* app = context;
    uint32_t last_data = furi_get_tick();
    uint32_t tuned = last_data;

    while(app->rx_running) {
        uint32_t now = furi_get_tick();
        const bool retune = app->retune;
        if(retune) app->retune = false; /* before the band is read: it may change again */
        const uint8_t band = app->band;
        const uint32_t stay = bands[app->channel].raw_only ? SEARCH_RAW_MS : SEARCH_MS;
        if(retune || (bands[band].search && now - tuned >= stay)) {
            radio_configure(app, next_channel(band, retune ? band : app->channel));
            last_data = tuned = now;
        }

        uint8_t data[63];
        uint8_t size = 0;
        /* Acquired once for all reads: it takes longer than a read, and with a new byte
         * every 80 us, the FIFO level has to be read twice before it changes. */
        furi_hal_spi_acquire(&furi_hal_spi_bus_handle_subghz);
        uint8_t status = cc1101_rx_bytes();
        uint8_t available = status & 0x7f;
        if(!(status & 0x80) && available > 1) {
            /* Leave one byte: emptying the FIFO while a byte is being written
             * can duplicate it (CC1101 errata). */
            size = MIN(available - 1u, sizeof(data));
            app->rssi_history[app->rssi_pos] =
                (int16_t)((int8_t)cc1101_read_status(CC1101_STATUS_RSSI) / 2 - 74);
            app->rssi_pos = (app->rssi_pos + 1) % RSSI_HISTORY;
            /* Last: a burst only ends with the release of the bus, so any access after it
             * would take bytes out of the FIFO. */
            cc1101_read_rx_fifo(data, size);
        }
        furi_hal_spi_release(&furi_hal_spi_bus_handle_subghz);

        if((status & 0x80) || now - last_data > STREAM_STALL_MS) {
            app->rx_restarts++;
            radio_restart_rx(app);
            last_data = now;
        } else if(size) {
            last_data = now;
            netatmo_stream_feed(&app->stream, data, size, on_frame, app);
        }
        furi_delay_ms(1);
    }
    return 0;
}

void radio_start(App* app) {
    bool supported = true;
    for(uint8_t i = 0; i < BAND_COUNT; ++i)
        supported = supported &&
                    (bands[i].search || furi_hal_subghz_is_frequency_valid(bands[i].hz));
    if(!supported) {
        FURI_LOG_E(TAG, "Frequency not supported by this firmware");
        app->radio_ok = false;
        return;
    }

    for(int i = 0; i < RSSI_HISTORY; ++i)
        app->rssi_history[i] = -200;
    radio_configure(app, next_channel(app->band, app->band));
    app->radio_ok = true;

    app->rx_running = true;
    app->rx_thread = furi_thread_alloc_ex("NetatmoRx", 2048, rx_thread_callback, app);
    furi_thread_set_priority(app->rx_thread, FuriThreadPriorityHigh);
    furi_thread_start(app->rx_thread);
}

void radio_stop(App* app) {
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
