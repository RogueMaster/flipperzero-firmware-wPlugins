#include "ghost_phantom.h"
#include <string.h>

/* ==================== Save / Restore GhostPager Radio Config ==================== */

void ghost_phantom_save(const ghost_nrf24_t* dev, ghost_radio_snapshot_t* snap) {
    memcpy(snap->addr, dev->addr, 5u);
    snap->channel = dev->channel;
    snap->rate = dev->data_rate;
    snap->power = dev->tx_power;
}

void ghost_phantom_restore(ghost_nrf24_t* dev, const ghost_radio_snapshot_t* snap) {
    ghost_nrf24_init(dev, snap->addr, snap->channel, snap->rate, snap->power);
}

/* ==================== XN297 Emulation (Bayang / Syma / H8 Micro-Drones) ==================== */

/* Standard XN297 whitening sequence */
static const uint8_t k_xn297_scramble[32] = {0xe3, 0xb1, 0x4b, 0xea, 0x85, 0xbc, 0xe5, 0x66,
                                             0x0d, 0xae, 0x8c, 0x88, 0x12, 0x69, 0xee, 0x1f,
                                             0xc7, 0x62, 0x97, 0xd5, 0x0b, 0x79, 0xca, 0xcc,
                                             0x1b, 0x5d, 0x19, 0x10, 0x24, 0xd3, 0xdc, 0x3f};

static uint8_t bitrev8(uint8_t b) {
    b = (uint8_t)(((b & 0xF0u) >> 4) | ((b & 0x0Fu) << 4));
    b = (uint8_t)(((b & 0xCCu) >> 2) | ((b & 0x33u) << 2));
    b = (uint8_t)(((b & 0xAAu) >> 1) | ((b & 0x55u) << 1));
    return b;
}

uint16_t ghost_xn297_crc16(const uint8_t* data, size_t len) {
    uint16_t crc = 0xB5D2u;
    for(size_t i = 0; i < len; i++) {
        crc ^= ((uint16_t)data[i] << 8);
        for(int b = 0; b < 8; b++) {
            if(crc & 0x8000u)
                crc = (uint16_t)((crc << 1) ^ 0x1021u);
            else
                crc = (uint16_t)(crc << 1);
        }
    }
    return crc;
}

void ghost_xn297_build_packet(
    const uint8_t addr[5],
    const uint8_t* payload,
    size_t payload_len,
    uint8_t* out_packet,
    size_t* out_len) {
    if(payload_len > 22u) payload_len = 22u;
    /* XN297 places 5-byte address (reversed & scrambled), payload (bit-reversed & scrambled), + 2B CRC */
    for(size_t i = 0; i < 5u; i++) {
        out_packet[i] = (uint8_t)(addr[4u - i] ^ k_xn297_scramble[i]);
    }
    for(size_t i = 0; i < payload_len; i++) {
        out_packet[5u + i] = (uint8_t)(bitrev8(payload[i]) ^ k_xn297_scramble[5u + i]);
    }
    size_t total_no_crc = 5u + payload_len;
    uint16_t crc = ghost_xn297_crc16(out_packet, total_no_crc);
    /* XOR CRC with standard XN297 final mask for payload length */
    out_packet[total_no_crc] = (uint8_t)((crc >> 8) & 0xFFu);
    out_packet[total_no_crc + 1u] = (uint8_t)(crc & 0xFFu);
    *out_len = total_no_crc + 2u;
}

static bool tx_raw_frame(ghost_nrf24_t* dev, uint8_t ch, const uint8_t* pkt, size_t len) {
    if(len > 32u) len = 32u;
    dev->hal.set_ce(dev->hal.ctx, false);
    ghost_nrf24_write_reg(
        dev, NRF24_REG_CONFIG, NRF24_CFG_PWR_UP); /* CRC OFF for raw XN297/MiLight */
    ghost_nrf24_write_reg(dev, NRF24_REG_EN_AA, 0x00u);
    ghost_nrf24_write_reg(dev, NRF24_REG_RF_CH, (uint8_t)(ch & 0x7Fu));
    ghost_nrf24_write_reg(dev, NRF24_REG_STATUS, NRF24_STATUS_TX_DS | NRF24_STATUS_MAX_RT);
    ghost_nrf24_flush_tx(dev);

    uint8_t tx[33];
    uint8_t rx[33];
    tx[0] = NRF24_CMD_W_TX_PAYLOAD;
    memcpy(tx + 1, pkt, len);
    dev->hal.spi_xfer(dev->hal.ctx, tx, rx, len + 1u);

    dev->hal.set_ce(dev->hal.ctx, true);
    dev->hal.delay_us(dev->hal.ctx, 20u);
    dev->hal.set_ce(dev->hal.ctx, false);

    uint32_t start = dev->hal.millis(dev->hal.ctx);
    while((uint32_t)(dev->hal.millis(dev->hal.ctx) - start) < 4u) {
        uint8_t st = ghost_nrf24_read_reg(dev, NRF24_REG_STATUS);
        if(st & NRF24_STATUS_TX_DS) {
            ghost_nrf24_write_reg(dev, NRF24_REG_STATUS, NRF24_STATUS_TX_DS);
            return true;
        }
        dev->hal.delay_us(dev->hal.ctx, 80u);
    }
    return false;
}

bool ghost_phantom_send_bayang(
    ghost_nrf24_t* dev,
    const ghost_bayang_ctrl_t* ctrl,
    uint8_t hop_step) {
    /* Standard Bayang bind address & 15-byte control payload over XN297 */
    static const uint8_t bind_addr[5] = {0x00, 0x00, 0x00, 0x00, 0x00};
    static const uint8_t preamble_sync[5] = {0x55, 0x0F, 0x71, 0x0C, 0x00};
    static const uint8_t bayang_chs[4] = {0x00, 0x1E, 0x3C, 0x5A};

    uint8_t p[15];
    memset(p, 0, sizeof(p));
    if(ctrl->bind) {
        p[0] = 0xA4u;
        memcpy(p + 1, ctrl->tx_id, 4u);
        memcpy(p + 5, bayang_chs, 4u);
        p[9] = 0x01u;
    } else {
        p[0] = 0xA5u;
        p[1] = 0xFAu;
        p[2] = (uint8_t)((ctrl->flip ? 0x08u : 0x00u) | (ctrl->headless ? 0x02u : 0x00u));
        p[3] = 0x00u;
        p[4] = (uint8_t)((ctrl->roll >> 8) & 0x03u);
        p[5] = (uint8_t)(ctrl->roll & 0xFFu);
        p[6] = (uint8_t)((ctrl->pitch >> 8) & 0x03u);
        p[7] = (uint8_t)(ctrl->pitch & 0xFFu);
        p[8] = (uint8_t)((ctrl->throttle >> 8) & 0x03u);
        p[9] = (uint8_t)(ctrl->throttle & 0xFFu);
        p[10] = (uint8_t)((ctrl->yaw >> 8) & 0x03u);
        p[11] = (uint8_t)(ctrl->yaw & 0xFFu);
        p[12] = ctrl->tx_id[0];
        p[13] = ctrl->tx_id[1];
    }
    uint8_t sum = 0u;
    for(int i = 0; i < 14; i++)
        sum = (uint8_t)(sum + p[i]);
    p[14] = sum;

    /* Configure nRF24 for 1 Mbps + 3-byte sync preamble */
    ghost_nrf24_write_reg(dev, NRF24_REG_SETUP_AW, 0x01u); /* 3-byte address */
    ghost_nrf24_write_reg_buf(dev, NRF24_REG_TX_ADDR, preamble_sync, 3u);
    ghost_nrf24_write_reg(dev, NRF24_REG_RF_SETUP, 0x06u); /* 1 Mbps, 0 dBm */

    uint8_t wire[32];
    size_t wire_len = 0u;
    ghost_xn297_build_packet(bind_addr, p, sizeof(p), wire, &wire_len);

    uint8_t ch = ctrl->bind ? 0x00u : bayang_chs[hop_step & 3u];
    return tx_raw_frame(dev, ch, wire, wire_len);
}

/* ==================== MiLight / MiBoxer RGBW 2.4 GHz Smart Bulbs ==================== */

bool ghost_phantom_send_milight(
    ghost_nrf24_t* dev,
    uint16_t remote_id,
    uint8_t hue,
    uint8_t brightness,
    ghost_milight_cmd_t cmd,
    uint8_t seq) {
    /* Standard MiLight RGBW 2.4GHz channels (2409, 2440, 2471 MHz) & 1 Mbps GFSK */
    static const uint8_t milight_chs[3] = {9u, 40u, 71u};
    static const uint8_t milight_sync[5] = {0x55, 0x55, 0x14, 0x7A, 0x25};

    uint8_t pkt[9];
    pkt[0] = 0xB0u; /* RGBW bulb protocol */
    pkt[1] = (uint8_t)((remote_id >> 8) & 0xFFu);
    pkt[2] = (uint8_t)(remote_id & 0xFFu);
    pkt[3] = hue;
    pkt[4] = (uint8_t)((brightness & 0x1Fu) << 3);
    pkt[5] = (uint8_t)cmd;
    pkt[6] = seq;
    uint16_t crc = ghost_xn297_crc16(pkt, 7u);
    pkt[7] = (uint8_t)((crc >> 8) & 0xFFu);
    pkt[8] = (uint8_t)(crc & 0xFFu);

    ghost_nrf24_write_reg(dev, NRF24_REG_SETUP_AW, 0x03u); /* 5-byte sync */
    ghost_nrf24_write_reg_buf(dev, NRF24_REG_TX_ADDR, milight_sync, 5u);
    ghost_nrf24_write_reg(dev, NRF24_REG_RF_SETUP, 0x06u); /* 1 Mbps, 0 dBm */

    bool any_ok = false;
    for(int i = 0; i < 3; i++) {
        if(tx_raw_frame(dev, milight_chs[i], pkt, sizeof(pkt))) any_ok = true;
    }
    return any_ok;
}

/* ==================== Pseudo-Promiscuous 2.4 GHz Raw Sniffer ==================== */

void ghost_phantom_sniffer_enter(
    ghost_nrf24_t* dev,
    uint8_t channel,
    ghost_data_rate_t rate,
    bool sync_55) {
    dev->hal.set_ce(dev->hal.ctx, false);
    /* Classic 2-byte preamble sync (0x00AA or 0x0055), CRC OFF, Auto-ACK OFF, 32-byte payload */
    uint8_t sync[2] = {sync_55 ? 0x55u : 0xAAu, 0x00u};
    ghost_nrf24_write_reg(dev, NRF24_REG_CONFIG, NRF24_CFG_PWR_UP | NRF24_CFG_PRIM_RX);
    ghost_nrf24_write_reg(dev, NRF24_REG_EN_AA, 0x00u);
    ghost_nrf24_write_reg(dev, NRF24_REG_EN_RXADDR, 0x01u);
    ghost_nrf24_write_reg(dev, NRF24_REG_SETUP_AW, 0x00u); /* Undocumented 2-byte address width! */
    ghost_nrf24_write_reg(dev, NRF24_REG_RF_CH, (uint8_t)(channel & 0x7Fu));
    uint8_t rf = (rate == GHOST_RATE_2MBPS) ? 0x0Eu :
                                              ((rate == GHOST_RATE_250KBPS) ? 0x26u : 0x06u);
    ghost_nrf24_write_reg(dev, NRF24_REG_RF_SETUP, rf);
    ghost_nrf24_write_reg(dev, NRF24_REG_RX_PW_P0, 32u);
    ghost_nrf24_write_reg_buf(dev, NRF24_REG_RX_ADDR_P0, sync, 2u);
    ghost_nrf24_write_reg(
        dev, NRF24_REG_STATUS, NRF24_STATUS_RX_DR | NRF24_STATUS_TX_DS | NRF24_STATUS_MAX_RT);
    ghost_nrf24_flush_rx(dev);
    dev->hal.set_ce(dev->hal.ctx, true);
    dev->hal.delay_us(dev->hal.ctx, 135u);
}

bool ghost_phantom_sniffer_poll(ghost_nrf24_t* dev, uint8_t out_raw[32]) {
    return ghost_nrf24_read_rx(dev, out_raw);
}
