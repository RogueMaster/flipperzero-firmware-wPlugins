/* Funkteil fuer den internen CC1101.
 * GDO2 schaltet im Flipper den Antennenpfad, darum wird IOCFG2 nie angefasst
 * und der FIFO-Stand nur per SPI abgefragt. */
#include "radio.h"
#include <furi.h>
#include <furi_hal.h>
#include <string.h>

#define TAG "EverBluRadio"

#define REG_IOCFG0   0x02
#define REG_FIFOTHR  0x03
#define REG_SYNC1    0x04
#define REG_SYNC0    0x05
#define REG_PKTLEN   0x06
#define REG_PKTCTRL1 0x07
#define REG_PKTCTRL0 0x08
#define REG_FSCTRL1  0x0B
#define REG_MDMCFG4  0x10
#define REG_MDMCFG3  0x11
#define REG_MDMCFG2  0x12
#define REG_MDMCFG1  0x13
#define REG_MDMCFG0  0x14
#define REG_DEVIATN  0x15
#define REG_MCSM1    0x17
#define REG_MCSM0    0x18
#define REG_FOCCFG   0x19
#define REG_BSCFG    0x1A
#define REG_AGCCTRL2 0x1B
#define REG_AGCCTRL1 0x1C
#define REG_AGCCTRL0 0x1D
#define REG_FREND1   0x21
#define REG_FREND0   0x22
#define REG_TEST2    0x2C
#define REG_TEST1    0x2D
#define REG_TEST0    0x2E

#define STAT_VERSION   0x31
#define STAT_FREQEST   0x32
#define STAT_RSSI      0x34
#define STAT_MARCSTATE 0x35
#define STAT_TXBYTES   0x3A
#define STAT_RXBYTES   0x3B

#define STROBE_SRX   0x34
#define STROBE_STX   0x35
#define STROBE_SIDLE 0x36
#define STROBE_SFRX  0x3A
#define STROBE_SFTX  0x3B

#define FIFO_WRITE_BURST 0x7F
#define FIFO_READ_BURST  0xFF
#define FIFO_SIZE        64

#define MARC_IDLE         0x01
#define MARC_TX_UNDERFLOW 0x16

#define SPI_TIMEOUT_MS 250

#define WAKEUP_BYTES 616 /* 0x55 bei 2,4 kbps, gut 2 s */

#define MDMCFG4_2K4 0xF6 /* 58 kHz Bandbreite, 2,4 kbps */
#define MDMCFG4_9K6 0xF8 /* 58 kHz Bandbreite, 9,6 kbps */

static const uint8_t radio_regs[][2] = {
    {REG_IOCFG0, 0x2E}, /* GDO0 hochohmig, wird nicht gebraucht */
    {REG_FIFOTHR, 0x49},
    {REG_PKTCTRL1, 0x00},
    {REG_FSCTRL1, 0x08},
    {REG_MDMCFG4, MDMCFG4_2K4},
    {REG_MDMCFG3, 0x83},
    {REG_MDMCFG1, 0x00},
    {REG_MDMCFG0, 0x00},
    {REG_DEVIATN, 0x15}, /* 5,157 kHz */
    {REG_MCSM1, 0x0F}, /* nach Empfang in RX bleiben */
    {REG_MCSM0, 0x18}, /* Kalibrierung bei IDLE -> RX/TX */
    {REG_FOCCFG, 0x1E},
    {REG_BSCFG, 0x1C},
    {REG_AGCCTRL2, 0x43},
    {REG_AGCCTRL1, 0x00},
    {REG_AGCCTRL0, 0xB2},
    {REG_FREND1, 0xB6},
    {REG_FREND0, 0x10},
    {REG_TEST2, 0x81},
    {REG_TEST1, 0x35},
    {REG_TEST0, 0x09},
};

static const uint8_t radio_patable[8] = {0xC0, 0, 0, 0, 0, 0, 0, 0};

/* Ein Zugriff pro CS-Zyklus, damit Burst-Zugriffe sauber enden */
static bool spi_xfer(const uint8_t* tx, uint8_t* rx, size_t len) {
    const FuriHalSpiBusHandle* h = &furi_hal_spi_bus_handle_subghz;
    furi_hal_spi_acquire(h);
    uint32_t start = furi_get_tick();
    bool ok = true;
    while(furi_hal_gpio_read(h->miso)) {
        if(furi_get_tick() - start > 20) {
            ok = false;
            break;
        }
    }
    if(ok) ok = furi_hal_spi_bus_trx(h, tx, rx, len, SPI_TIMEOUT_MS);
    furi_hal_spi_release(h);
    return ok;
}

static void strobe(uint8_t cmd) {
    uint8_t rx;
    spi_xfer(&cmd, &rx, 1);
}

static void reg_write(uint8_t reg, uint8_t value) {
    uint8_t tx[2] = {reg, value}, rx[2];
    spi_xfer(tx, rx, 2);
}

static uint8_t status_read(uint8_t reg) {
    uint8_t tx[2] = {reg | 0xC0, 0}, rx[2] = {0, 0};
    spi_xfer(tx, rx, 2);
    return rx[1];
}

/* Errata: Statusregister koennen beim Lesen gerade wechseln, daher bis zwei gleich sind */
static uint8_t status_read_stable(uint8_t reg) {
    uint8_t prev = status_read(reg);
    for(int i = 0; i < 8; i++) {
        uint8_t cur = status_read(reg);
        if(cur == prev) break;
        prev = cur;
    }
    return prev;
}

static void fifo_write(const uint8_t* data, size_t len) {
    uint8_t tx[FIFO_SIZE + 1], rx[FIFO_SIZE + 1];
    furi_check(len <= FIFO_SIZE);
    tx[0] = FIFO_WRITE_BURST;
    memcpy(&tx[1], data, len);
    spi_xfer(tx, rx, len + 1);
}

static void fifo_read(uint8_t* data, size_t len) {
    uint8_t tx[FIFO_SIZE + 1] = {FIFO_READ_BURST}, rx[FIFO_SIZE + 1] = {0};
    furi_check(len <= FIFO_SIZE);
    spi_xfer(tx, rx, len + 1);
    memcpy(data, &rx[1], len);
}

static void go_idle(void) {
    strobe(STROBE_SIDLE);
    for(int i = 0; i < 20 && (status_read_stable(STAT_MARCSTATE) & 0x1F) != MARC_IDLE; i++)
        furi_delay_us(100);
}

static bool radio_setup(uint32_t frequency) {
    furi_hal_subghz_reset();
    uint8_t version = status_read(STAT_VERSION);
    if(version == 0x00 || version == 0xFF) return false;
    for(size_t i = 0; i < COUNT_OF(radio_regs); i++)
        reg_write(radio_regs[i][0], radio_regs[i][1]);
    furi_hal_subghz_load_patable(radio_patable);
    furi_hal_subghz_set_frequency_and_path(frequency);
    return true;
}

static RadioResult radio_transmit(
    const uint8_t* request,
    const volatile bool* abort,
    RadioProgress progress,
    void* ctx) {
    static const uint8_t wake[FIFO_SIZE] = {[0 ... FIFO_SIZE - 1] = 0x55};

    go_idle();
    strobe(STROBE_SFRX);
    strobe(STROBE_SFTX);
    reg_write(REG_MDMCFG4, MDMCFG4_2K4);
    reg_write(REG_MDMCFG2, 0x00); /* 2-FSK ohne Praeambel und Sync */
    reg_write(REG_PKTCTRL0, 0x02); /* unbegrenzte Paketlaenge */

    size_t left = WAKEUP_BYTES;
    bool request_queued = false;
    fifo_write(wake, 60);
    left -= 60;
    strobe(STROBE_STX);

    uint32_t start = furi_get_tick();
    RadioResult result = RadioHardware;
    uint8_t last_percent = 0;
    while(furi_get_tick() - start < 3000) {
        if(*abort) {
            result = RadioAborted;
            break;
        }
        uint8_t txbytes = status_read_stable(STAT_TXBYTES);
        if((txbytes & 0x80) ||
           (status_read_stable(STAT_MARCSTATE) & 0x1F) == MARC_TX_UNDERFLOW) {
            /* FIFO leer: Ende der Sendung, wenn die Abfrage drin war */
            if(request_queued) result = RadioOk;
            break;
        }
        size_t space = FIFO_SIZE - (txbytes & 0x7F);
        if(left) {
            size_t n = MIN(MIN(space, left), (size_t)FIFO_SIZE);
            if(n >= 16 || n == left) {
                fifo_write(wake, n);
                left -= n;
            }
        } else if(!request_queued && space >= RADIAN_REQUEST_LEN) {
            fifo_write(request, RADIAN_REQUEST_LEN);
            request_queued = true;
        }
        uint8_t percent = 100 - (left * 100) / WAKEUP_BYTES;
        if(percent >= last_percent + 5) {
            last_percent = percent;
            progress(ctx, RadioPhaseWakeup, percent);
        }
        /* Nach der Abfrage enger pollen, die Antwort kommt nach ca. 43 ms */
        furi_delay_ms(request_queued ? 2 : 5);
    }
    go_idle();
    strobe(STROBE_SFTX);
    return result;
}

static void rx_start(uint8_t sync1, uint8_t sync0, uint8_t mdmcfg4, uint8_t pktctrl0) {
    go_idle();
    strobe(STROBE_SFRX);
    reg_write(REG_SYNC1, sync1);
    reg_write(REG_SYNC0, sync0);
    reg_write(REG_MDMCFG4, mdmcfg4);
    reg_write(REG_MDMCFG2, 0x02); /* 2-FSK, 16/16 Sync-Bits */
    reg_write(REG_PKTCTRL0, pktctrl0);
    reg_write(REG_PKTLEN, 1);
    strobe(STROBE_SRX);
}

static bool rx_wait_byte(uint32_t timeout_ms, const volatile bool* abort) {
    uint32_t start = furi_get_tick();
    while(furi_get_tick() - start < timeout_ms) {
        if(*abort) return false;
        if(status_read_stable(STAT_RXBYTES) & 0x7F) return true;
        furi_delay_ms(1);
    }
    return false;
}

/* Zwei Stufen: erst das 0101..0000-Muster mit 2,4 kbps finden, dann mit 9,6 kbps
 * auf den Frame-Anfang (1111 0000) synchronisieren und Rohdaten mitschreiben. */
static bool radio_receive(
    uint8_t* raw,
    size_t raw_len,
    uint32_t sync_timeout_ms,
    const volatile bool* abort,
    RadioReading* out) {
    rx_start(0x55, 0x50, MDMCFG4_2K4, 0x00);
    if(!rx_wait_byte(sync_timeout_ms, abort)) return false;

    rx_start(0xFF, 0xF0, MDMCFG4_9K6, 0x02);
    if(!rx_wait_byte(100, abort)) return false;

    int8_t freqest = (int8_t)status_read(STAT_FREQEST);
    int8_t rssi = (int8_t)status_read(STAT_RSSI);
    out->freq_error_hz = (int32_t)freqest * 1587; /* 26 MHz / 2^14 */
    out->rssi_dbm = rssi / 2 - 74;

    size_t got = 0;
    uint32_t start = furi_get_tick();
    while(got < raw_len) {
        /* 9,6 kbps = 0,83 ms pro Byte, plus Reserve */
        if(*abort || furi_get_tick() - start > raw_len + 100) return false;
        uint8_t rxbytes = status_read_stable(STAT_RXBYTES);
        if(rxbytes & 0x80) {
            FURI_LOG_W(TAG, "RX-Ueberlauf bei %u", (unsigned)got);
            return false;
        }
        size_t n = rxbytes & 0x7F;
        /* Errata: FIFO waehrend des Empfangs nie ganz leeren */
        if(n > 1) {
            n = MIN(n - 1, raw_len - got);
            fifo_read(raw + got, n);
            got += n;
        }
        furi_delay_ms(5);
    }
    return true;
}

RadioResult radio_read_meter(
    uint32_t frequency,
    uint8_t year,
    uint32_t serial,
    const volatile bool* abort,
    RadioProgress progress,
    void* ctx,
    RadioReading* out) {
    memset(out, 0, sizeof(*out));
    if(frequency < EVERBLU_FREQ_MIN || frequency > EVERBLU_FREQ_MAX ||
       !furi_hal_subghz_is_frequency_valid(frequency) ||
       !furi_hal_region_is_frequency_allowed(frequency))
        return RadioTxForbidden;

    uint8_t request[RADIAN_REQUEST_LEN];
    radian_build_request(request, year, serial);

    const size_t raw_len = RADIAN_RAW_LEN(RADIAN_DATA_LEN);
    uint8_t* raw = malloc(raw_len);
    furi_hal_power_suppress_charge_enter();

    RadioResult result = RadioHardware;
    do {
        if(!radio_setup(frequency)) break;
        progress(ctx, RadioPhaseWakeup, 0);
        result = radio_transmit(request, abort, progress, ctx);
        if(result != RadioOk) break;

        progress(ctx, RadioPhaseWaitAck, 0);
        bool ack = radio_receive(raw, RADIAN_RAW_LEN(RADIAN_ACK_LEN), 150, abort, out);

        progress(ctx, RadioPhaseWaitData, 0);
        bool data = radio_receive(raw, raw_len, 1000, abort, out);
        if(*abort) {
            result = RadioAborted;
        } else if(!data) {
            result = ack ? RadioAckOnly : RadioNoReply;
        } else {
            uint8_t frame[200];
            size_t len = radian_decode(raw, raw_len, frame, sizeof(frame));
            FURI_LOG_I(TAG, "%u Bytes, RSSI %d", (unsigned)len, out->rssi_dbm);
            switch(radian_parse(frame, len, year, serial, &out->reading)) {
            case RadianParseOk:
                result = RadioOk;
                break;
            case RadianParseWrongMeter:
                result = RadioWrongMeter;
                break;
            default:
                result = RadioCrc;
            }
        }
    } while(false);

    go_idle();
    strobe(STROBE_SFRX); /* loest auch einen RX-Ueberlauf */
    furi_hal_subghz_sleep();
    furi_hal_power_suppress_charge_exit();
    free(raw);
    return result;
}
