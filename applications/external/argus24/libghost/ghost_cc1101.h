#ifndef GHOST_CC1101_H
#define GHOST_CC1101_H

/*
 * Portable TI CC1101 Sub-GHz (300-928 MHz) SPI driver for Argus Dual-Band mode.
 *
 * Allows Cardputer ADV and Cardputer Zero (when equipped with an external CC1101
 * board sharing the SPI bus) to:
 *   - Auto-detect CC1101 silicon (PARTNUM == 0x00, VERSION == 0x14 or 0x04)
 *   - Scan 315 / 433.92 / 868.35 / 915 MHz ISM bands with true calibrated dBm RSSI
 *   - Transmit & receive standard 32-byte ChaCha20+SipHash Argus frames over long-range GFSK
 */

#include "ghost_config.h"

#ifdef __cplusplus
extern "C" {
#endif

/* CC1101 SPI command strobes */
#define CC1101_CMD_SRES    0x30u
#define CC1101_CMD_SFSTXON 0x31u
#define CC1101_CMD_SXOFF   0x32u
#define CC1101_CMD_SCAL    0x33u
#define CC1101_CMD_SRX     0x34u
#define CC1101_CMD_STX     0x35u
#define CC1101_CMD_SIDLE   0x36u
#define CC1101_CMD_SFRX    0x3Au
#define CC1101_CMD_SFTX    0x3Bu
#define CC1101_CMD_SNOP    0x3Du

/* CC1101 status registers (must be read with burst bit 0xC0) */
#define CC1101_STAT_PARTNUM   0x30u
#define CC1101_STAT_VERSION   0x31u
#define CC1101_STAT_RSSI      0x34u
#define CC1101_STAT_MARCSTATE 0x35u
#define CC1101_STAT_TXBYTES   0x3Au
#define CC1101_STAT_RXBYTES   0x3Bu

/* CC1101 FIFO */
#define CC1101_REG_FIFO 0x3Fu

/* Sub-GHz worldwide ISM bands */
typedef enum {
    GHOST_SUB_315 = 0, /* 315.00 MHz */
    GHOST_SUB_433 = 1, /* 433.92 MHz */
    GHOST_SUB_868 = 2, /* 868.35 MHz */
    GHOST_SUB_915 = 3, /* 915.00 MHz */
    GHOST_SUB_BAND_COUNT = 4
} ghost_subghz_band_t;

typedef struct {
    void (*spi_xfer)(void* ctx, const uint8_t* tx, uint8_t* rx, size_t len);
    void (*delay_us)(void* ctx, uint32_t us);
    uint32_t (*millis)(void* ctx);
    void* ctx;
} ghost_cc1101_hal_t;

typedef struct {
    ghost_cc1101_hal_t hal;
    bool present;
    uint8_t partnum;
    uint8_t version;
    uint32_t freq_hz;
    ghost_subghz_band_t band;
} ghost_cc1101_t;

typedef struct {
    uint32_t center_hz;
    uint32_t peak_hz;
    int16_t peak_dbm;
    int16_t bin_dbm[16]; /* 16 channels across +/- 800 kHz (100 kHz steps) */
} ghost_subghz_scan_t;

void ghost_cc1101_bind(ghost_cc1101_t* dev, const ghost_cc1101_hal_t* hal);
bool ghost_cc1101_probe(ghost_cc1101_t* dev);
bool ghost_cc1101_init(ghost_cc1101_t* dev, ghost_subghz_band_t band, uint16_t sync_word);

uint32_t ghost_cc1101_band_center_hz(ghost_subghz_band_t band);
const char* ghost_cc1101_band_name(ghost_subghz_band_t band);

void ghost_cc1101_set_freq_hz(ghost_cc1101_t* dev, uint32_t freq_hz);
int16_t ghost_cc1101_read_rssi_dbm(ghost_cc1101_t* dev);
void ghost_cc1101_scan_band(
    ghost_cc1101_t* dev,
    ghost_subghz_band_t band,
    ghost_subghz_scan_t* out);

/* Long-range 32-byte Argus frame TX/RX over Sub-GHz GFSK (38.4 kbps) */
void ghost_cc1101_start_rx(ghost_cc1101_t* dev);
bool ghost_cc1101_tx_frame(ghost_cc1101_t* dev, const uint8_t wire[GHOST_FRAME_SIZE]);
bool ghost_cc1101_rx_frame(
    ghost_cc1101_t* dev,
    uint8_t out_wire[GHOST_FRAME_SIZE],
    int16_t* out_rssi_dbm);

#ifdef __cplusplus
}
#endif

#endif /* GHOST_CC1101_H */
