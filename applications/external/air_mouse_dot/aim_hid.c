#include "aim_hid.h"
#include <furi.h>
#include <furi_hal_version.h>
#include <furi_ble/event_dispatcher.h>
#include <services/dev_info_service.h>
#include <services/battery_service.h>
#include <extra_services/hid_service.h>

typedef struct {
    FuriHalBleProfileBase base;
    BleServiceBattery* battery;
    BleServiceDevInfo* info;
    BleServiceHid* hid;
    GapSvcEventHandler* watch;
    uint8_t type;
} AimHid;

static volatile uint32_t interval_us = 15000;

#define MAP_KEYS_HEAD                                                                             \
    0x05, 0x01, 0x09, 0x06, 0xA1, 0x01, 0x85, 0x03, 0x05, 0x07, 0x19, 0xE0, 0x29, 0xE7, 0x15,     \
        0x00, 0x25, 0x01, 0x75, 0x01, 0x95, 0x08, 0x81, 0x02, 0x95, 0x01, 0x75, 0x08, 0x81, 0x03, \
        0x95, 0x06, 0x75, 0x08, 0x15, 0x00
#define MAP_MOUSE                                                                                 \
    0x05, 0x01, 0x09, 0x02, 0xA1, 0x01, 0x85, 0x01, 0x09, 0x01, 0xA1, 0x00, /* 3 buttons */ 0x05, \
        0x09, 0x19, 0x01, 0x29, 0x03, 0x15, 0x00, 0x25, 0x01, 0x95, 0x03, 0x75, 0x01, 0x81, 0x02, \
        0x95, 0x01, 0x75, 0x05, 0x81, 0x03, /* wheel */ 0x05, 0x01, 0x09, 0x38, 0x15, 0x81, 0x25, \
        0x7F, 0x75, 0x08, 0x95, 0x01, 0x81, 0x06, /* x, y */ 0x09, 0x30, 0x09, 0x31, 0x16, 0x01,  \
        0x80, 0x26, 0xFF, 0x7F, 0x75, 0x10, 0x95, 0x02, 0x81, 0x06, 0xC0, 0xC0
#define MAP_MEDIA /* any one media key */                                                     \
    0x05, 0x0C, 0x09, 0x01, 0xA1, 0x01, 0x85, 0x02, 0x19, 0x00, 0x2A, 0xFF, 0x03, 0x15, 0x00, \
        0x26, 0xFF, 0x03, 0x75, 0x10, 0x95, 0x01, 0x81, 0x00, 0xC0
static const uint8_t map_full[] =
    {MAP_KEYS_HEAD, 0x25, 0x65, 0x19, 0x00, 0x29, 0x65, 0x81, 0x00, 0xC0, MAP_MOUSE, MAP_MEDIA};
/* Android puts its on-screen keyboard away when a keyboard with a Q connects. So this one has no Q:
 * keys above it sit one place lower in the list. */
static const uint8_t map_no_q[] = {
    MAP_KEYS_HEAD,
    0x25,
    0x64,
    0x19,
    0x00,
    0x29,
    0x13,
    0x19,
    0x15,
    0x29,
    0x65,
    0x81,
    0x00,
    0xC0,
    MAP_MOUSE,
    MAP_MEDIA};
_Static_assert(sizeof(AimMouse) == 6 && sizeof(AimKeys) == 8, "report layout");
static bool droid(uint8_t t) {
    return t == DvAndroid || t == DvFire || t == DvShield;
}

static volatile uint8_t link_state, link_code;
static volatile uint32_t link_since, link_downs;
uint32_t aim_hid_downs(void) {
    return link_downs;
}

typedef struct {
    uint32_t t, y;
    uint16_t what, x;
} LogRow;
static LogRow rows[150];
static volatile int row_n;
void aim_log(uint16_t what, uint16_t x, uint32_t y) {
    int i = __atomic_fetch_add(&row_n, 1, __ATOMIC_RELAXED);
    if(i < (int)COUNT_OF(rows)) rows[i] = (LogRow){furi_get_tick(), y, what, x};
}
int aim_log_line(int i, char* out, size_t n) {
    if(i >= row_n || i >= (int)COUNT_OF(rows)) return 0;
    const LogRow* r = &rows[i];
    return snprintf(out, n, "%lu %04X %u %lu\n", r->t, r->what, r->x, r->y);
}
/* only listens in: the connection interval, and how pairing is going */
static BleEventAckStatus watch_cb(void* event, void* ctx) {
    UNUSED(ctx);
    const uint8_t* p = event;
    if(p[0] != 0x04) return BleEventNotAck;
    if(p[1] == 0x3E)
        aim_log(
            0x3E00 | p[3],
            p[4],
            p[3] == 1    ? p[15] | p[16] << 8 :
            p[3] == 0x0A ? p[27] | p[28] << 8 :
            p[3] == 3    ? p[7] | p[8] << 8 :
                           0);
    else if(p[1] == 0xFF)
        aim_log(
            p[3] | p[4] << 8,
            (p[3] | p[4] << 8) == 0x0401 ? p[7] : 0,
            (p[3] | p[4] << 8) == 0x0401 ? p[8] : 0);
    else
        aim_log(p[1], p[3], p[1] == 5 || p[1] == 8 ? p[6] : 0);
    if(p[1] == 0x3E && p[4] == 0) {
        uint32_t iv = 0;
        if(p[3] == 0x01) iv = p[15] | p[16] << 8;
        if(p[3] == 0x0A) iv = p[27] | p[28] << 8;
        if(iv) {
            link_state = LkSeen;
            link_since = furi_get_tick();
        }
        if(p[3] == 0x03) iv = p[7] | p[8] << 8;
        if(iv >= 6 && iv <= 3200) interval_us = iv * 1250;
    } else if(p[1] == 0x05) { /* disconnected */
        link_downs++;
        if(link_state != LkRefused) {
            link_code = p[6];
            link_state = LkLost;
        }
    } else if(
        (p[1] == 0x08 && p[3] == 0 && p[6]) ||
        (p[1] == 0x30 && p[3] == 0)) /* encrypted, or its key renewed */
        link_state = LkSecure;
    else if(p[1] == 0xFF) {
        uint16_t e = p[3] | p[4] << 8;
        if(e == 0x0401) { /* pairing finished */
            link_code = p[7] * 100 + p[8];
            link_state = p[7] ? LkRefused : LkSecure;
        } else if(e == 0x0404 || e == 0x0409)
            link_state = LkPairing;
    }
    return BleEventNotAck;
}
uint8_t aim_hid_link(uint8_t* code) {
    *code = link_code;
    return link_state;
}
/* without a code there is no "paired" message to wait for: encrypted, or simply still here after a while, will do */
bool aim_hid_open(void) {
    return link_state == LkSecure || (link_state == LkSeen && furi_get_tick() - link_since > 3000);
}
static FuriHalBleProfileBase* start(FuriHalBleProfileParams params) {
    const AimHidParams* q = params;
    AimHid* h = malloc(sizeof(AimHid));
    h->base.config = aim_hid_profile;
    h->type = q->type;
    interval_us = 15000;
    h->battery = ble_svc_battery_start(true);
    h->info = ble_svc_dev_info_start();
    h->hid = ble_svc_hid_start();
    link_state = LkIdle;
    if(droid(q->type))
        ble_svc_hid_update_report_map(h->hid, map_no_q, sizeof(map_no_q));
    else
        ble_svc_hid_update_report_map(h->hid, map_full, sizeof(map_full));
    /* HID 1.11, no country, can wake the host and reconnect. The firmware's helper sends the pointer's own
     * four bytes instead of what it points at, so the value goes in as the pointer. */
    ble_svc_hid_update_info(h->hid, (uint8_t*)0x03000111);
    h->watch = ble_event_dispatcher_register_svc_handler(watch_cb, h);
    return &h->base;
}
static void stop(FuriHalBleProfileBase* p) {
    furi_check(p && p->config == aim_hid_profile);
    AimHid* h = (AimHid*)p;
    ble_event_dispatcher_unregister_svc_handler(h->watch);
    ble_svc_battery_stop(h->battery);
    ble_svc_dev_info_stop(h->info);
    ble_svc_hid_stop(h->hid);
    free(h);
}
static void config(GapConfig* c, FuriHalBleProfileParams params) {
    const AimHidParams* q = params;
    memset(c, 0, sizeof(*c));
    c->adv_service.UUID_Type = 0x01; /* 16 bit */
    c->adv_service.Service_UUID_16 = 0x1812; /* HID */
    c->appearance_char = q->type == DvFire || q->type == DvShield ?
                             0x03C1 :
                             0x03C2; /* a keyboard to TVs, a mouse to the rest */
    c->bonding_mode = true;
    c->pairing_method = q->way == WayNone ? GapPairingNone :
                        q->way == WayPin  ? GapPairingPinCodeShow :
                                            GapPairingPinCodeVerifyYesNo;
    c->conn_param.conn_int_min = 0x06;
    c->conn_param.conn_int_max = 0x24;
    memcpy(c->mac_address, furi_hal_version_get_ble_mac(), sizeof(c->mac_address));
    /* an address of its own for every device: only the picked one recognises it and joins */
    c->mac_address[2] += 1;
    c->mac_address[0] ^= 0xA1;
    c->mac_address[1] ^= 0x3E + q->id;
    c->adv_name[0] = 0x09; /* complete local name */
    strlcpy(c->adv_name + 1, q->name, sizeof(c->adv_name) - 1);
}
static const FuriHalBleProfileTemplate callbacks = {
    .start = start,
    .stop = stop,
    .get_gap_config = config};
const FuriHalBleProfileTemplate* aim_hid_profile = &callbacks;

bool aim_hid_mouse(FuriHalBleProfileBase* p, const AimMouse* m) {
    AimMouse r = *m;
    return ble_svc_hid_update_input_report(((AimHid*)p)->hid, 0, (uint8_t*)&r, sizeof(r));
}
bool aim_hid_media(FuriHalBleProfileBase* p, uint16_t use) {
    uint8_t r[2] = {use & 0xFF, use >> 8};
    return ble_svc_hid_update_input_report(((AimHid*)p)->hid, 1, r, sizeof(r));
}
bool aim_hid_keys(FuriHalBleProfileBase* p, const AimKeys* k) {
    AimHid* h = (AimHid*)p;
    AimKeys r = *k;
    if(droid(h->type))
        for(int i = 0; i < 6; i++) {
            if(r.key[i] == 0x14) r.key[i] = 0;
            if(r.key[i] > 0x14) r.key[i]--;
        }
    return ble_svc_hid_update_input_report(h->hid, 2, (uint8_t*)&r, sizeof(r));
}
uint32_t aim_hid_interval_us(void) {
    return interval_us;
}
