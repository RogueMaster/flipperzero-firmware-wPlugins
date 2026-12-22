#include "ghost_nrf24.h"
#include <string.h>

static void nrf_cmd_only(ghost_nrf24_t* dev, uint8_t cmd) {
    uint8_t rx = 0;
    dev->hal.spi_xfer(dev->hal.ctx, &cmd, &rx, 1u);
}

uint8_t ghost_nrf24_read_reg(ghost_nrf24_t* dev, uint8_t reg) {
    uint8_t tx[2] = {(uint8_t)(NRF24_CMD_R_REGISTER | (reg & 0x1Fu)), NRF24_CMD_NOP};
    uint8_t rx[2] = {0, 0};
    dev->hal.spi_xfer(dev->hal.ctx, tx, rx, 2u);
    return rx[1];
}

void ghost_nrf24_write_reg(ghost_nrf24_t* dev, uint8_t reg, uint8_t val) {
    uint8_t tx[2] = {(uint8_t)(NRF24_CMD_W_REGISTER | (reg & 0x1Fu)), val};
    uint8_t rx[2] = {0, 0};
    dev->hal.spi_xfer(dev->hal.ctx, tx, rx, 2u);
}

void ghost_nrf24_read_reg_buf(ghost_nrf24_t* dev, uint8_t reg, uint8_t* buf, size_t len) {
    uint8_t tx[33];
    uint8_t rx[33];
    if(len > 32u) len = 32u;
    tx[0] = (uint8_t)(NRF24_CMD_R_REGISTER | (reg & 0x1Fu));
    memset(tx + 1, NRF24_CMD_NOP, len);
    dev->hal.spi_xfer(dev->hal.ctx, tx, rx, len + 1u);
    memcpy(buf, rx + 1, len);
}

void ghost_nrf24_write_reg_buf(ghost_nrf24_t* dev, uint8_t reg, const uint8_t* buf, size_t len) {
    uint8_t tx[33];
    uint8_t rx[33];
    if(len > 32u) len = 32u;
    tx[0] = (uint8_t)(NRF24_CMD_W_REGISTER | (reg & 0x1Fu));
    memcpy(tx + 1, buf, len);
    dev->hal.spi_xfer(dev->hal.ctx, tx, rx, len + 1u);
}

void ghost_nrf24_bind(ghost_nrf24_t* dev, const ghost_nrf24_hal_t* hal) {
    memset(dev, 0, sizeof(*dev));
    dev->hal = *hal;
}

static uint8_t encode_rf_setup(ghost_data_rate_t rate, ghost_tx_power_t pwr) {
    uint8_t v = (uint8_t)(((uint8_t)pwr & 0x03u) << 1);
    if(rate == GHOST_RATE_2MBPS) {
        v |= (1u << 3); /* RF_DR_HIGH */
    } else if(rate == GHOST_RATE_250KBPS) {
        v |= (1u << 5); /* RF_DR_LOW */
    }
    return v;
}

bool ghost_nrf24_init(
    ghost_nrf24_t* dev,
    const uint8_t addr[5],
    uint8_t channel,
    ghost_data_rate_t rate,
    ghost_tx_power_t pwr) {
    dev->hal.set_ce(dev->hal.ctx, false);
    dev->hal.delay_us(dev->hal.ctx, 5000u); /* Power-on settle */

    uint8_t st = ghost_nrf24_read_reg(dev, NRF24_REG_STATUS);
    if(st == 0x00u || st == 0xFFu) {
        dev->initialized = false;
        return false;
    }

    dev->channel = channel;
    dev->data_rate = rate;
    dev->tx_power = pwr;
    dev->auto_ack = true;
    memcpy(dev->addr, addr, 5u);

    /* 2-byte CRC, PWR_UP, Standby-I */
    ghost_nrf24_write_reg(
        dev, NRF24_REG_CONFIG, NRF24_CFG_EN_CRC | NRF24_CFG_CRCO_2B | NRF24_CFG_PWR_UP);
    dev->hal.delay_us(dev->hal.ctx, 2000u); /* Tpd2stby (1.5 ms) */

    ghost_nrf24_write_reg(dev, NRF24_REG_EN_AA, 0x01u); /* Auto-ACK on pipe 0 */
    ghost_nrf24_write_reg(dev, NRF24_REG_EN_RXADDR, 0x01u); /* Enable pipe 0 */
    ghost_nrf24_write_reg(dev, NRF24_REG_SETUP_AW, 0x03u); /* 5-byte address width */
    ghost_nrf24_write_reg(
        dev, NRF24_REG_SETUP_RETR, 0x02u); /* 250us ARD, 2 retries (fast FHSS sweep) */
    ghost_nrf24_write_reg(dev, NRF24_REG_RF_CH, (uint8_t)(channel & 0x7Fu));
    ghost_nrf24_write_reg(dev, NRF24_REG_RF_SETUP, encode_rf_setup(rate, pwr));
    ghost_nrf24_write_reg(dev, NRF24_REG_DYNPD, 0x00u);
    ghost_nrf24_write_reg(
        dev, NRF24_REG_FEATURE, 0x01u); /* Enable EN_DYN_ACK for W_TX_PAYLOAD_NOACK */
    ghost_nrf24_write_reg(dev, NRF24_REG_RX_PW_P0, GHOST_FRAME_SIZE);

    ghost_nrf24_write_reg_buf(dev, NRF24_REG_RX_ADDR_P0, addr, 5u);
    ghost_nrf24_write_reg_buf(dev, NRF24_REG_TX_ADDR, addr, 5u);

    /* Clear flags and FIFOs */
    ghost_nrf24_write_reg(
        dev, NRF24_REG_STATUS, NRF24_STATUS_RX_DR | NRF24_STATUS_TX_DS | NRF24_STATUS_MAX_RT);
    ghost_nrf24_flush_tx(dev);
    ghost_nrf24_flush_rx(dev);

    /* Verify RF_CH stuck */
    if(ghost_nrf24_read_reg(dev, NRF24_REG_RF_CH) != (channel & 0x7Fu)) {
        dev->initialized = false;
        return false;
    }

    dev->initialized = true;
    ghost_nrf24_start_rx(dev);
    return true;
}

void ghost_nrf24_set_channel(ghost_nrf24_t* dev, uint8_t ch) {
    ch &= 0x7Fu;
    dev->channel = ch;
    ghost_nrf24_write_reg(dev, NRF24_REG_RF_CH, ch);
}

void ghost_nrf24_set_tx_power(ghost_nrf24_t* dev, ghost_tx_power_t pwr) {
    dev->tx_power = pwr;
    ghost_nrf24_write_reg(dev, NRF24_REG_RF_SETUP, encode_rf_setup(dev->data_rate, pwr));
}

void ghost_nrf24_set_address(ghost_nrf24_t* dev, const uint8_t addr[5]) {
    memcpy(dev->addr, addr, 5u);
    ghost_nrf24_stop_rx(dev);
    ghost_nrf24_write_reg_buf(dev, NRF24_REG_RX_ADDR_P0, addr, 5u);
    ghost_nrf24_write_reg_buf(dev, NRF24_REG_TX_ADDR, addr, 5u);
}

void ghost_nrf24_set_auto_ack(ghost_nrf24_t* dev, bool enable) {
    dev->auto_ack = enable;
    ghost_nrf24_write_reg(dev, NRF24_REG_EN_AA, enable ? 0x01u : 0x00u);
}

void ghost_nrf24_flush_rx(ghost_nrf24_t* dev) {
    nrf_cmd_only(dev, NRF24_CMD_FLUSH_RX);
}

void ghost_nrf24_flush_tx(ghost_nrf24_t* dev) {
    nrf_cmd_only(dev, NRF24_CMD_FLUSH_TX);
}

void ghost_nrf24_start_rx(ghost_nrf24_t* dev) {
    ghost_nrf24_write_reg(
        dev,
        NRF24_REG_CONFIG,
        NRF24_CFG_EN_CRC | NRF24_CFG_CRCO_2B | NRF24_CFG_PWR_UP | NRF24_CFG_PRIM_RX);
    dev->hal.set_ce(dev->hal.ctx, true);
    dev->hal.delay_us(dev->hal.ctx, 135u); /* Tstby2a */
}

void ghost_nrf24_stop_rx(ghost_nrf24_t* dev) {
    dev->hal.set_ce(dev->hal.ctx, false);
}

bool ghost_nrf24_tx_packet(ghost_nrf24_t* dev, const uint8_t data[GHOST_FRAME_SIZE], bool wait_ack) {
    dev->hal.set_ce(dev->hal.ctx, false);
    ghost_nrf24_write_reg(
        dev, NRF24_REG_CONFIG, NRF24_CFG_EN_CRC | NRF24_CFG_CRCO_2B | NRF24_CFG_PWR_UP);
    ghost_nrf24_write_reg(dev, NRF24_REG_STATUS, NRF24_STATUS_TX_DS | NRF24_STATUS_MAX_RT);
    ghost_nrf24_flush_tx(dev);

    uint8_t tx[GHOST_FRAME_SIZE + 1u];
    uint8_t rx[GHOST_FRAME_SIZE + 1u];
    tx[0] = wait_ack ? NRF24_CMD_W_TX_PAYLOAD : NRF24_CMD_W_TX_PAYLOAD_NOACK;
    memcpy(tx + 1, data, GHOST_FRAME_SIZE);
    dev->hal.spi_xfer(dev->hal.ctx, tx, rx, GHOST_FRAME_SIZE + 1u);

    /* Pulse CE >= 15us to fire transmission */
    dev->hal.set_ce(dev->hal.ctx, true);
    dev->hal.delay_us(dev->hal.ctx, 20u);
    dev->hal.set_ce(dev->hal.ctx, false);

    uint32_t start = dev->hal.millis(dev->hal.ctx);
    bool ok = false;
    while((uint32_t)(dev->hal.millis(dev->hal.ctx) - start) < 6u) {
        uint8_t st = ghost_nrf24_read_reg(dev, NRF24_REG_STATUS);
        if(st & NRF24_STATUS_TX_DS) {
            ghost_nrf24_write_reg(dev, NRF24_REG_STATUS, NRF24_STATUS_TX_DS);
            ok = true;
            break;
        }
        if(st & NRF24_STATUS_MAX_RT) {
            ghost_nrf24_write_reg(dev, NRF24_REG_STATUS, NRF24_STATUS_MAX_RT);
            ghost_nrf24_flush_tx(dev);
            ok = false;
            break;
        }
        dev->hal.delay_us(dev->hal.ctx, 100u);
    }
    return ok;
}

bool ghost_nrf24_rx_available(ghost_nrf24_t* dev) {
    uint8_t fifo = ghost_nrf24_read_reg(dev, NRF24_REG_FIFO_STATUS);
    return (fifo & NRF24_FIFO_RX_EMPTY) == 0u;
}

bool ghost_nrf24_read_rx(ghost_nrf24_t* dev, uint8_t out_data[GHOST_FRAME_SIZE]) {
    if(!ghost_nrf24_rx_available(dev)) return false;

    uint8_t tx[GHOST_FRAME_SIZE + 1u];
    uint8_t rx[GHOST_FRAME_SIZE + 1u];
    tx[0] = NRF24_CMD_R_RX_PAYLOAD;
    memset(tx + 1, NRF24_CMD_NOP, GHOST_FRAME_SIZE);
    dev->hal.spi_xfer(dev->hal.ctx, tx, rx, GHOST_FRAME_SIZE + 1u);
    memcpy(out_data, rx + 1, GHOST_FRAME_SIZE);

    ghost_nrf24_write_reg(dev, NRF24_REG_STATUS, NRF24_STATUS_RX_DR);
    return true;
}

bool ghost_nrf24_sample_rpd(ghost_nrf24_t* dev, uint8_t ch) {
    dev->hal.set_ce(dev->hal.ctx, false);
    ghost_nrf24_write_reg(dev, NRF24_REG_RF_CH, (uint8_t)(ch & 0x7Fu));
    ghost_nrf24_write_reg(dev, NRF24_REG_CONFIG, NRF24_CFG_PWR_UP | NRF24_CFG_PRIM_RX);
    dev->hal.set_ce(dev->hal.ctx, true);
    dev->hal.delay_us(dev->hal.ctx, 200u); /* 130us PLL + >=40us RPD latch */
    bool hit = (ghost_nrf24_read_reg(dev, NRF24_REG_RPD) & 0x01u) != 0u;
    dev->hal.set_ce(dev->hal.ctx, false);
    return hit;
}

void ghost_nrf24_scan_channels(
    ghost_nrf24_t* dev,
    const uint8_t* channels,
    size_t count,
    uint8_t samples_per_ch,
    uint8_t* out_hits) {
    uint8_t saved_ch = dev->channel;
    for(size_t i = 0; i < count; i++) {
        uint8_t hits = 0u;
        for(uint8_t s = 0; s < samples_per_ch; s++) {
            if(ghost_nrf24_sample_rpd(dev, channels[i])) hits++;
        }
        out_hits[i] = hits;
    }
    ghost_nrf24_set_channel(dev, saved_ch);
    ghost_nrf24_start_rx(dev);
}

bool ghost_nrf24_self_test(ghost_nrf24_t* dev, ghost_hw_selftest_t* out_report) {
    memset(out_report, 0, sizeof(*out_report));
    dev->hal.set_ce(dev->hal.ctx, false);

    uint8_t st = ghost_nrf24_read_reg(dev, NRF24_REG_STATUS);
    out_report->status_byte = st;
    out_report->spi_alive = (st != 0x00u && st != 0xFFu);
    if(!out_report->spi_alive) {
        return false;
    }

    uint8_t saved_ch = ghost_nrf24_read_reg(dev, NRF24_REG_RF_CH);
    uint8_t saved_addr[5];
    ghost_nrf24_read_reg_buf(dev, NRF24_REG_TX_ADDR, saved_addr, 5u);

    /* Test RF_CH register readback */
    ghost_nrf24_write_reg(dev, NRF24_REG_RF_CH, 0x2Au);
    bool r1 = (ghost_nrf24_read_reg(dev, NRF24_REG_RF_CH) == 0x2Au);
    ghost_nrf24_write_reg(dev, NRF24_REG_RF_CH, 0x4Cu);
    bool r2 = (ghost_nrf24_read_reg(dev, NRF24_REG_RF_CH) == 0x4Cu);
    out_report->reg_rw_ok = (r1 && r2);

    /* Test 5-byte TX_ADDR write/readback */
    const uint8_t probe[5] = {'G', 'H', 'O', 'S', 'T'};
    uint8_t readback[5] = {0};
    ghost_nrf24_write_reg_buf(dev, NRF24_REG_TX_ADDR, probe, 5u);
    ghost_nrf24_read_reg_buf(dev, NRF24_REG_TX_ADDR, readback, 5u);
    out_report->addr_rw_ok = (memcmp(probe, readback, 5u) == 0);

    /* Test PWR_UP bit */
    ghost_nrf24_write_reg(
        dev, NRF24_REG_CONFIG, NRF24_CFG_EN_CRC | NRF24_CFG_CRCO_2B | NRF24_CFG_PWR_UP);
    dev->hal.delay_us(dev->hal.ctx, 2000u);
    uint8_t cfg = ghost_nrf24_read_reg(dev, NRF24_REG_CONFIG);
    out_report->config_byte = cfg;
    out_report->pwr_up_ok = ((cfg & NRF24_CFG_PWR_UP) != 0u);

    /* Quick ISM RPD sweep across 2..80 (step 2 -> 40 channels, ~8ms total) */
    uint8_t hits = 0u;
    for(uint8_t ch = GHOST_ISM_MIN_CH; ch <= GHOST_ISM_MAX_CH; ch = (uint8_t)(ch + 2u)) {
        if(ghost_nrf24_sample_rpd(dev, ch)) hits++;
    }
    out_report->rpd_hits_ism = hits;

    /* Restore */
    ghost_nrf24_write_reg_buf(dev, NRF24_REG_TX_ADDR, saved_addr, 5u);
    ghost_nrf24_write_reg(dev, NRF24_REG_RF_CH, saved_ch);
    if(dev->initialized) {
        ghost_nrf24_start_rx(dev);
    }

    return out_report->spi_alive && out_report->reg_rw_ok && out_report->addr_rw_ok &&
           out_report->pwr_up_ok;
}
