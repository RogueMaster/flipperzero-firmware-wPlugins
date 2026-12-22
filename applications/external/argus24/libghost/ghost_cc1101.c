#include "ghost_cc1101.h"
#include <string.h>

static uint8_t cc_strobe(ghost_cc1101_t* dev, uint8_t cmd) {
    uint8_t rx = 0;
    dev->hal.spi_xfer(dev->hal.ctx, &cmd, &rx, 1u);
    return rx;
}

static uint8_t cc_read_reg(ghost_cc1101_t* dev, uint8_t addr, bool status_reg) {
    uint8_t tx[2] = { (uint8_t)(addr | (status_reg ? 0xC0u : 0x80u)), 0x00u };
    uint8_t rx[2] = { 0, 0 };
    dev->hal.spi_xfer(dev->hal.ctx, tx, rx, 2u);
    return rx[1];
}

static void cc_write_reg(ghost_cc1101_t* dev, uint8_t addr, uint8_t val) {
    uint8_t tx[2] = { (uint8_t)(addr & 0x3Fu), val };
    uint8_t rx[2] = { 0, 0 };
    dev->hal.spi_xfer(dev->hal.ctx, tx, rx, 2u);
}

static void cc_write_burst(ghost_cc1101_t* dev, uint8_t addr, const uint8_t* data, size_t len) {
    uint8_t tx[36];
    uint8_t rx[36];
    if(len > 35u) len = 35u;
    tx[0] = (uint8_t)((addr & 0x3Fu) | 0x40u);
    memcpy(tx + 1, data, len);
    dev->hal.spi_xfer(dev->hal.ctx, tx, rx, len + 1u);
}

static void cc_read_burst(ghost_cc1101_t* dev, uint8_t addr, uint8_t* data, size_t len) {
    uint8_t tx[36];
    uint8_t rx[36];
    if(len > 35u) len = 35u;
    tx[0] = (uint8_t)((addr & 0x3Fu) | 0xC0u);
    memset(tx + 1, 0x00, len);
    dev->hal.spi_xfer(dev->hal.ctx, tx, rx, len + 1u);
    memcpy(data, rx + 1, len);
}

uint32_t ghost_cc1101_band_center_hz(ghost_subghz_band_t band) {
    switch(band) {
        case GHOST_SUB_315: return 315000000u;
        case GHOST_SUB_433: return 433920000u;
        case GHOST_SUB_868: return 868350000u;
        case GHOST_SUB_915: return 915000000u;
        default:            return 433920000u;
    }
}

const char* ghost_cc1101_band_name(ghost_subghz_band_t band) {
    switch(band) {
        case GHOST_SUB_315: return "315 MHz";
        case GHOST_SUB_433: return "433.92M";
        case GHOST_SUB_868: return "868.35M";
        case GHOST_SUB_915: return "915 MHz";
        default:            return "433.92M";
    }
}

void ghost_cc1101_bind(ghost_cc1101_t* dev, const ghost_cc1101_hal_t* hal) {
    memset(dev, 0, sizeof(*dev));
    dev->hal = *hal;
}

bool ghost_cc1101_probe(ghost_cc1101_t* dev) {
    cc_strobe(dev, CC1101_CMD_SRES);
    dev->hal.delay_us(dev->hal.ctx, 2000u);
    dev->partnum = cc_read_reg(dev, CC1101_STAT_PARTNUM, true);
    dev->version = cc_read_reg(dev, CC1101_STAT_VERSION, true);
    /* Genuine TI CC1101 reports PARTNUM=0x00 and VERSION=0x14 (or 0x04 on older silicon) */
    dev->present = (dev->partnum == 0x00u && (dev->version == 0x14u || dev->version == 0x04u));
    return dev->present;
}

void ghost_cc1101_set_freq_hz(ghost_cc1101_t* dev, uint32_t freq_hz) {
    /* FREQ = freq_hz * 2^16 / 26,000,000 (standard 26 MHz CC1101 crystal) */
    uint64_t fword = (((uint64_t)freq_hz) << 16) / 26000000ULL;
    dev->freq_hz = freq_hz;
    cc_strobe(dev, CC1101_CMD_SIDLE);
    cc_write_reg(dev, 0x0Du, (uint8_t)((fword >> 16) & 0xFFu)); /* FREQ2 */
    cc_write_reg(dev, 0x0Eu, (uint8_t)((fword >> 8) & 0xFFu));  /* FREQ1 */
    cc_write_reg(dev, 0x0Fu, (uint8_t)(fword & 0xFFu));         /* FREQ0 */
    cc_strobe(dev, CC1101_CMD_SCAL);
    dev->hal.delay_us(dev->hal.ctx, 900u);
}

bool ghost_cc1101_init(ghost_cc1101_t* dev, ghost_subghz_band_t band, uint16_t sync_word) {
    if(!ghost_cc1101_probe(dev)) return false;

    dev->band = band;
    cc_strobe(dev, CC1101_CMD_SIDLE);

    /* 38.4 kbps 2-GFSK, fixed 32-byte packet length, hardware whitening + CRC-16 */
    cc_write_reg(dev, 0x04u, (uint8_t)((sync_word >> 8) & 0xFFu)); /* SYNC1 */
    cc_write_reg(dev, 0x05u, (uint8_t)(sync_word & 0xFFu));        /* SYNC0 */
    cc_write_reg(dev, 0x06u, GHOST_FRAME_SIZE);                    /* PKTLEN = 32 */
    cc_write_reg(dev, 0x07u, 0x04u);                               /* PKTCTRL1: append status */
    cc_write_reg(dev, 0x08u, 0x44u);                               /* PKTCTRL0: whitening + CRC + fixed len */
    cc_write_reg(dev, 0x0Bu, 0x06u);                               /* FSCTRL1 */
    cc_write_reg(dev, 0x10u, 0xCAu);                               /* MDMCFG4: ~100 kHz RX BW, 38.4 kbps */
    cc_write_reg(dev, 0x11u, 0x83u);                               /* MDMCFG3 */
    cc_write_reg(dev, 0x12u, 0x13u);                               /* MDMCFG2: 2-GFSK, 30/32 sync */
    cc_write_reg(dev, 0x13u, 0x22u);                               /* MDMCFG1 */
    cc_write_reg(dev, 0x15u, 0x35u);                               /* DEVIATN */
    cc_write_reg(dev, 0x18u, 0x18u);                               /* MCSM0: auto-cal IDLE->RX/TX */
    cc_write_reg(dev, 0x19u, 0x16u);                               /* FOCCFG */
    cc_write_reg(dev, 0x1Bu, 0x43u);                               /* AGCCTRL2 */
    cc_write_reg(dev, 0x21u, 0x56u);                               /* FREND1 */
    cc_write_reg(dev, 0x22u, 0x10u);                               /* FREND0 */
    cc_write_reg(dev, 0x3Eu, 0xC0u);                               /* PATABLE[0] = +10 dBm max */

    ghost_cc1101_set_freq_hz(dev, ghost_cc1101_band_center_hz(band));
    ghost_cc1101_start_rx(dev);
    return true;
}

static int16_t raw_rssi_to_dbm(uint8_t raw) {
    /* TI CC1101 datasheet section 17.3: RSSI_offset = 74 dB */
    int16_t signed_val = (raw >= 128u) ? (int16_t)((int16_t)raw - 256) : (int16_t)raw;
    return (int16_t)((signed_val / 2) - 74);
}

int16_t ghost_cc1101_read_rssi_dbm(ghost_cc1101_t* dev) {
    uint8_t raw = cc_read_reg(dev, CC1101_STAT_RSSI, true);
    return raw_rssi_to_dbm(raw);
}

void ghost_cc1101_scan_band(ghost_cc1101_t* dev, ghost_subghz_band_t band, ghost_subghz_scan_t* out) {
    memset(out, 0, sizeof(*out));
    uint32_t saved_freq = dev->freq_hz ? dev->freq_hz : ghost_cc1101_band_center_hz(band);
    uint32_t center = ghost_cc1101_band_center_hz(band);
    out->center_hz = center;
    out->peak_hz   = center;
    out->peak_dbm  = -128;

    /* 16 channels across center - 750 kHz .. center + 750 kHz (100 kHz steps) */
    uint32_t start_hz = center - 750000u;
    for(uint8_t i = 0; i < 16u; i++) {
        uint32_t f = start_hz + (uint32_t)i * 100000u;
        ghost_cc1101_set_freq_hz(dev, f);
        cc_strobe(dev, CC1101_CMD_SRX);
        dev->hal.delay_us(dev->hal.ctx, 1200u);
        int16_t dbm = ghost_cc1101_read_rssi_dbm(dev);
        out->bin_dbm[i] = dbm;
        if(dbm > out->peak_dbm) {
            out->peak_dbm = dbm;
            out->peak_hz  = f;
        }
    }

    ghost_cc1101_set_freq_hz(dev, saved_freq);
    ghost_cc1101_start_rx(dev);
}

void ghost_cc1101_start_rx(ghost_cc1101_t* dev) {
    cc_strobe(dev, CC1101_CMD_SIDLE);
    cc_strobe(dev, CC1101_CMD_SFRX);
    cc_strobe(dev, CC1101_CMD_SRX);
}

bool ghost_cc1101_tx_frame(ghost_cc1101_t* dev, const uint8_t wire[GHOST_FRAME_SIZE]) {
    if(!dev->present) return false;
    cc_strobe(dev, CC1101_CMD_SIDLE);
    cc_strobe(dev, CC1101_CMD_SFTX);
    cc_write_burst(dev, CC1101_REG_FIFO, wire, GHOST_FRAME_SIZE);
    cc_strobe(dev, CC1101_CMD_STX);

    uint32_t start = dev->hal.millis(dev->hal.ctx);
    bool done = false;
    while((uint32_t)(dev->hal.millis(dev->hal.ctx) - start) < 40u) {
        uint8_t st = cc_read_reg(dev, CC1101_STAT_MARCSTATE, true) & 0x1Fu;
        if(st == 0x01u) { /* Returned to IDLE after TX complete */
            done = true;
            break;
        }
        dev->hal.delay_us(dev->hal.ctx, 500u);
    }
    ghost_cc1101_start_rx(dev);
    return done;
}

bool ghost_cc1101_rx_frame(ghost_cc1101_t* dev, uint8_t out_wire[GHOST_FRAME_SIZE], int16_t* out_rssi_dbm) {
    if(!dev->present) return false;
    uint8_t rxbytes = cc_read_reg(dev, CC1101_STAT_RXBYTES, true);
    if(rxbytes & 0x80u) {
        /* RX FIFO overflow -> flush & restart */
        ghost_cc1101_start_rx(dev);
        return false;
    }
    /* Fixed 32-byte payload + 2 appended status bytes (RSSI + LQI/CRC_OK) */
    if((rxbytes & 0x7Fu) < (GHOST_FRAME_SIZE + 2u)) return false;

    uint8_t buf[GHOST_FRAME_SIZE + 2u];
    memset(buf, 0, sizeof(buf));
    cc_read_burst(dev, CC1101_REG_FIFO, buf, GHOST_FRAME_SIZE + 2u);
    bool crc_ok = (buf[GHOST_FRAME_SIZE + 1u] & 0x80u) != 0u;
    if(out_rssi_dbm) *out_rssi_dbm = raw_rssi_to_dbm(buf[GHOST_FRAME_SIZE]);
    ghost_cc1101_start_rx(dev);

    if(!crc_ok) return false;
    memcpy(out_wire, buf, GHOST_FRAME_SIZE);
    return true;
}
