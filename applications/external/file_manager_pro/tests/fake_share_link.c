/* Host-test fake BLE link: records transmitted frames so tests can act as the
 * phone, and lets tests hold or reject transmissions. */
#include "fake_share_link.h"

#include <string.h>

static bool g_fail_start = false;
static bool g_hold = false;
static int g_starts = 0;
static int g_stops = 0;
static bool g_started = false;
static int g_reject = 0;
static int g_seq = 0;
static uint8_t g_last[FMP_SHARE_TX_MAX]; /* the Flipper only sends short replies */
static uint16_t g_last_len = 0;
static bool g_pending = false;
static FmpApp* g_pending_app = NULL;

void fake_share_link_reset(void) {
    g_fail_start = false;
    g_hold = false;
    g_starts = 0;
    g_stops = 0;
    g_started = false;
    g_reject = 0;
    g_seq = 0;
    g_last_len = 0;
    g_pending = false;
    g_pending_app = NULL;
    memset(g_last, 0, sizeof(g_last));
}

void fake_share_link_set_fail_start(bool fail) {
    g_fail_start = fail;
}

void fake_share_link_set_hold(bool hold) {
    g_hold = hold;
    if(!hold) {
        g_pending = false;
        g_pending_app = NULL;
    }
}

int fake_share_link_starts(void) {
    return g_starts;
}

int fake_share_link_stops(void) {
    return g_stops;
}

bool fake_share_link_started(void) {
    return g_started;
}

void fake_share_link_reject_next(int attempts) {
    g_reject = attempts;
}

int fake_share_link_tx_seq(void) {
    return g_seq;
}

uint16_t fake_share_link_last_tx(uint8_t* out, uint16_t max) {
    uint16_t n = g_last_len < max ? g_last_len : max;
    if(out && n) memcpy(out, g_last, n);
    return g_last_len;
}

void fake_share_link_ack(FmpApp* app) {
    if(!g_pending) return;
    g_pending = false;
    g_pending_app = NULL;
    if(app) app->share.tx_busy = 0;
}

static bool fake_share_tx(void* ctx, const uint8_t* frame, uint16_t len) {
    FmpApp* app = ctx;
    if(!app || !g_started) return false;
    if(g_pending) return false; /* one frame in flight at a time */
    if(g_reject > 0) {
        g_reject--;
        return false;
    }
    if(len > sizeof(g_last)) return false;
    memcpy(g_last, frame, len);
    g_last_len = len;
    g_seq++;
    if(g_hold) {
        g_pending = true;
        g_pending_app = app;
        app->share.tx_busy = 1;
    }
    return true;
}

bool fmp_share_link_start(FmpApp* app) {
    if(!app) return false;
    g_starts++;
    if(g_fail_start) return false;
    g_started = true;
    g_pending = false;
    g_pending_app = NULL;
    app->share.tx = fake_share_tx;
    app->share.tx_ctx = app;
    app->share.tx_busy = 0;
    app->share.link_lost = 0;
    return true;
}

void fmp_share_link_stop(FmpApp* app) {
    if(!app) return;
    g_stops++;
    g_started = false;
    g_pending = false;
    g_pending_app = NULL;
    app->share.tx = NULL;
    app->share.tx_ctx = NULL;
    app->share.tx_busy = 0;
}

uint16_t fake_share_build_phone_frame(
    uint8_t type,
    const uint8_t* payload,
    uint16_t plen,
    uint8_t* out,
    uint16_t max) {
    if(!out || (uint16_t)(7 + plen) > max) return 0;
    out[0] = 'F';
    out[1] = 'M';
    out[2] = type;
    out[3] = (uint8_t)(plen & 0xFF);
    out[4] = (uint8_t)(plen >> 8);
    for(uint16_t i = 0; i < plen; i++)
        out[5 + i] = payload[i];
    uint16_t crc = fmp_share_crc16(&out[2], (size_t)3 + plen);
    out[5 + plen] = (uint8_t)(crc & 0xFF);
    out[6 + plen] = (uint8_t)(crc >> 8);
    return (uint16_t)(7 + plen);
}
