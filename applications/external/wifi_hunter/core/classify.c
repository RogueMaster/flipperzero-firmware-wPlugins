#include "classify.h"
#include "marauder.h"
#include <ctype.h>
#include <string.h>

const char* kind_name(DevKind k) {
    static const char* const names[KindCount] = {
        [KindUnknown] = "Unknown",
        [KindPersonal] = "Phone/laptop",
        [KindPhone] = "Phone",
        [KindComputer] = "Laptop/PC",
        [KindSmartHome] = "Smart home",
        [KindCamera] = "Camera",
        [KindTv] = "TV",
        [KindSpeaker] = "Speaker",
        [KindPrinter] = "Printer",
        [KindConsole] = "Console",
        [KindHeadset] = "Headset",
        [KindWearable] = "Wearable",
        [KindRouter] = "Router",
        [KindCar] = "Car",
    };
    return ((unsigned)k < (unsigned)KindCount) ? names[k] : names[KindUnknown];
}

bool oui_find(OuiRead read, void* ctx, uint32_t count, const uint8_t mac[6], uint8_t* maker_id) {
    uint32_t lo = 0, hi = count;
    uint8_t rec[OUI_REC];
    while(lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2;
        if(!read(ctx, mid, rec)) return false;
        int c = memcmp(rec, mac, 3);
        if(c == 0) {
            *maker_id = rec[3];
            return true;
        }
        if(c < 0)
            lo = mid + 1;
        else
            hi = mid;
    }
    return false;
}

void classify_device(const uint8_t mac[6], OuiRead read, void* ctx, uint32_t count, DevInfo* out) {
    out->kind = KindUnknown;
    out->maker = NULL;
    out->random = mr_mac_is_random(mac);
    if(out->random) {
        out->kind = KindPersonal;
        return;
    }
    uint8_t id;
    if(read && oui_find(read, ctx, count, mac, &id) && id < maker_count) {
        out->maker = maker_name(id);
        out->kind = maker_kind(id);
    }
}

/* Case-insensitive "starts with" and "contains". */
static bool starts(const char* s, const char* p) {
    for(; *p; s++, p++)
        if(tolower((unsigned char)*s) != tolower((unsigned char)*p)) return false;
    return true;
}
static bool has(const char* s, const char* p) {
    for(; *s; s++)
        if(starts(s, p)) return true;
    return false;
}

DevKind classify_ssid(const char* ssid) {
    static const char* const phone_starts[] = {
        "iPhone", "AndroidAP", "Galaxy ", "Redmi", "POCO", "Pixel", "OnePlus", "HUAWEI P", "moto "};
    static const char* const home_starts[] = {
        "ESP_",
        "ESP-",
        "shelly",
        "tasmota",
        "Sonoff",
        "SmartLife",
        "Tuya",
        "Yeelink",
        "Midea",
        "LIDL"};
    static const char* const router_starts[] = {
        "MOVISTAR",
        "Vodafone",
        "vodafone",
        "DIGIFIBRA",
        "MiFibra",
        "Orange-",
        "Livebox",
        "jazztel",
        "JAZZTEL",
        "LowiFi",
        "O2-",
        "TP-Link_",
        "NETGEAR",
        "Xfinity",
        "FRITZ!Box",
        "Linksys",
        "ASUS_"};
    if(!ssid || !*ssid) return KindUnknown;
    if(starts(ssid, "DIRECT-")) {
        if(has(ssid, "[TV]") || has(ssid, "TV")) return KindTv;
        return KindPrinter; /* WiFi Direct names are mostly printers */
    }
    for(size_t i = 0; i < sizeof(phone_starts) / sizeof(*phone_starts); i++)
        if(starts(ssid, phone_starts[i])) return KindPhone;
    for(size_t i = 0; i < sizeof(home_starts) / sizeof(*home_starts); i++)
        if(starts(ssid, home_starts[i])) return KindSmartHome;
    for(size_t i = 0; i < sizeof(router_starts) / sizeof(*router_starts); i++)
        if(starts(ssid, router_starts[i])) return KindRouter;
    return KindUnknown;
}
