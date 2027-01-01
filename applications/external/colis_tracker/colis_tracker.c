#include <furi.h>
#include <furi_hal.h>
#include <furi_hal_rtc.h>
#include <furi_hal_speaker.h>
#include <datetime/datetime.h>
#include <gui/gui.h>
#include <gui/view.h>
#include <gui/view_dispatcher.h>
#include <gui/modules/submenu.h>
#include <gui/modules/text_input.h>
#include <notification/notification_messages.h>
#include <storage/storage.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "flipper_http/flipper_http.h"

#define TAG                     "ColisTracker"
#define APP_DATA_DIR            EXT_PATH("apps_data/colis_tracker")
#define WIFI_CFG_PATH           APP_DATA_DIR "/wifi.cfg"
#define TRAM_WIFI_FALLBACK_PATH EXT_PATH("apps_data/tram_t3a/wifi.cfg")
#define API_CFG_PATH            APP_DATA_DIR "/api.cfg"
#define PARCELS_CFG_PATH        APP_DATA_DIR "/parcels.cfg"
#define CACHE_CFG_PATH          APP_DATA_DIR "/cache.cfg"
#define SETTINGS_CFG_PATH       APP_DATA_DIR "/settings.cfg"

#define SHIP24_API_URL      "https://api.ship24.com/public/v1/trackers/track"
#define TRACK17_REG_URL     "https://api.17track.net/track/v2.2/register"
#define TRACK17_INFO_URL    "https://api.17track.net/track/v2.2/gettrackinfo"
#define LAPOSTE_API_BASE    "https://api.laposte.fr/suivi/v2/idships/"
#define CAINIAO_API_BASE_FR "https://global.cainiao.com/global/detail.json?lang=fr-FR&mailNos="
#define CAINIAO_API_BASE_EN "https://global.cainiao.com/global/detail.json?lang=en-US&mailNos="

#define TR(fr_s, en_s) (g_lang_en ? (en_s) : (fr_s))

#define AUTO_REFRESH_SEC 900 // 15 minutes
#define MAX_PARCELS      10
#define MAX_EVENTS       6
#define MAX_SCAN_NETS    16
#define SSID_MAX_LEN     64
#define PASS_MAX_LEN     64
#define API_KEY_MAX_LEN  128
#define PARCEL_NAME_LEN  24
#define TRACK_NUM_LEN    40
#define TEXT_BUF_LEN     128
#define RESP_ACCUM_SIZE  16384

typedef enum {
    ProviderAuto = 0,
    ProviderShip24,
    Provider17Track,
    ProviderLaPoste,
    ProviderCainiao,
    ProviderCustom,
    ProviderCount,
} ApiProvider;

static const char* PROVIDER_NAMES[ProviderCount] = {
    "Auto",
    "Ship24",
    "17TRACK",
    "La Poste",
    "Cainiao",
    "Proxy URL",
};

static const char* PROVIDER_KEYS[ProviderCount] = {
    "auto",
    "ship24",
    "17track",
    "laposte",
    "cainiao",
    "custom",
};

typedef enum {
    ViewMain = 0,
    ViewOptionsMenu,
    ViewWifiScan,
    ViewParcelsMenu,
    ViewTextInput,
} AppViewId;

typedef enum {
    OptLang = 0,
    OptApiProvider,
    OptApiKey,
    OptToggleAlert,
    OptToggleJingle,
    OptToggleAutoRefresh,
    OptToggleBacklight,
    OptTestJingle,
    OptWifiScan,
    OptWifiSsid,
    OptWifiPass,
    OptWifiConnect,
} OptionsMenuIdx;

typedef enum {
    TextModeSsid = 0,
    TextModePass,
    TextModeApiKey,
    TextModeNewParcelNum,
    TextModeNewParcelName,
    TextModeRenameParcel,
    TextModeEditParcelNum,
} TextInputMode;

static TextInputMode g_active_text_mode = TextModeSsid;
static bool g_lang_en = false; // Default: French (FR), toggleable to English (EN) in Options

typedef enum {
    AppEvtRefresh = (1 << 0),
    AppEvtWifiSave = (1 << 1),
    AppEvtWifiScan = (1 << 2),
    AppEvtPlayJingle = (1 << 3),
    AppEvtStop = (1 << 4),
} AppWorkerEvt;

typedef struct {
    char name[PARCEL_NAME_LEN];
    char number[TRACK_NUM_LEN];
} ParcelEntry;

typedef struct {
    char date[18];
    char location[28];
    char desc[48];
} TrackingEvent;

typedef struct {
    char carrier[8];
    char parcel_name[PARCEL_NAME_LEN];
    char tracking_num[TRACK_NUM_LEN];
    char status_label[24];
    char eta[32];
    char last_location[28];
    char last_date[18];
    uint8_t step; // 1..5 (1=Etiquette, 2=Pris en charge, 3=En route, 4=En livraison, 5=Livre)
    bool has_exception;

    TrackingEvent events[MAX_EVENTS];
    uint8_t event_count;

    bool has_data;
    bool no_parcels;
    bool is_cached;
    bool needs_api_key;
    bool fetch_error;
    bool loading;
    bool wifi_ok;
    bool alert_enabled;
    bool auto_refresh;
    bool lang_en;
    char status_msg[40];
    char last_update[12];
    uint16_t countdown;

    // UI navigation state: false = Summary + 5-step bar, true = History list
    bool history_mode;
    uint8_t history_idx;
} ColisModel;

typedef struct {
    Gui* gui;
    NotificationApp* notifications;
    ViewDispatcher* view_dispatcher;
    View* main_view;
    Submenu* options_menu;
    Submenu* scan_menu;
    Submenu* parcels_menu;
    TextInput* text_input;

    FlipperHTTP* fhttp;
    FuriThread* worker_thread;
    FuriThreadId worker_thread_id;
    FuriTimer* tick_timer;

    char ssid[SSID_MAX_LEN];
    char password[PASS_MAX_LEN];
    ApiProvider provider;
    char api_key[API_KEY_MAX_LEN];

    ParcelEntry parcels[MAX_PARCELS];
    uint8_t parcel_count;
    uint8_t active_parcel;

    char pending_num[TRACK_NUM_LEN];
    char text_buf[TEXT_BUF_LEN];
    TextInputMode text_mode;

    char scan_ssids[MAX_SCAN_NETS][SSID_MAX_LEN];
    uint8_t scan_count;

    // Heap-allocated HTTP response accumulator (16 KB)
    char* resp_buf;
    size_t resp_len;
    volatile bool in_http_body;
    volatile bool http_done;
    volatile bool http_error;

    // Last known state for active parcel (to trigger alert on real status change)
    uint8_t prev_step;
    char prev_date[18];

    volatile bool running;
    volatile bool busy;
    volatile bool auto_refresh;
    volatile bool alert_enabled;
    volatile bool backlight_always_on;
    volatile bool jingle_enabled;
    volatile bool lang_en;
    volatile uint16_t countdown;
} ColisApp;

// ---------------------------------------------------------------------------
// Helpers: String, ASCII sanitization & carrier detection
// ---------------------------------------------------------------------------
static void trim_crlf(char* s) {
    size_t n = strlen(s);
    while(n > 0 && (s[n - 1] == '\r' || s[n - 1] == '\n' || s[n - 1] == ' ' || s[n - 1] == '\t')) {
        s[--n] = '\0';
    }
}

static void sanitize_tracking_number(char* s) {
    if(!s) return;
    size_t wi = 0;
    for(size_t ri = 0; s[ri]; ri++) {
        unsigned char c = (unsigned char)s[ri];
        if(isalnum(c) || c == '-' || c == '_') {
            s[wi++] = (char)toupper(c);
        }
    }
    s[wi] = '\0';
}

static void sanitize_parcel_name(char* s) {
    if(!s) return;
    trim_crlf(s);
    for(size_t i = 0; s[i]; i++) {
        if(s[i] == '|' || s[i] == '\r' || s[i] == '\n') {
            s[i] = ' ';
        }
    }
    trim_crlf(s);
}

static void sanitize_api_key(char* s) {
    if(!s) return;
    trim_crlf(s);
    size_t wi = 0;
    for(size_t ri = 0; s[ri]; ri++) {
        unsigned char c = (unsigned char)s[ri];
        if(c >= 33 && c < 127 && c != '"' && c != '\\') {
            s[wi++] = (char)c;
        }
    }
    s[wi] = '\0';
}

static bool ci_contains(const char* hay, const char* needle) {
    if(!hay || !needle || !*needle) return false;
    size_t nlen = strlen(needle);
    for(const char* p = hay; *p; p++) {
        size_t i = 0;
        while(i < nlen && p[i] &&
              tolower((unsigned char)p[i]) == tolower((unsigned char)needle[i])) {
            i++;
        }
        if(i == nlen) return true;
    }
    return false;
}

static int hex_val(char c) {
    if(c >= '0' && c <= '9') return c - '0';
    if(c >= 'a' && c <= 'f') return c - 'a' + 10;
    if(c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static char unicode_to_ascii(uint16_t cp) {
    switch(cp) {
    case 0x00E9:
    case 0x00E8:
    case 0x00EA:
    case 0x00EB:
        return 'e';
    case 0x00C9:
    case 0x00C8:
    case 0x00CA:
    case 0x00CB:
        return 'E';
    case 0x00E0:
    case 0x00E2:
    case 0x00E4:
        return 'a';
    case 0x00C0:
    case 0x00C2:
        return 'A';
    case 0x00F4:
    case 0x00F6:
        return 'o';
    case 0x00D4:
        return 'O';
    case 0x00EE:
    case 0x00EF:
        return 'i';
    case 0x00CE:
        return 'I';
    case 0x00F9:
    case 0x00FB:
    case 0x00FC:
        return 'u';
    case 0x00D9:
    case 0x00DB:
        return 'U';
    case 0x00E7:
        return 'c';
    case 0x00C7:
        return 'C';
    case 0x2018:
    case 0x2019:
        return '\'';
    case 0x2013:
    case 0x2014:
        return '-';
    default:
        return (cp >= 32 && cp < 127) ? (char)cp : ' ';
    }
}

static void sanitize_ascii(const char* raw, char* out, size_t out_size) {
    if(!out || out_size == 0) return;
    if(!raw) {
        out[0] = '\0';
        return;
    }

    size_t j = 0;
    bool prev_space = false;
    for(size_t i = 0; raw[i] != '\0' && j + 1 < out_size; i++) {
        unsigned char c = (unsigned char)raw[i];
        char ch = 0;

        if(c == '\\' && raw[i + 1] != '\0') {
            char nxt = raw[i + 1];
            if(nxt == '"' || nxt == '\\' || nxt == '/') {
                ch = nxt;
                i++;
            } else if(nxt == 'n' || nxt == 'r' || nxt == 't') {
                ch = ' ';
                i++;
            } else if(nxt == 'u' && raw[i + 2] && raw[i + 3] && raw[i + 4] && raw[i + 5]) {
                int h0 = hex_val(raw[i + 2]);
                int h1 = hex_val(raw[i + 3]);
                int h2 = hex_val(raw[i + 4]);
                int h3 = hex_val(raw[i + 5]);
                if(h0 >= 0 && h1 >= 0 && h2 >= 0 && h3 >= 0) {
                    uint16_t cp = (uint16_t)((h0 << 12) | (h1 << 8) | (h2 << 4) | h3);
                    ch = unicode_to_ascii(cp);
                    i += 5;
                }
            }
        } else if(c >= 32 && c < 127) {
            ch = (char)c;
        } else if(c == 0xC3 && raw[i + 1] != '\0') {
            unsigned char n = (unsigned char)raw[++i];
            ch = unicode_to_ascii((uint16_t)(0x00C0 + (n - 0x80)));
        } else if(c == 0xE2 && raw[i + 1] != '\0' && raw[i + 2] != '\0') {
            unsigned char n1 = (unsigned char)raw[i + 1];
            unsigned char n2 = (unsigned char)raw[i + 2];
            if(n1 == 0x80 && (n2 == 0x98 || n2 == 0x99)) {
                ch = '\'';
            } else {
                ch = '-';
            }
            i += 2;
        } else if(c == '\n' || c == '\r' || c == '\t') {
            ch = ' ';
        }

        if(ch == ' ') {
            if(j == 0 || prev_space) continue;
            prev_space = true;
            out[j++] = ' ';
        } else if(ch != 0) {
            prev_space = false;
            out[j++] = ch;
        }
    }
    while(j > 0 && out[j - 1] == ' ')
        j--;
    out[j] = '\0';
}

static void detect_carrier_from_number(const char* num, char* out, size_t out_size) {
    if(!num || !*num) {
        snprintf(out, out_size, "COLIS");
        return;
    }
    size_t len = strlen(num);
    if((num[0] == '1') && (num[1] == 'Z' || num[1] == 'z')) {
        snprintf(out, out_size, "UPS");
    } else if(
        (num[0] == 'L' && num[1] == 'P') || (num[0] == 'C' && num[1] == 'N') ||
        (num[0] == 'C' && num[1] == 'A' && num[2] == 'I') ||
        (len >= 13 && num[len - 2] == 'C' && num[len - 1] == 'N')) {
        snprintf(out, out_size, "CAIN");
    } else if(
        (num[0] == 'X' && (num[1] == 'T' || num[1] == 'Y' || num[1] == 'R' || num[1] == 'W')) ||
        (num[0] == 'F' && num[1] == 'R' && len >= 13)) {
        snprintf(out, out_size, "CHRON");
    } else if(
        (num[0] == '6' && isalpha((unsigned char)num[1])) ||
        (num[0] == '8' && isalpha((unsigned char)num[1])) || (num[0] == 'C' && num[1] == 'B') ||
        (num[0] == 'L' && num[1] == 'A')) {
        snprintf(out, out_size, "COLIS");
    } else if((num[0] == 'J' && num[1] == 'D') || (len == 10 && isdigit((unsigned char)num[0]))) {
        snprintf(out, out_size, "DHL");
    } else if(len == 12 && isdigit((unsigned char)num[0])) {
        snprintf(out, out_size, "FEDEX");
    } else if(len == 8 && isdigit((unsigned char)num[0])) {
        snprintf(out, out_size, "MREL");
    } else {
        snprintf(out, out_size, "COLIS");
    }
}

static void map_courier_code_to_badge(const char* code, char* out, size_t out_size) {
    if(!code || !*code) return;
    if(ci_contains(code, "ups")) {
        snprintf(out, out_size, "UPS");
    } else if(
        ci_contains(code, "colissimo") || ci_contains(code, "laposte") ||
        ci_contains(code, "la-poste")) {
        snprintf(out, out_size, "COLIS");
    } else if(ci_contains(code, "chronopost")) {
        snprintf(out, out_size, "CHRON");
    } else if(ci_contains(code, "mondial")) {
        snprintf(out, out_size, "MREL");
    } else if(ci_contains(code, "dhl")) {
        snprintf(out, out_size, "DHL");
    } else if(ci_contains(code, "fedex")) {
        snprintf(out, out_size, "FEDEX");
    } else if(ci_contains(code, "gls")) {
        snprintf(out, out_size, "GLS");
    } else if(ci_contains(code, "dpd")) {
        snprintf(out, out_size, "DPD");
    } else if(ci_contains(code, "cainiao")) {
        snprintf(out, out_size, "CAIN");
    } else if(ci_contains(code, "amazon") || ci_contains(code, "amzl")) {
        snprintf(out, out_size, "AMZN");
    } else {
        size_t j = 0;
        for(size_t i = 0; code[i] && j < 5 && j + 1 < out_size; i++) {
            if(isalnum((unsigned char)code[i])) {
                out[j++] = (char)toupper((unsigned char)code[i]);
            }
        }
        if(j > 0) out[j] = '\0';
    }
}

static void map_17track_carrier_id(int cid, char* out, size_t out_size) {
    switch(cid) {
    case 100002:
        snprintf(out, out_size, "UPS");
        break;
    case 100001:
        snprintf(out, out_size, "DHL");
        break;
    case 100003:
        snprintf(out, out_size, "FEDEX");
        break;
    case 6051:
        snprintf(out, out_size, "COLIS");
        break;
    case 100255:
        snprintf(out, out_size, "CHRON");
        break;
    case 100097:
        snprintf(out, out_size, "MREL");
        break;
    case 190271:
        snprintf(out, out_size, "CAIN");
        break;
    case 100005:
        snprintf(out, out_size, "GLS");
        break;
    case 100010:
        snprintf(out, out_size, "DPD");
        break;
    default:
        break;
    }
}

static const char* weekday_label(int y, int m, int d) {
    // Sakamoto's algorithm: 0=Sun/Dim .. 6=Sat/Sam
    static const int t[12] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    static const char* days_fr[7] = {"Dim", "Lun", "Mar", "Mer", "Jeu", "Ven", "Sam"};
    static const char* days_en[7] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
    if(m < 1 || m > 12 || d < 1 || d > 31) return "";
    if(m < 3) y -= 1;
    int w = (y + y / 4 - y / 100 + y / 400 + t[m - 1] + d) % 7;
    if(w < 0) w += 7;
    return g_lang_en ? days_en[w] : days_fr[w];
}

static void
    format_iso_eta_window_fr(const char* from_iso, const char* to_iso, char* out, size_t out_size) {
    if(!out || out_size == 0) return;
    out[0] = '\0';
    if(!from_iso || !*from_iso) return;

    if(strlen(from_iso) >= 10 && from_iso[4] == '-' && from_iso[7] == '-') {
        int y = (from_iso[0] - '0') * 1000 + (from_iso[1] - '0') * 100 + (from_iso[2] - '0') * 10 +
                (from_iso[3] - '0');
        int mo = (from_iso[5] - '0') * 10 + (from_iso[6] - '0');
        int d = (from_iso[8] - '0') * 10 + (from_iso[9] - '0');
        const char* wd = weekday_label(y, mo, d);

        bool has_from_hm =
            (strlen(from_iso) >= 16 && (from_iso[10] == 'T' || from_iso[10] == ' ') &&
             from_iso[13] == ':');
        bool has_to_hm =
            (to_iso && strlen(to_iso) >= 16 && (to_iso[10] == 'T' || to_iso[10] == ' ') &&
             to_iso[13] == ':');

        if(has_from_hm && has_to_hm) {
            char fhh[3] = {from_iso[11], from_iso[12], '\0'};
            char fmi[3] = {from_iso[14], from_iso[15], '\0'};
            char thh[3] = {to_iso[11], to_iso[12], '\0'};
            char tmi[3] = {to_iso[14], to_iso[15], '\0'};
            if(strcmp(fhh, thh) != 0 || strcmp(fmi, tmi) != 0) {
                snprintf(out, out_size, "%s %02d/%02d %s:%s-%s:%s", wd, d, mo, fhh, fmi, thh, tmi);
                return;
            }
        }
        if(has_from_hm) {
            char hh[3] = {from_iso[11], from_iso[12], '\0'};
            char mi[3] = {from_iso[14], from_iso[15], '\0'};
            snprintf(out, out_size, "%s %02d/%02d %s %s:%s", wd, d, mo, TR("avant", "by"), hh, mi);
        } else {
            snprintf(out, out_size, "%s %02d/%02d", wd, d, mo);
        }
        return;
    }
    sanitize_ascii(from_iso, out, out_size);
}

static void format_iso_eta_fr(const char* iso, char* out, size_t out_size) {
    format_iso_eta_window_fr(iso, NULL, out, out_size);
}

static void translate_desc_fr(char* desc, size_t desc_size) {
    if(!desc || !*desc) return;
    if(ci_contains(desc, "created a label") || ci_contains(desc, "label created") ||
       ci_contains(desc, "shipping information received") ||
       ci_contains(desc, "order processed") || ci_contains(desc, "info received") ||
       ci_contains(desc, "electronic notification")) {
        snprintf(desc, desc_size, "Etiquette creee");
    } else if(
        ci_contains(desc, "out for delivery") || ci_contains(desc, "with delivery courier") ||
        ci_contains(desc, "loaded on delivery vehicle")) {
        snprintf(desc, desc_size, "En cours de livraison");
    } else if(
        ci_contains(desc, "delivery attempt") || ci_contains(desc, "attempted delivery") ||
        ci_contains(desc, "delivery failed") || ci_contains(desc, "not home")) {
        snprintf(desc, desc_size, "Tentative de livraison");
    } else if(ci_contains(desc, "delivered") && !ci_contains(desc, "undeliver")) {
        snprintf(desc, desc_size, "Colis livre !");
    } else if(
        ci_contains(desc, "available for pickup") || ci_contains(desc, "ready for pickup") ||
        ci_contains(desc, "access point") || ci_contains(desc, "collection point")) {
        snprintf(desc, desc_size, "Dispo en point relais");
    } else if(ci_contains(desc, "departed from facility") || ci_contains(desc, "departed facility")) {
        snprintf(desc, desc_size, "Depart du centre");
    } else if(
        ci_contains(desc, "arrived at facility") || ci_contains(desc, "arrived at sort") ||
        ci_contains(desc, "arrived at hub") || ci_contains(desc, "arrived at ups")) {
        snprintf(desc, desc_size, "Arrive au centre");
    } else if(ci_contains(desc, "origin scan")) {
        snprintf(desc, desc_size, "Prise en charge centre");
    } else if(ci_contains(desc, "destination scan")) {
        snprintf(desc, desc_size, "Arrive agence locale");
    } else if(ci_contains(desc, "cleared customs") || ci_contains(desc, "customs cleared")) {
        snprintf(desc, desc_size, "Dedouanement termine");
    } else if(
        ci_contains(desc, "import scan") || ci_contains(desc, "export scan") ||
        ci_contains(desc, "customs")) {
        snprintf(desc, desc_size, "Passage en douane");
    } else if(
        ci_contains(desc, "picked up") || ci_contains(desc, "drop-off") ||
        ci_contains(desc, "collected")) {
        snprintf(desc, desc_size, "Colis pris en charge");
    } else if(
        ci_contains(desc, "processed at") || ci_contains(desc, "processing at") ||
        ci_contains(desc, "sorted")) {
        snprintf(desc, desc_size, "En cours de tri");
    } else if(ci_contains(desc, "in transit") || ci_contains(desc, "on the way")) {
        snprintf(desc, desc_size, "En transit");
    } else if(ci_contains(desc, "rescheduled") || ci_contains(desc, "delay")) {
        snprintf(desc, desc_size, "Livraison reprogrammee");
    } else if(ci_contains(desc, "return to sender") || ci_contains(desc, "returning")) {
        snprintf(desc, desc_size, "Retour expediteur");
    } else if(ci_contains(desc, "exception")) {
        snprintf(desc, desc_size, "Incident de livraison");
    }
}

static void replace_substr_ci(char* str, size_t max_len, const char* from, const char* to) {
    size_t flen = strlen(from);
    size_t tlen = strlen(to);
    if(flen == 0) return;

    for(char* p = str; *p; p++) {
        size_t i = 0;
        while(i < flen && p[i] &&
              tolower((unsigned char)p[i]) == tolower((unsigned char)from[i])) {
            i++;
        }
        if(i == flen) {
            size_t tail_len = strlen(p + flen);
            size_t prefix_len = (size_t)(p - str);
            if(prefix_len + tlen + tail_len < max_len) {
                memmove(p + tlen, p + flen, tail_len + 1);
                memcpy(p, to, tlen);
                p += (tlen > 0 ? tlen - 1 : 0);
            }
            break;
        }
    }
}

static void translate_location_fr(char* loc, size_t loc_size) {
    if(!loc || !*loc) return;
    replace_substr_ci(loc, loc_size, ", France", "");
    replace_substr_ci(loc, loc_size, ", Germany", ", All.");
    replace_substr_ci(loc, loc_size, "Germany", "Allemagne");
    replace_substr_ci(loc, loc_size, "Nurnberg", "Nuremberg");
    replace_substr_ci(loc, loc_size, "Czechia", "Tchequie");
    replace_substr_ci(loc, loc_size, "Czech Republic", "Tchequie");
    replace_substr_ci(loc, loc_size, "Netherlands", "Pays-Bas");
    replace_substr_ci(loc, loc_size, "Belgium", "Belgique");
    replace_substr_ci(loc, loc_size, "Spain", "Espagne");
    replace_substr_ci(loc, loc_size, "Italy", "Italie");
    replace_substr_ci(loc, loc_size, "Switzerland", "Suisse");
    replace_substr_ci(loc, loc_size, "United Kingdom", "R-U");
    replace_substr_ci(loc, loc_size, "United States", "USA");
    replace_substr_ci(loc, loc_size, "China", "Chine");
    replace_substr_ci(loc, loc_size, "Poland", "Pologne");
    trim_crlf(loc);
}

static void localize_model_fr(ColisModel* m) {
    translate_location_fr(m->last_location, sizeof(m->last_location));
    for(uint8_t i = 0; i < m->event_count; i++) {
        translate_location_fr(m->events[i].location, sizeof(m->events[i].location));
        translate_desc_fr(m->events[i].desc, sizeof(m->events[i].desc));
    }
}

static void format_iso_short(const char* iso, char* out, size_t out_size) {
    if(!out || out_size == 0) return;
    out[0] = '\0';
    if(!iso || !*iso) return;

    // Match YYYY-MM-DD[T ]HH:MM
    if(strlen(iso) >= 10 && iso[4] == '-' && iso[7] == '-') {
        char mm[3] = {iso[5], iso[6], '\0'};
        char dd[3] = {iso[8], iso[9], '\0'};
        if(strlen(iso) >= 16 && (iso[10] == 'T' || iso[10] == ' ') && iso[13] == ':') {
            char hh[3] = {iso[11], iso[12], '\0'};
            char mi[3] = {iso[14], iso[15], '\0'};
            snprintf(out, out_size, "%s/%s %s:%s", dd, mm, hh, mi);
        } else {
            snprintf(out, out_size, "%s/%s", dd, mm);
        }
        return;
    }
    sanitize_ascii(iso, out, out_size);
}

static void map_status_to_step(
    const char* raw_status,
    uint8_t* out_step,
    char* out_label,
    size_t label_sz,
    bool* out_exception) {
    if(!raw_status || !*raw_status) {
        *out_step = 1;
        snprintf(out_label, label_sz, "%s", TR("En attente", "Pending"));
        return;
    }

    if(ci_contains(raw_status, "exception") || ci_contains(raw_status, "fail") ||
       ci_contains(raw_status, "undeliver") || ci_contains(raw_status, "expired") ||
       ci_contains(raw_status, "incident")) {
        *out_exception = true;
        if(*out_step < 3) *out_step = 3;
        snprintf(out_label, label_sz, "%s", TR("Incident", "Exception"));
        return;
    }
    if(ci_contains(raw_status, "delivered") || ci_contains(raw_status, "sign") ||
       ci_contains(raw_status, "livre") || ci_contains(raw_status, "distribue")) {
        *out_step = 5;
        snprintf(out_label, label_sz, "%s", TR("Livre !", "Delivered!"));
        return;
    }
    if(ci_contains(raw_status, "pickup") || ci_contains(raw_status, "relais") ||
       ci_contains(raw_status, "available_for_pickup")) {
        *out_step = 4;
        snprintf(out_label, label_sz, "%s", TR("Point relais", "Pickup ready"));
        return;
    }
    if(ci_contains(raw_status, "out_for_delivery") || ci_contains(raw_status, "outfordelivery") ||
       ci_contains(raw_status, "delivering") || ci_contains(raw_status, "en livraison")) {
        *out_step = 4;
        snprintf(out_label, label_sz, "%s", TR("En livraison", "Out for deliv."));
        return;
    }
    if(ci_contains(raw_status, "picked") || ci_contains(raw_status, "pris en charge") ||
       ci_contains(raw_status, "collected") || ci_contains(raw_status, "accept")) {
        *out_step = 2;
        snprintf(out_label, label_sz, "%s", TR("Pris en charge", "Picked up"));
        return;
    }
    if(ci_contains(raw_status, "transit") || ci_contains(raw_status, "route") ||
       ci_contains(raw_status, "hub") || ci_contains(raw_status, "customs") ||
       ci_contains(raw_status, "depart") || ci_contains(raw_status, "arriv")) {
        *out_step = 3;
        snprintf(out_label, label_sz, "%s", TR("En route", "In transit"));
        return;
    }
    if(ci_contains(raw_status, "info") || ci_contains(raw_status, "pending") ||
       ci_contains(raw_status, "label") || ci_contains(raw_status, "etiquette") ||
       ci_contains(raw_status, "notfound") || ci_contains(raw_status, "created")) {
        *out_step = 1;
        snprintf(out_label, label_sz, "%s", TR("Etiquette creee", "Label created"));
        return;
    }

    *out_step = 3;
    sanitize_ascii(raw_status, out_label, label_sz);
}

// ---------------------------------------------------------------------------
// SD Card Persistence: WiFi, API Key, Parcels, Cache
// ---------------------------------------------------------------------------
static bool read_wifi_file(const char* path, ColisApp* app) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    bool ok = false;

    if(storage_file_open(file, path, FSAM_READ, FSOM_OPEN_EXISTING)) {
        char buf[192];
        size_t rd = storage_file_read(file, buf, sizeof(buf) - 1);
        buf[rd] = '\0';
        char* nl = strchr(buf, '\n');
        if(nl) {
            *nl = '\0';
            strncpy(app->ssid, buf, SSID_MAX_LEN - 1);
            app->ssid[SSID_MAX_LEN - 1] = '\0';
            strncpy(app->password, nl + 1, PASS_MAX_LEN - 1);
            app->password[PASS_MAX_LEN - 1] = '\0';
            trim_crlf(app->ssid);
            trim_crlf(app->password);
            ok = (strlen(app->ssid) > 0);
        } else {
            strncpy(app->ssid, buf, SSID_MAX_LEN - 1);
            app->ssid[SSID_MAX_LEN - 1] = '\0';
            trim_crlf(app->ssid);
            app->password[0] = '\0';
            ok = (strlen(app->ssid) > 0);
        }
        storage_file_close(file);
    }

    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
    return ok;
}

static bool load_wifi_config(ColisApp* app) {
    if(read_wifi_file(WIFI_CFG_PATH, app)) return true;
    // Automatically inherit WiFi credentials from tram_t3a if already configured!
    return read_wifi_file(TRAM_WIFI_FALLBACK_PATH, app);
}

static void save_wifi_config(const ColisApp* app) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    storage_simply_mkdir(storage, EXT_PATH("apps_data"));
    storage_simply_mkdir(storage, APP_DATA_DIR);

    File* file = storage_file_alloc(storage);
    if(storage_file_open(file, WIFI_CFG_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        char buf[192];
        int len = snprintf(buf, sizeof(buf), "%s\n%s\n", app->ssid, app->password);
        if(len > 0) {
            storage_file_write(file, buf, (size_t)len);
        }
        storage_file_close(file);
    }
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
}

static void load_api_config(ColisApp* app) {
    app->provider = ProviderAuto;
    app->api_key[0] = '\0';

    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    if(storage_file_open(file, API_CFG_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
        char buf[256];
        size_t rd = storage_file_read(file, buf, sizeof(buf) - 1);
        buf[rd] = '\0';
        char* nl = strchr(buf, '\n');
        if(nl) {
            *nl = '\0';
            trim_crlf(buf);
            char* key = nl + 1;
            trim_crlf(key);
            for(int i = 0; i < ProviderCount; i++) {
                if(strcmp(buf, PROVIDER_KEYS[i]) == 0) {
                    app->provider = (ApiProvider)i;
                    break;
                }
            }
            strncpy(app->api_key, key, API_KEY_MAX_LEN - 1);
            app->api_key[API_KEY_MAX_LEN - 1] = '\0';
        } else {
            // Single-line file: treat as raw API key or proxy URL in Auto mode
            trim_crlf(buf);
            strncpy(app->api_key, buf, API_KEY_MAX_LEN - 1);
            app->api_key[API_KEY_MAX_LEN - 1] = '\0';
        }
        sanitize_api_key(app->api_key);
        storage_file_close(file);
    }
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
}

static void save_api_config(const ColisApp* app) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    storage_simply_mkdir(storage, EXT_PATH("apps_data"));
    storage_simply_mkdir(storage, APP_DATA_DIR);

    File* file = storage_file_alloc(storage);
    if(storage_file_open(file, API_CFG_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        char buf[256];
        int len =
            snprintf(buf, sizeof(buf), "%s\n%s\n", PROVIDER_KEYS[app->provider], app->api_key);
        if(len > 0) {
            storage_file_write(file, buf, (size_t)len);
        }
        storage_file_close(file);
    }
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
}

static void save_parcels_config(const ColisApp* app) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    storage_simply_mkdir(storage, EXT_PATH("apps_data"));
    storage_simply_mkdir(storage, APP_DATA_DIR);

    File* file = storage_file_alloc(storage);
    if(storage_file_open(file, PARCELS_CFG_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        char line[96];
        for(uint8_t i = 0; i < app->parcel_count; i++) {
            int len = snprintf(
                line, sizeof(line), "%s|%s\n", app->parcels[i].name, app->parcels[i].number);
            if(len > 0) {
                storage_file_write(file, line, (size_t)len);
            }
        }
        storage_file_close(file);
    }
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
}

static void load_settings_config(ColisApp* app) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    if(storage_file_open(file, SETTINGS_CFG_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
        char buf[64];
        size_t rd = storage_file_read(file, buf, sizeof(buf) - 1);
        buf[rd] = '\0';
        int a = 1, j = 1, r = 1, b = 1, l = 0;
        int n = sscanf(buf, "%d %d %d %d %d", &a, &j, &r, &b, &l);
        if(n >= 4) {
            app->alert_enabled = (a != 0);
            app->jingle_enabled = (j != 0);
            app->auto_refresh = (r != 0);
            app->backlight_always_on = (b != 0);
            if(n >= 5) {
                app->lang_en = (l != 0);
                g_lang_en = app->lang_en;
            }
        }
        storage_file_close(file);
    }
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
}

static void save_settings_config(const ColisApp* app) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    storage_simply_mkdir(storage, EXT_PATH("apps_data"));
    storage_simply_mkdir(storage, APP_DATA_DIR);

    File* file = storage_file_alloc(storage);
    if(storage_file_open(file, SETTINGS_CFG_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        char buf[40];
        int len = snprintf(
            buf,
            sizeof(buf),
            "%d\n%d\n%d\n%d\n%d\n",
            app->alert_enabled ? 1 : 0,
            app->jingle_enabled ? 1 : 0,
            app->auto_refresh ? 1 : 0,
            app->backlight_always_on ? 1 : 0,
            app->lang_en ? 1 : 0);
        if(len > 0) {
            storage_file_write(file, buf, (size_t)len);
        }
        storage_file_close(file);
    }
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
}

static void load_parcels_config(ColisApp* app) {
    app->parcel_count = 0;
    app->active_parcel = 0;

    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    if(storage_file_open(file, PARCELS_CFG_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
        char buf[768];
        size_t rd = storage_file_read(file, buf, sizeof(buf) - 1);
        buf[rd] = '\0';

        char* p = buf;
        while(*p && app->parcel_count < MAX_PARCELS) {
            char* nl = strchr(p, '\n');
            if(nl) *nl = '\0';
            trim_crlf(p);
            if(*p && *p != '#') {
                char* sep = strchr(p, '|');
                ParcelEntry* e = &app->parcels[app->parcel_count];
                if(sep) {
                    *sep = '\0';
                    sanitize_parcel_name(p);
                    char* num = sep + 1;
                    sanitize_tracking_number(num);
                    if(*num) {
                        snprintf(e->name, sizeof(e->name), "%.23s", *p ? p : "Colis");
                        snprintf(e->number, sizeof(e->number), "%.39s", num);
                        app->parcel_count++;
                    }
                } else {
                    sanitize_tracking_number(p);
                    if(*p) {
                        snprintf(e->name, sizeof(e->name), "Colis %u", app->parcel_count + 1);
                        snprintf(e->number, sizeof(e->number), "%.39s", p);
                        app->parcel_count++;
                    }
                }
            }
            if(!nl) break;
            p = nl + 1;
        }
        storage_file_close(file);
    }
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
}

static void save_parcel_cache(const ColisModel* m) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    storage_simply_mkdir(storage, EXT_PATH("apps_data"));
    storage_simply_mkdir(storage, APP_DATA_DIR);

    File* file = storage_file_alloc(storage);
    if(storage_file_open(file, CACHE_CFG_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        char buf[384];
        int len = snprintf(
            buf,
            sizeof(buf),
            "%s\n%s\n%s\n%u\n%s\n%s\n%s\n%s\n",
            m->tracking_num,
            m->carrier,
            m->status_label,
            (unsigned)m->step,
            m->eta,
            m->last_location,
            m->last_date,
            m->last_update);
        if(len > 0) {
            storage_file_write(file, buf, (size_t)len);
        }
        storage_file_close(file);
    }
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
}

static bool load_parcel_cache(const char* tracking_num, ColisModel* m) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    bool matched = false;

    if(storage_file_open(file, CACHE_CFG_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
        char buf[384];
        size_t rd = storage_file_read(file, buf, sizeof(buf) - 1);
        buf[rd] = '\0';

        char* lines[8] = {0};
        char* p = buf;
        for(int i = 0; i < 8 && p; i++) {
            lines[i] = p;
            char* nl = strchr(p, '\n');
            if(nl) {
                *nl = '\0';
                trim_crlf(lines[i]);
                p = nl + 1;
            } else {
                trim_crlf(lines[i]);
                p = NULL;
            }
        }

        if(lines[0] && strcmp(lines[0], tracking_num) == 0 && lines[2] && lines[3]) {
            if(lines[1] && lines[1][0]) snprintf(m->carrier, sizeof(m->carrier), "%.7s", lines[1]);
            snprintf(m->status_label, sizeof(m->status_label), "%.23s", lines[2]);
            int st = atoi(lines[3]);
            m->step = (st >= 1 && st <= 5) ? (uint8_t)st : 3;
            if(lines[4]) snprintf(m->eta, sizeof(m->eta), "%.31s", lines[4]);
            if(lines[5]) snprintf(m->last_location, sizeof(m->last_location), "%.27s", lines[5]);
            if(lines[6]) snprintf(m->last_date, sizeof(m->last_date), "%.17s", lines[6]);
            if(lines[7]) snprintf(m->last_update, sizeof(m->last_update), "%.11s", lines[7]);
            m->has_data = true;
            m->is_cached = true;
            m->no_parcels = false;
            matched = true;
        }
        storage_file_close(file);
    }

    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
    return matched;
}

// ---------------------------------------------------------------------------
// FlipperHTTP UART RX callback & waiting helpers
// ---------------------------------------------------------------------------
static void colis_rx_line_cb(const char* line, void* context) {
    ColisApp* app = (ColisApp*)context;
    if(!app || !line) return;

    if(strstr(line, "[POST/SUCCESS]") || strstr(line, "[GET/SUCCESS]")) {
        app->resp_len = 0;
        if(app->resp_buf) app->resp_buf[0] = '\0';
        app->in_http_body = true;
        return;
    }

    if(strstr(line, "[POST/END]") || strstr(line, "[GET/END]")) {
        app->in_http_body = false;
        app->http_done = true;
        return;
    }

    if(strstr(line, "[ERROR]")) {
        app->in_http_body = false;
        app->http_error = true;
        app->http_done = true;
        return;
    }

    if(app->in_http_body && app->resp_buf) {
        size_t len = strlen(line);
        // Append without injecting '\n' so large minified JSON split across 4KB RX lines stays intact!
        if(app->resp_len + len + 1 < RESP_ACCUM_SIZE) {
            memcpy(app->resp_buf + app->resp_len, line, len);
            app->resp_len += len;
            app->resp_buf[app->resp_len] = '\0';
        }
    }
}

static bool wait_http_complete(ColisApp* app, uint32_t timeout_ms) {
    uint32_t elapsed = 0;
    const uint32_t step = 50;
    while(elapsed < timeout_ms && app->running) {
        if(app->http_done) {
            return !app->http_error;
        }
        furi_delay_ms(step);
        elapsed += step;
    }
    app->in_http_body = false;
    return false;
}

static bool wait_for_response_line(ColisApp* app, uint32_t timeout_ms) {
    uint32_t elapsed = 0;
    const uint32_t step = 50;
    while(elapsed < timeout_ms && app->running) {
        if(app->fhttp->last_response && app->fhttp->last_response[0] != '\0') {
            return true;
        }
        furi_delay_ms(step);
        elapsed += step;
    }
    return false;
}

// ---------------------------------------------------------------------------
// Lightweight JSON extraction helpers (zero external deps)
// ---------------------------------------------------------------------------
static const char* find_matching_delim(const char* open_pos, char open_ch, char close_ch) {
    if(!open_pos || *open_pos != open_ch) return NULL;
    int depth = 0;
    bool in_str = false;
    for(const char* p = open_pos; *p; p++) {
        if(*p == '"' && (p == open_pos || *(p - 1) != '\\')) {
            in_str = !in_str;
        } else if(!in_str) {
            if(*p == open_ch)
                depth++;
            else if(*p == close_ch) {
                depth--;
                if(depth == 0) return p;
            }
        }
    }
    return NULL;
}

static const char* find_json_value_start(const char* start, const char* limit, const char* key) {
    char pat[48];
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    size_t plen = strlen(pat);

    const char* p = start;
    while(p && (!limit || p < limit)) {
        const char* hit = strstr(p, pat);
        if(!hit || (limit && hit >= limit)) return NULL;
        const char* q = hit + plen;
        while((!limit || q < limit) && (*q == ' ' || *q == '\t' || *q == '\r' || *q == '\n'))
            q++;
        if((!limit || q < limit) && *q == ':') {
            q++;
            while((!limit || q < limit) && (*q == ' ' || *q == '\t' || *q == '\r' || *q == '\n')) {
                q++;
            }
            return q;
        }
        p = hit + plen;
    }
    return NULL;
}

static bool json_extract_str(
    const char* start,
    const char* limit,
    const char* key,
    char* out,
    size_t out_size) {
    if(!start || !key || !out || out_size == 0) return false;
    const char* v = find_json_value_start(start, limit, key);
    if(!v || (limit && v >= limit) || *v != '"') return false;
    v++; // skip opening quote

    const char* end = v;
    while(*end && (!limit || end < limit)) {
        if(*end == '"' && *(end - 1) != '\\') break;
        if(*end == '\\' && *(end + 1)) end++;
        end++;
    }
    if(*end != '"') return false;

    size_t raw_len = (size_t)(end - v);
    char tmp[128];
    if(raw_len >= sizeof(tmp)) raw_len = sizeof(tmp) - 1;
    memcpy(tmp, v, raw_len);
    tmp[raw_len] = '\0';
    sanitize_ascii(tmp, out, out_size);
    return (out[0] != '\0');
}

static bool json_extract_int(const char* start, const char* limit, const char* key, int* out_val) {
    if(!start || !key || !out_val) return false;
    const char* v = find_json_value_start(start, limit, key);
    if(!v || (limit && v >= limit)) return false;
    if(*v != '-' && !isdigit((unsigned char)*v)) return false;
    *out_val = (int)strtol(v, NULL, 10);
    return true;
}

static bool
    json_extract_bool(const char* start, const char* limit, const char* key, bool* out_val) {
    if(!start || !key || !out_val) return false;
    const char* v = find_json_value_start(start, limit, key);
    if(!v || (limit && v >= limit)) return false;
    if(strncmp(v, "true", 4) == 0) {
        *out_val = true;
        return true;
    }
    if(strncmp(v, "false", 5) == 0) {
        *out_val = false;
        return true;
    }
    return false;
}

// ---------------------------------------------------------------------------
// Provider Parsers: Ship24, 17TRACK, La Poste, Cainiao, Custom
// ---------------------------------------------------------------------------
static bool parse_ship24_json(const char* raw, ColisModel* out) {
    if(!raw || !strstr(raw, "\"trackings\"")) return false;
    const char* end_all = raw + strlen(raw);

    // 1. Shipment summary
    const char* ship = find_json_value_start(raw, end_all, "shipment");
    const char* ship_end = (ship && *ship == '{') ? find_matching_delim(ship, '{', '}') : NULL;

    char milestone[32] = {0};
    char courier[32] = {0};
    char eta_raw[40] = {0};

    if(ship && ship_end) {
        if(!json_extract_str(ship, ship_end, "statusMilestone", milestone, sizeof(milestone))) {
            json_extract_str(ship, ship_end, "statusCategory", milestone, sizeof(milestone));
        }
        if(json_extract_str(ship, ship_end, "deliveringCourierCode", courier, sizeof(courier)) ||
           json_extract_str(ship, ship_end, "courierCode", courier, sizeof(courier))) {
            map_courier_code_to_badge(courier, out->carrier, sizeof(out->carrier));
        }
        // Prefer full delivery window (from..to) when courier provides both
        const char* ced = find_json_value_start(ship, ship_end, "courierEstimatedDeliveryDate");
        const char* ced_end = (ced && *ced == '{') ? find_matching_delim(ced, '{', '}') : NULL;
        char from_raw[40] = {0};
        char to_raw[40] = {0};
        if(ced && ced_end) {
            json_extract_str(ced, ced_end, "from", from_raw, sizeof(from_raw));
            json_extract_str(ced, ced_end, "to", to_raw, sizeof(to_raw));
        }
        if(from_raw[0] && to_raw[0]) {
            format_iso_eta_window_fr(from_raw, to_raw, out->eta, sizeof(out->eta));
        } else if(
            json_extract_str(ship, ship_end, "estimatedDeliveryDate", eta_raw, sizeof(eta_raw)) ||
            from_raw[0]) {
            format_iso_eta_window_fr(
                eta_raw[0] ? eta_raw : from_raw, NULL, out->eta, sizeof(out->eta));
        }
    }

    // 2. Events array
    const char* ev_arr = find_json_value_start(raw, end_all, "events");
    if(!ev_arr || *ev_arr != '[') {
        ev_arr = find_json_value_start(raw, end_all, "trackingEvents");
    }
    const char* ev_end = (ev_arr && *ev_arr == '[') ? find_matching_delim(ev_arr, '[', ']') : NULL;

    out->event_count = 0;
    if(ev_arr && ev_end) {
        const char* p = ev_arr + 1;
        while(p < ev_end && out->event_count < MAX_EVENTS) {
            const char* obj = strchr(p, '{');
            if(!obj || obj >= ev_end) break;
            const char* obj_end = find_matching_delim(obj, '{', '}');
            if(!obj_end || obj_end > ev_end) break;

            TrackingEvent* ev = &out->events[out->event_count];
            memset(ev, 0, sizeof(TrackingEvent));

            char dt_raw[40] = {0};
            if(json_extract_str(obj, obj_end, "occurrenceDatetime", dt_raw, sizeof(dt_raw)) ||
               json_extract_str(obj, obj_end, "datetime", dt_raw, sizeof(dt_raw))) {
                format_iso_short(dt_raw, ev->date, sizeof(ev->date));
            }
            json_extract_str(obj, obj_end, "location", ev->location, sizeof(ev->location));
            json_extract_str(obj, obj_end, "status", ev->desc, sizeof(ev->desc));

            if(out->event_count == 0) {
                if(!milestone[0]) {
                    json_extract_str(
                        obj, obj_end, "statusMilestone", milestone, sizeof(milestone));
                }
                if(!courier[0] &&
                   (json_extract_str(obj, obj_end, "courierCode", courier, sizeof(courier)) ||
                    json_extract_str(obj, obj_end, "source", courier, sizeof(courier)))) {
                    map_courier_code_to_badge(courier, out->carrier, sizeof(out->carrier));
                }
            }

            if(ev->desc[0] || ev->location[0] || ev->date[0]) {
                out->event_count++;
            }
            p = obj_end + 1;
        }
    }

    if(!milestone[0] && out->event_count == 0) return false;

    map_status_to_step(
        milestone[0] ? milestone : out->events[0].desc,
        &out->step,
        out->status_label,
        sizeof(out->status_label),
        &out->has_exception);

    if(out->event_count > 0) {
        snprintf(out->last_location, sizeof(out->last_location), "%s", out->events[0].location);
        snprintf(out->last_date, sizeof(out->last_date), "%s", out->events[0].date);
    }
    return true;
}

static bool parse_17track_json(const char* raw, ColisModel* out) {
    if(!raw || !strstr(raw, "\"accepted\"")) return false;
    const char* end_all = raw + strlen(raw);

    const char* acc = find_json_value_start(raw, end_all, "accepted");
    const char* acc_end = (acc && *acc == '[') ? find_matching_delim(acc, '[', ']') : NULL;
    if(!acc || !acc_end || (acc_end - acc) < 10) return false;

    int cid = 0;
    if(json_extract_int(acc, acc_end, "carrier", &cid)) {
        map_17track_carrier_id(cid, out->carrier, sizeof(out->carrier));
    }

    // latest_status
    char st_str[32] = {0};
    const char* ls = find_json_value_start(acc, acc_end, "latest_status");
    const char* ls_end = (ls && *ls == '{') ? find_matching_delim(ls, '{', '}') : NULL;
    if(ls && ls_end) {
        json_extract_str(ls, ls_end, "status", st_str, sizeof(st_str));
    }

    // estimated_delivery_date
    const char* edd = find_json_value_start(acc, acc_end, "estimated_delivery_date");
    const char* edd_end = (edd && *edd == '{') ? find_matching_delim(edd, '{', '}') : NULL;
    if(edd && edd_end) {
        char from_dt[32] = {0};
        if(json_extract_str(edd, edd_end, "from", from_dt, sizeof(from_dt)) ||
           json_extract_str(edd, edd_end, "to", from_dt, sizeof(from_dt))) {
            format_iso_eta_fr(from_dt, out->eta, sizeof(out->eta));
        }
    }

    // latest_event
    out->event_count = 0;
    const char* le = find_json_value_start(acc, acc_end, "latest_event");
    const char* le_end = (le && *le == '{') ? find_matching_delim(le, '{', '}') : NULL;
    if(le && le_end) {
        TrackingEvent* ev = &out->events[0];
        char dt_raw[40] = {0};
        if(json_extract_str(le, le_end, "time_iso", dt_raw, sizeof(dt_raw)) ||
           json_extract_str(le, le_end, "time_utc", dt_raw, sizeof(dt_raw))) {
            format_iso_short(dt_raw, ev->date, sizeof(ev->date));
        }
        json_extract_str(le, le_end, "location", ev->location, sizeof(ev->location));
        json_extract_str(le, le_end, "description", ev->desc, sizeof(ev->desc));
        if(ev->desc[0] || ev->location[0]) {
            out->event_count = 1;
        }
    }

    // Full events inside tracking.providers[].events (only overwrite if non-empty)
    const char* ev_arr = find_json_value_start(acc, acc_end, "events");
    const char* ev_end = (ev_arr && *ev_arr == '[') ? find_matching_delim(ev_arr, '[', ']') : NULL;
    if(ev_arr && ev_end && (ev_end - ev_arr) > 10) {
        out->event_count = 0;
        const char* p = ev_arr + 1;
        while(p < ev_end && out->event_count < MAX_EVENTS) {
            const char* obj = strchr(p, '{');
            if(!obj || obj >= ev_end) break;
            const char* obj_end = find_matching_delim(obj, '{', '}');
            if(!obj_end || obj_end > ev_end) break;

            TrackingEvent* ev = &out->events[out->event_count];
            memset(ev, 0, sizeof(TrackingEvent));
            char dt_raw[40] = {0};
            if(json_extract_str(obj, obj_end, "time_iso", dt_raw, sizeof(dt_raw)) ||
               json_extract_str(obj, obj_end, "time_utc", dt_raw, sizeof(dt_raw))) {
                format_iso_short(dt_raw, ev->date, sizeof(ev->date));
            }
            json_extract_str(obj, obj_end, "location", ev->location, sizeof(ev->location));
            json_extract_str(obj, obj_end, "description", ev->desc, sizeof(ev->desc));
            if(ev->desc[0] || ev->location[0]) {
                out->event_count++;
            }
            p = obj_end + 1;
        }
    }

    if(!st_str[0] && out->event_count == 0) return false;

    map_status_to_step(
        st_str[0] ? st_str : out->events[0].desc,
        &out->step,
        out->status_label,
        sizeof(out->status_label),
        &out->has_exception);

    if(out->event_count > 0) {
        snprintf(out->last_location, sizeof(out->last_location), "%s", out->events[0].location);
        snprintf(out->last_date, sizeof(out->last_date), "%s", out->events[0].date);
    }
    return true;
}

static bool parse_laposte_json(const char* raw, ColisModel* out) {
    if(!raw || !strstr(raw, "\"shipment\"")) return false;
    const char* end_all = raw + strlen(raw);

    const char* ship = find_json_value_start(raw, end_all, "shipment");
    const char* ship_end = (ship && *ship == '{') ? find_matching_delim(ship, '{', '}') : NULL;
    if(!ship || !ship_end) return false;

    char prod[32] = {0};
    if(json_extract_str(ship, ship_end, "product", prod, sizeof(prod))) {
        map_courier_code_to_badge(prod, out->carrier, sizeof(out->carrier));
    } else {
        snprintf(out->carrier, sizeof(out->carrier), "COLIS");
    }

    bool is_final = false;
    json_extract_bool(ship, ship_end, "isFinal", &is_final);

    // Parse timeline steps (La Poste has 5 standard steps!)
    uint8_t active_step = 1;
    char step_label[32] = {0};
    const char* tl = find_json_value_start(ship, ship_end, "timeline");
    const char* tl_end = (tl && *tl == '[') ? find_matching_delim(tl, '[', ']') : NULL;
    if(tl && tl_end) {
        const char* p = tl + 1;
        while(p < tl_end) {
            const char* obj = strchr(p, '{');
            if(!obj || obj >= tl_end) break;
            const char* obj_end = find_matching_delim(obj, '{', '}');
            if(!obj_end || obj_end > tl_end) break;

            bool st_done = false;
            int id = 0;
            if(json_extract_bool(obj, obj_end, "status", &st_done) && st_done) {
                if(json_extract_int(obj, obj_end, "id", &id) && id >= 1 && id <= 5) {
                    active_step = (uint8_t)id;
                }
                json_extract_str(obj, obj_end, "shortLabel", step_label, sizeof(step_label));
            }
            p = obj_end + 1;
        }
    }

    // Parse events
    out->event_count = 0;
    const char* ev_arr = find_json_value_start(ship, ship_end, "event");
    const char* ev_end = (ev_arr && *ev_arr == '[') ? find_matching_delim(ev_arr, '[', ']') : NULL;
    if(ev_arr && ev_end) {
        const char* p = ev_arr + 1;
        while(p < ev_end && out->event_count < MAX_EVENTS) {
            const char* obj = strchr(p, '{');
            if(!obj || obj >= ev_end) break;
            const char* obj_end = find_matching_delim(obj, '{', '}');
            if(!obj_end || obj_end > ev_end) break;

            TrackingEvent* ev = &out->events[out->event_count];
            memset(ev, 0, sizeof(TrackingEvent));
            char dt_raw[40] = {0};
            if(json_extract_str(obj, obj_end, "date", dt_raw, sizeof(dt_raw))) {
                format_iso_short(dt_raw, ev->date, sizeof(ev->date));
            }
            json_extract_str(obj, obj_end, "label", ev->desc, sizeof(ev->desc));
            snprintf(ev->location, sizeof(ev->location), "La Poste");
            if(ev->desc[0]) {
                out->event_count++;
            }
            p = obj_end + 1;
        }
    }

    out->step = is_final ? 5 : active_step;
    if(is_final) {
        snprintf(out->status_label, sizeof(out->status_label), "Livre !");
    } else if(step_label[0]) {
        snprintf(out->status_label, sizeof(out->status_label), "%.23s", step_label);
    } else {
        map_status_to_step(
            out->event_count > 0 ? out->events[0].desc : "in_transit",
            &out->step,
            out->status_label,
            sizeof(out->status_label),
            &out->has_exception);
    }

    if(out->event_count > 0) {
        snprintf(out->last_date, sizeof(out->last_date), "%s", out->events[0].date);
        snprintf(out->last_location, sizeof(out->last_location), "%.27s", out->events[0].desc);
    }
    return true;
}

static bool parse_cainiao_json(const char* raw, ColisModel* out) {
    if(!raw || !strstr(raw, "\"detailList\"")) return false;
    const char* end_all = raw + strlen(raw);

    const char* dl = find_json_value_start(raw, end_all, "detailList");
    const char* dl_end = (dl && *dl == '[') ? find_matching_delim(dl, '[', ']') : NULL;
    if(!dl || !dl_end || (dl_end - dl) < 10) return false; // empty detailList:[]

    char status_raw[32] = {0};
    json_extract_str(raw, dl, "status", status_raw, sizeof(status_raw));

    out->event_count = 0;
    const char* p = dl + 1;
    while(p < dl_end && out->event_count < MAX_EVENTS) {
        const char* obj = strchr(p, '{');
        if(!obj || obj >= dl_end) break;
        const char* obj_end = find_matching_delim(obj, '{', '}');
        if(!obj_end || obj_end > dl_end) break;

        TrackingEvent* ev = &out->events[out->event_count];
        memset(ev, 0, sizeof(TrackingEvent));
        char dt_raw[40] = {0};
        if(json_extract_str(obj, obj_end, "timeStr", dt_raw, sizeof(dt_raw))) {
            format_iso_short(dt_raw, ev->date, sizeof(ev->date));
        }
        if(!json_extract_str(obj, obj_end, "standerdDesc", ev->desc, sizeof(ev->desc))) {
            json_extract_str(obj, obj_end, "desc", ev->desc, sizeof(ev->desc));
        }
        json_extract_str(obj, obj_end, "place", ev->location, sizeof(ev->location));
        if(ev->desc[0]) {
            out->event_count++;
        }
        p = obj_end + 1;
    }

    if(out->event_count == 0) return false;

    snprintf(out->carrier, sizeof(out->carrier), "CAIN");
    map_status_to_step(
        status_raw[0] ? status_raw : out->events[0].desc,
        &out->step,
        out->status_label,
        sizeof(out->status_label),
        &out->has_exception);
    snprintf(out->last_date, sizeof(out->last_date), "%s", out->events[0].date);
    snprintf(
        out->last_location,
        sizeof(out->last_location),
        "%.27s",
        out->events[0].location[0] ? out->events[0].location : out->events[0].desc);
    return true;
}

static bool parse_custom_json(const char* raw, ColisModel* out) {
    if(!raw || !strchr(raw, '{')) return false;
    const char* end_all = raw + strlen(raw);

    char st[32] = {0};
    char carrier[16] = {0};
    int step = 0;

    if(json_extract_str(raw, end_all, "carrier", carrier, sizeof(carrier))) {
        map_courier_code_to_badge(carrier, out->carrier, sizeof(out->carrier));
    }
    bool got_status = json_extract_str(raw, end_all, "status", st, sizeof(st));
    bool got_step = json_extract_int(raw, end_all, "step", &step);
    if(!got_status && !got_step) return false;

    if(got_status) {
        map_status_to_step(
            st, &out->step, out->status_label, sizeof(out->status_label), &out->has_exception);
        snprintf(out->status_label, sizeof(out->status_label), "%.23s", st);
    }
    if(got_step && step >= 1 && step <= 5) {
        out->step = (uint8_t)step;
    }

    json_extract_str(raw, end_all, "eta", out->eta, sizeof(out->eta));
    json_extract_str(raw, end_all, "location", out->last_location, sizeof(out->last_location));
    json_extract_str(raw, end_all, "date", out->last_date, sizeof(out->last_date));

    out->event_count = 0;
    const char* ev_arr = find_json_value_start(raw, end_all, "events");
    const char* ev_end = (ev_arr && *ev_arr == '[') ? find_matching_delim(ev_arr, '[', ']') : NULL;
    if(ev_arr && ev_end) {
        const char* p = ev_arr + 1;
        while(p < ev_end && out->event_count < MAX_EVENTS) {
            const char* obj = strchr(p, '{');
            if(!obj || obj >= ev_end) break;
            const char* obj_end = find_matching_delim(obj, '{', '}');
            if(!obj_end || obj_end > ev_end) break;

            TrackingEvent* ev = &out->events[out->event_count];
            memset(ev, 0, sizeof(TrackingEvent));
            json_extract_str(obj, obj_end, "date", ev->date, sizeof(ev->date));
            if(!json_extract_str(obj, obj_end, "loc", ev->location, sizeof(ev->location))) {
                json_extract_str(obj, obj_end, "location", ev->location, sizeof(ev->location));
            }
            if(!json_extract_str(obj, obj_end, "desc", ev->desc, sizeof(ev->desc))) {
                json_extract_str(obj, obj_end, "status", ev->desc, sizeof(ev->desc));
            }
            if(ev->desc[0] || ev->location[0]) out->event_count++;
            p = obj_end + 1;
        }
    }
    return true;
}

// ---------------------------------------------------------------------------
// Jingle: Pleasant delivery chime on Flipper speaker
// ---------------------------------------------------------------------------
static void chime_note(ColisApp* app, float freq_hz, uint32_t ms, float vol) {
    if(!app->running) return;
    if(freq_hz <= 0.0f) {
        furi_hal_speaker_stop();
    } else {
        furi_hal_speaker_start(freq_hz, vol);
    }
    uint32_t elapsed = 0;
    while(elapsed < ms && app->running) {
        uint32_t s = (ms - elapsed > 20) ? 20 : (ms - elapsed);
        furi_delay_ms(s);
        elapsed += s;
    }
}

static void play_delivery_jingle(ColisApp* app) {
    if(!app->running) return;
    if(!furi_hal_speaker_acquire(500)) return;

    const float v = 0.8f;
    // Crisp upbeat 4-note doorbell/parcel arpeggio (C5 -> E5 -> G5 -> C6)
    chime_note(app, 523.25f, 110, v);
    chime_note(app, 0.0f, 20, v);
    chime_note(app, 659.25f, 110, v);
    chime_note(app, 0.0f, 20, v);
    chime_note(app, 783.99f, 120, v);
    chime_note(app, 0.0f, 25, v);
    chime_note(app, 1046.50f, 280, v);

    furi_hal_speaker_stop();
    furi_hal_speaker_release();
}

// ---------------------------------------------------------------------------
// Model sync & WiFi connection
// ---------------------------------------------------------------------------
static void sync_model_header(ColisApp* app) {
    with_view_model(
        app->main_view,
        ColisModel * m,
        {
            if(app->parcel_count == 0) {
                snprintf(m->carrier, sizeof(m->carrier), "%s", TR("COLIS", "TRACK"));
                snprintf(
                    m->parcel_name,
                    sizeof(m->parcel_name),
                    "%s",
                    TR("Suivi Colis", "Parcel Track"));
                m->tracking_num[0] = '\0';
                m->no_parcels = true;
            } else {
                const ParcelEntry* pe = &app->parcels[app->active_parcel];
                snprintf(m->parcel_name, sizeof(m->parcel_name), "%s", pe->name);
                snprintf(m->tracking_num, sizeof(m->tracking_num), "%s", pe->number);
                if(m->carrier[0] == '\0') {
                    detect_carrier_from_number(pe->number, m->carrier, sizeof(m->carrier));
                }
                m->no_parcels = false;
            }
            m->alert_enabled = app->alert_enabled;
            m->auto_refresh = app->auto_refresh;
            m->lang_en = app->lang_en;
            m->countdown = app->countdown;
        },
        true);
}

static void set_status(ColisApp* app, const char* msg, bool loading) {
    with_view_model(
        app->main_view,
        ColisModel * m,
        {
            snprintf(m->status_msg, sizeof(m->status_msg), "%s", msg);
            m->loading = loading;
            m->alert_enabled = app->alert_enabled;
            m->auto_refresh = app->auto_refresh;
            m->countdown = app->countdown;
        },
        true);
}

static bool ensure_board_and_wifi(ColisApp* app) {
    set_status(app, TR("Ping module WiFi...", "Ping WiFi board..."), true);
    app->fhttp->last_response[0] = '\0';
    flipper_http_send_command(app->fhttp, HTTP_CMD_PING);
    if(!wait_for_response_line(app, 2500) || strstr(app->fhttp->last_response, "[PONG]") == NULL) {
        set_status(app, TR("Module WiFi non detecte", "WiFi board not found"), false);
        with_view_model(app->main_view, ColisModel * m, { m->wifi_ok = false; }, true);
        return false;
    }

    app->fhttp->last_response[0] = '\0';
    flipper_http_send_command(app->fhttp, HTTP_CMD_STATUS);
    if(wait_for_response_line(app, 2000) && strstr(app->fhttp->last_response, "true") != NULL) {
        with_view_model(app->main_view, ColisModel * m, { m->wifi_ok = true; }, true);
        return true;
    }

    set_status(app, TR("Connexion WiFi...", "Connecting WiFi..."), true);
    if(strlen(app->ssid) > 0) {
        app->fhttp->last_response[0] = '\0';
        flipper_http_save_wifi(app->fhttp, app->ssid, app->password);
        wait_for_response_line(app, 6000);
        furi_delay_ms(500);
    }

    app->fhttp->last_response[0] = '\0';
    flipper_http_send_command(app->fhttp, HTTP_CMD_WIFI_CONNECT);
    wait_for_response_line(app, 8000);
    furi_delay_ms(400);

    for(int attempt = 0; attempt < 3 && app->running; attempt++) {
        app->fhttp->last_response[0] = '\0';
        flipper_http_send_command(app->fhttp, HTTP_CMD_STATUS);
        if(wait_for_response_line(app, 2000) &&
           strstr(app->fhttp->last_response, "true") != NULL) {
            with_view_model(app->main_view, ColisModel * m, { m->wifi_ok = true; }, true);
            return true;
        }
        furi_delay_ms(500);
    }

    set_status(app, TR("WiFi non connecte [Opt>]", "WiFi disconnected [Opt>]"), false);
    with_view_model(app->main_view, ColisModel * m, { m->wifi_ok = false; }, true);
    return false;
}

static ApiProvider resolve_provider(const ColisApp* app) {
    if(app->provider != ProviderAuto) return app->provider;
    if(app->api_key[0] == '\0') return ProviderCainiao;
    if(strncmp(app->api_key, "http://", 7) == 0 || strncmp(app->api_key, "https://", 8) == 0) {
        return ProviderCustom;
    }
    if(strncmp(app->api_key, "apik_", 5) == 0) return ProviderShip24;
    // Default keyed multi-carrier provider: Ship24
    return ProviderShip24;
}

static bool send_http_and_wait(
    ColisApp* app,
    HTTPMethod method,
    const char* url,
    const char* headers,
    const char* payload) {
    if(app->resp_buf) app->resp_buf[0] = '\0';
    app->resp_len = 0;
    app->in_http_body = false;
    app->http_done = false;
    app->http_error = false;
    app->fhttp->last_response[0] = '\0';

    if(!flipper_http_request(app->fhttp, method, url, headers, payload)) {
        return false;
    }
    return wait_http_complete(app, 18000);
}

static void do_fetch_parcel(ColisApp* app) {
    if(app->parcel_count == 0) {
        sync_model_header(app);
        return;
    }
    const ParcelEntry* pe = &app->parcels[app->active_parcel];
    sync_model_header(app);

    ApiProvider prov = resolve_provider(app);

    // If no API key is configured for non-Cainiao carrier (like UPS 1Z...), check WiFi & inform gently
    char guessed_carrier[8] = {0};
    detect_carrier_from_number(pe->number, guessed_carrier, sizeof(guessed_carrier));

    if(prov != ProviderCainiao && prov != ProviderCustom && app->api_key[0] == '\0') {
        with_view_model(
            app->main_view,
            ColisModel * m,
            {
                m->loading = false;
                m->needs_api_key = true;
                m->fetch_error = false;
                snprintf(
                    m->status_msg,
                    sizeof(m->status_msg),
                    "%s",
                    TR("Cle API requise [Opt>]", "API key needed [Opt>]"));
            },
            true);
        return;
    }

    if(!ensure_board_and_wifi(app)) {
        notification_message(app->notifications, &sequence_blink_red_100);
        return;
    }

    char load_txt[36];
    snprintf(load_txt, sizeof(load_txt), "%s %s...", TR("MAJ", "Sync"), PROVIDER_NAMES[prov]);
    set_status(app, load_txt, true);

    ColisModel parsed;
    memset(&parsed, 0, sizeof(parsed));
    snprintf(parsed.carrier, sizeof(parsed.carrier), "%s", guessed_carrier);
    snprintf(parsed.parcel_name, sizeof(parsed.parcel_name), "%s", pe->name);
    snprintf(parsed.tracking_num, sizeof(parsed.tracking_num), "%s", pe->number);

    bool ok = false;
    bool parsed_ok = false;
    char headers[256];
    char payload[192];
    char url[192];

    if(prov == ProviderShip24) {
        snprintf(
            headers,
            sizeof(headers),
            "{\"Content-Type\":\"application/json\",\"Authorization\":\"Bearer %s\"}",
            app->api_key);
        snprintf(payload, sizeof(payload), "{\"trackingNumber\":\"%s\"}", pe->number);
        ok = send_http_and_wait(app, POST, SHIP24_API_URL, headers, payload);
        const char* body = (app->resp_len > 20) ? app->resp_buf : app->fhttp->last_response;
        if(ok) parsed_ok = parse_ship24_json(body, &parsed);
    } else if(prov == Provider17Track) {
        snprintf(
            headers,
            sizeof(headers),
            "{\"Content-Type\":\"application/json\",\"17token\":\"%s\"}",
            app->api_key);
        snprintf(payload, sizeof(payload), "[{\"number\":\"%s\"}]", pe->number);
        ok = send_http_and_wait(app, POST, TRACK17_INFO_URL, headers, payload);
        const char* body = (app->resp_len > 20) ? app->resp_buf : app->fhttp->last_response;
        if(ok) parsed_ok = parse_17track_json(body, &parsed);
        // Auto-register if 17TRACK says not registered yet, then fetch info
        if(ok && !parsed_ok && body && strstr(body, "\"rejected\"")) {
            set_status(app, "Enreg. 17TRACK...", true);
            if(send_http_and_wait(app, POST, TRACK17_REG_URL, headers, payload)) {
                furi_delay_ms(1200);
                ok = send_http_and_wait(app, POST, TRACK17_INFO_URL, headers, payload);
                body = (app->resp_len > 20) ? app->resp_buf : app->fhttp->last_response;
                if(ok) parsed_ok = parse_17track_json(body, &parsed);
            }
        }
    } else if(prov == ProviderLaPoste) {
        snprintf(
            headers,
            sizeof(headers),
            "{\"Accept\":\"application/json\",\"X-Okapi-Key\":\"%s\"}",
            app->api_key);
        snprintf(
            url,
            sizeof(url),
            "%s%s?lang=%s",
            LAPOSTE_API_BASE,
            pe->number,
            g_lang_en ? "en_GB" : "fr_FR");
        ok = send_http_and_wait(app, GET, url, headers, NULL);
        const char* body = (app->resp_len > 20) ? app->resp_buf : app->fhttp->last_response;
        if(ok) parsed_ok = parse_laposte_json(body, &parsed);
    } else if(prov == ProviderCustom) {
        snprintf(url, sizeof(url), "%s%s", app->api_key, pe->number);
        ok = send_http_and_wait(app, GET, url, "{\"Accept\":\"application/json\"}", NULL);
        const char* body = (app->resp_len > 20) ? app->resp_buf : app->fhttp->last_response;
        if(ok) parsed_ok = parse_custom_json(body, &parsed);
    } else {
        // ProviderCainiao (free, zero API key!)
        snprintf(
            url,
            sizeof(url),
            "%s%s",
            g_lang_en ? CAINIAO_API_BASE_EN : CAINIAO_API_BASE_FR,
            pe->number);
        ok = send_http_and_wait(app, GET, url, "{\"Accept\":\"application/json\"}", NULL);
        const char* body = (app->resp_len > 20) ? app->resp_buf : app->fhttp->last_response;
        if(ok) parsed_ok = parse_cainiao_json(body, &parsed);
    }

    if(parsed_ok) {
        if(!g_lang_en) {
            localize_model_fr(&parsed);
        }
        DateTime dt;
        furi_hal_rtc_get_datetime(&dt);
        snprintf(parsed.last_update, sizeof(parsed.last_update), "%02u:%02u", dt.hour, dt.minute);
        app->countdown = AUTO_REFRESH_SEC;

        // Detect status/event change to trigger alert
        bool status_changed = false;
        if(app->prev_step > 0 &&
           (parsed.step != app->prev_step || (parsed.last_date[0] && app->prev_date[0] &&
                                              strcmp(parsed.last_date, app->prev_date) != 0))) {
            status_changed = true;
        }
        app->prev_step = parsed.step;
        snprintf(app->prev_date, sizeof(app->prev_date), "%s", parsed.last_date);

        save_parcel_cache(&parsed);

        with_view_model(
            app->main_view,
            ColisModel * m,
            {
                bool keep_hist = m->history_mode;
                uint8_t keep_idx = m->history_idx;
                memcpy(m, &parsed, sizeof(ColisModel));
                m->has_data = true;
                m->no_parcels = false;
                m->is_cached = false;
                m->needs_api_key = false;
                m->fetch_error = false;
                m->loading = false;
                m->wifi_ok = true;
                m->alert_enabled = app->alert_enabled;
                m->auto_refresh = app->auto_refresh;
                m->lang_en = app->lang_en;
                m->countdown = app->countdown;
                m->history_mode = keep_hist;
                m->history_idx = (keep_idx < m->event_count) ? keep_idx : 0;
            },
            true);

        if(status_changed) {
            if(app->alert_enabled) {
                notification_message(app->notifications, &sequence_double_vibro);
                notification_message(
                    app->notifications,
                    parsed.step == 5 ? &sequence_blink_green_100 : &sequence_blink_blue_100);
            }
            if(app->jingle_enabled) {
                play_delivery_jingle(app);
            }
        } else {
            notification_message(app->notifications, &sequence_blink_green_100);
        }
    } else {
        bool need_key_hint =
            (prov == ProviderCainiao && app->api_key[0] == '\0' &&
             strcmp(guessed_carrier, "CAIN") != 0);
        with_view_model(
            app->main_view,
            ColisModel * m,
            {
                m->loading = false;
                m->wifi_ok = true;
                m->needs_api_key = need_key_hint;
                m->fetch_error = !need_key_hint;
                if(need_key_hint) {
                    snprintf(
                        m->status_msg,
                        sizeof(m->status_msg),
                        "%s",
                        TR("Cle Ship24/17T [Opt>]", "Ship24/17T key [Opt>]"));
                } else {
                    snprintf(
                        m->status_msg,
                        sizeof(m->status_msg),
                        "%s",
                        TR("Err API / Colis inconnu", "API err / Not found"));
                }
            },
            true);
        notification_message(app->notifications, &sequence_blink_red_100);
    }
}

// ---------------------------------------------------------------------------
// WiFi Scan & Save
// ---------------------------------------------------------------------------
static void scan_select_callback(void* context, uint32_t index) {
    ColisApp* app = (ColisApp*)context;
    if(index < app->scan_count) {
        strncpy(app->ssid, app->scan_ssids[index], SSID_MAX_LEN - 1);
        app->ssid[SSID_MAX_LEN - 1] = '\0';
        app->text_mode = TextModePass;
        g_active_text_mode = TextModePass;
        strncpy(app->text_buf, app->password, PASS_MAX_LEN - 1);
        app->text_buf[PASS_MAX_LEN - 1] = '\0';
        text_input_set_header_text(app->text_input, TR("Mot de passe WiFi:", "WiFi password:"));
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewTextInput);
    }
}

static void do_wifi_scan(ColisApp* app) {
    set_status(app, TR("Scan WiFi en cours...", "Scanning WiFi..."), true);
    app->fhttp->last_response[0] = '\0';
    flipper_http_send_command(app->fhttp, HTTP_CMD_PING);
    if(!wait_for_response_line(app, 2000) || strstr(app->fhttp->last_response, "[PONG]") == NULL) {
        set_status(app, TR("Module WiFi non detecte", "WiFi board not found"), false);
        return;
    }

    if(app->resp_buf) app->resp_buf[0] = '\0';
    app->resp_len = 0;
    app->in_http_body = false;
    app->http_done = false;
    app->http_error = false;
    app->fhttp->last_response[0] = '\0';

    flipper_http_send_command(app->fhttp, HTTP_CMD_SCAN);
    wait_http_complete(app, 12000);

    const char* raw = (app->resp_len > 2) ? app->resp_buf : app->fhttp->last_response;
    app->scan_count = 0;

    if(raw && raw[0] != '\0') {
        const char* p = raw;
        while(*p && app->scan_count < MAX_SCAN_NETS) {
            while(*p == ' ' || *p == ',' || *p == '[' || *p == ']' || *p == '"' || *p == '\n' ||
                  *p == '\r') {
                p++;
            }
            if(!*p) break;
            const char* start = p;
            while(*p && *p != ',' && *p != '"' && *p != ']' && *p != '\n' && *p != '\r') {
                p++;
            }
            size_t len = (size_t)(p - start);
            if(len > 0 && strncmp(start, "[ERROR]", 7) != 0) {
                if(len >= SSID_MAX_LEN) len = SSID_MAX_LEN - 1;
                memcpy(app->scan_ssids[app->scan_count], start, len);
                app->scan_ssids[app->scan_count][len] = '\0';
                trim_crlf(app->scan_ssids[app->scan_count]);
                if(strlen(app->scan_ssids[app->scan_count]) > 0) {
                    app->scan_count++;
                }
            }
        }
    }

    submenu_reset(app->scan_menu);
    submenu_set_header(app->scan_menu, TR("Choisir un WiFi:", "Choose WiFi:"));
    if(app->scan_count == 0) {
        submenu_add_item(
            app->scan_menu, TR("(Aucun reseau trouve)", "(No networks found)"), 99, NULL, NULL);
    } else {
        for(uint8_t i = 0; i < app->scan_count; i++) {
            submenu_add_item(app->scan_menu, app->scan_ssids[i], i, scan_select_callback, app);
        }
    }

    set_status(app, "", false);
    view_dispatcher_switch_to_view(app->view_dispatcher, ViewWifiScan);
}

static void do_wifi_save_and_connect(ColisApp* app) {
    save_wifi_config(app);
    view_dispatcher_switch_to_view(app->view_dispatcher, ViewMain);
    set_status(app, TR("Sauvegarde WiFi...", "Saving WiFi..."), true);

    app->fhttp->last_response[0] = '\0';
    flipper_http_send_command(app->fhttp, HTTP_CMD_PING);
    if(!wait_for_response_line(app, 2000) || strstr(app->fhttp->last_response, "[PONG]") == NULL) {
        set_status(app, TR("Module WiFi non detecte", "WiFi board not found"), false);
        return;
    }

    app->fhttp->last_response[0] = '\0';
    flipper_http_save_wifi(app->fhttp, app->ssid, app->password);
    wait_for_response_line(app, 8000);
    furi_delay_ms(400);

    do_fetch_parcel(app);
}

// ---------------------------------------------------------------------------
// Worker Thread & Periodic Auto-Refresh Timer
// ---------------------------------------------------------------------------
static int32_t colis_worker(void* context) {
    ColisApp* app = (ColisApp*)context;

    // Fetch on startup only if we have a parcel AND an API key or a Cainiao number
    if(app->parcel_count > 0) {
        const ParcelEntry* pe = &app->parcels[app->active_parcel];
        char carrier[8] = {0};
        detect_carrier_from_number(pe->number, carrier, sizeof(carrier));
        if(app->api_key[0] != '\0' || strcmp(carrier, "CAIN") == 0) {
            app->busy = true;
            do_fetch_parcel(app);
            app->busy = false;
        }
    }

    while(app->running) {
        uint32_t flags = furi_thread_flags_wait(
            AppEvtRefresh | AppEvtWifiSave | AppEvtWifiScan | AppEvtPlayJingle | AppEvtStop,
            FuriFlagWaitAny,
            500);
        if((flags & FuriFlagError) != 0) {
            continue;
        }
        if(flags & AppEvtStop) {
            break;
        }

        app->busy = true;
        if(flags & AppEvtWifiSave) {
            do_wifi_save_and_connect(app);
        } else if(flags & AppEvtWifiScan) {
            do_wifi_scan(app);
        } else if(flags & AppEvtPlayJingle) {
            play_delivery_jingle(app);
        } else if(flags & AppEvtRefresh) {
            do_fetch_parcel(app);
        }
        app->busy = false;
    }

    return 0;
}

static void tick_timer_callback(void* context) {
    ColisApp* app = (ColisApp*)context;
    if(!app || !app->running || !app->auto_refresh || app->busy || app->parcel_count == 0) return;

    if(app->countdown > 0) {
        app->countdown--;
    }

    if(app->countdown == 0) {
        app->countdown = AUTO_REFRESH_SEC;
        furi_thread_flags_set(app->worker_thread_id, AppEvtRefresh);
    }
}

// ---------------------------------------------------------------------------
// Pixel-Art Icons & Crisp 128x64 UI Drawing
// ---------------------------------------------------------------------------
static void draw_wifi_icon(Canvas* canvas, int x, int y) {
    canvas_draw_line(canvas, x + 1, y, x + 5, y);
    canvas_draw_dot(canvas, x, y + 1);
    canvas_draw_dot(canvas, x + 6, y + 1);
    canvas_draw_line(canvas, x + 2, y + 2, x + 4, y + 2);
    canvas_draw_dot(canvas, x + 1, y + 3);
    canvas_draw_dot(canvas, x + 5, y + 3);
    canvas_draw_dot(canvas, x + 3, y + 5);
}

static void draw_bell_icon(Canvas* canvas, int x, int y) {
    canvas_draw_dot(canvas, x + 2, y);
    canvas_draw_line(canvas, x + 1, y + 1, x + 3, y + 1);
    canvas_draw_line(canvas, x + 1, y + 2, x + 3, y + 2);
    canvas_draw_line(canvas, x, y + 3, x + 4, y + 3);
    canvas_draw_line(canvas, x, y + 4, x + 4, y + 4);
    canvas_draw_dot(canvas, x + 2, y + 5);
}

static void draw_box_icon(Canvas* canvas, int x, int y) {
    // 5x5 mini parcel box icon
    canvas_draw_frame(canvas, x, y, 5, 5);
    canvas_draw_line(canvas, x + 2, y, x + 2, y + 2);
}

static void draw_pin_icon(Canvas* canvas, int x, int y) {
    // 5x6 mini location pin icon
    canvas_draw_line(canvas, x + 1, y, x + 3, y);
    canvas_draw_dot(canvas, x, y + 1);
    canvas_draw_dot(canvas, x + 4, y + 1);
    canvas_draw_dot(canvas, x, y + 2);
    canvas_draw_dot(canvas, x + 2, y + 2);
    canvas_draw_dot(canvas, x + 4, y + 2);
    canvas_draw_line(canvas, x + 1, y + 3, x + 3, y + 3);
    canvas_draw_dot(canvas, x + 2, y + 4);
    canvas_draw_dot(canvas, x + 2, y + 5);
}

static void draw_progress_timeline(Canvas* canvas, uint8_t step) {
    // 5-step progress bar directly inspired by UPS tracking timeline
    const int xs[5] = {12, 38, 64, 90, 116};
    const int cy = 27;

    // Connecting lines between steps
    for(int i = 0; i < 4; i++) {
        int x1 = xs[i] + 3;
        int x2 = xs[i + 1] - 3;
        if((i + 1) < (int)step) {
            // Solid 2px completed bar
            canvas_draw_line(canvas, x1, cy, x2, cy);
            canvas_draw_line(canvas, x1, cy + 1, x2, cy + 1);
        } else {
            // Dotted remaining track
            for(int x = x1; x <= x2; x += 2) {
                canvas_draw_dot(canvas, x, cy);
            }
        }
    }

    // 5 nodes
    for(int i = 0; i < 5; i++) {
        int s = i + 1;
        if(s < (int)step) {
            // Completed: solid disc (radius 2)
            canvas_draw_disc(canvas, xs[i], cy, 2);
        } else if(s == (int)step) {
            // Current step: crisp double ring (radius 4 outer, white inner, black center dot)
            canvas_draw_disc(canvas, xs[i], cy, 4);
            canvas_set_color(canvas, ColorWhite);
            canvas_draw_disc(canvas, xs[i], cy, 2);
            canvas_set_color(canvas, ColorBlack);
            canvas_draw_dot(canvas, xs[i], cy);
        } else {
            // Upcoming: small hollow circle
            canvas_set_color(canvas, ColorWhite);
            canvas_draw_disc(canvas, xs[i], cy, 2);
            canvas_set_color(canvas, ColorBlack);
            canvas_draw_circle(canvas, xs[i], cy, 2);
        }
    }
}

#define SIDE_PILL_W 34

static uint16_t draw_left_pill(Canvas* canvas, const char* label) {
    canvas_set_font(canvas, FontSecondary);
    uint16_t tw = canvas_string_width(canvas, label);
    uint16_t w = tw + 11;
    if(w < SIDE_PILL_W) w = SIDE_PILL_W;
    int y = 53;
    int h = 11;

    canvas_set_color(canvas, ColorBlack);
    canvas_draw_rbox(canvas, 0, y, w, h, 2);

    canvas_set_color(canvas, ColorWhite);
    canvas_draw_dot(canvas, 3, y + 5);
    canvas_draw_line(canvas, 4, y + 4, 4, y + 6);
    canvas_draw_line(canvas, 5, y + 3, 5, y + 7);

    int text_cx = 7 + (w - 9) / 2;
    canvas_draw_str_aligned(canvas, text_cx, y + 9, AlignCenter, AlignBottom, label);
    canvas_set_color(canvas, ColorBlack);
    return w;
}

static uint16_t draw_right_pill(Canvas* canvas, const char* label) {
    canvas_set_font(canvas, FontSecondary);
    uint16_t tw = canvas_string_width(canvas, label);
    uint16_t w = tw + 11;
    if(w < SIDE_PILL_W) w = SIDE_PILL_W;
    int x = 128 - w;
    int y = 53;
    int h = 11;

    canvas_set_color(canvas, ColorBlack);
    canvas_draw_rbox(canvas, x, y, w, h, 2);

    canvas_set_color(canvas, ColorWhite);
    int text_cx = x + 2 + (w - 9) / 2;
    canvas_draw_str_aligned(canvas, text_cx, y + 9, AlignCenter, AlignBottom, label);
    int ax = 128 - 4;
    canvas_draw_dot(canvas, ax, y + 5);
    canvas_draw_line(canvas, ax - 1, y + 4, ax - 1, y + 6);
    canvas_draw_line(canvas, ax - 2, y + 3, ax - 2, y + 7);
    canvas_set_color(canvas, ColorBlack);
    return w;
}

static void draw_center_pill(
    Canvas* canvas,
    const char* label,
    bool filled,
    bool show_ok_dot,
    uint16_t left_w,
    uint16_t right_w) {
    canvas_set_font(canvas, FontSecondary);
    uint16_t tw = canvas_string_width(canvas, label);
    uint16_t dot_w = show_ok_dot ? 6 : 0;
    uint16_t w = tw + dot_w + 8;
    uint16_t max_side = (left_w > right_w) ? left_w : right_w;
    int max_w = 128 - 2 * ((int)max_side + 2);
    if((int)w > max_w) w = (uint16_t)max_w;
    int x = (128 - (int)w) / 2;
    int y = 53;
    int h = 11;

    canvas_set_color(canvas, ColorBlack);
    if(filled) {
        canvas_draw_rbox(canvas, x, y, w, h, 2);
        canvas_set_color(canvas, ColorWhite);
    } else {
        canvas_draw_rframe(canvas, x, y, w, h, 2);
    }

    if(show_ok_dot) {
        int content_w = (int)tw + 6;
        int sx = x + ((int)w - content_w) / 2;
        canvas_draw_box(canvas, sx, y + 4, 3, 3);
        canvas_draw_str(canvas, sx + 6, y + 9, label);
    } else {
        canvas_draw_str_aligned(canvas, x + (int)w / 2, y + 9, AlignCenter, AlignBottom, label);
    }
    canvas_set_color(canvas, ColorBlack);
}

static void split_date_time(
    const char* src,
    char* date_out,
    size_t date_sz,
    char* time_out,
    size_t time_sz) {
    date_out[0] = '\0';
    time_out[0] = '\0';
    if(!src || !*src) return;

    // Locate DD/MM and split at the space right after MM
    const char* slash = strchr(src, '/');
    if(slash && isdigit((unsigned char)slash[1]) && isdigit((unsigned char)slash[2])) {
        const char* after = slash + 3;
        while(*after && *after != ' ')
            after++;
        size_t dlen = (size_t)(after - src);
        if(dlen >= date_sz) dlen = date_sz - 1;
        memcpy(date_out, src, dlen);
        date_out[dlen] = '\0';
        while(*after == ' ')
            after++;
        snprintf(time_out, time_sz, "%s", after);
        return;
    }
    snprintf(date_out, date_sz, "%s", src);
}

static int draw_date_pill(Canvas* canvas, int x, int baseline_y, const char* date_str) {
    if(!date_str || !*date_str) return 0;
    canvas_set_font(canvas, FontSecondary);
    int tw = (int)canvas_string_width(canvas, date_str);
    int w = tw + 4;
    int pill_y = baseline_y - 8; // 9px tall: 1px top border + 7px text + 1px bottom border

    canvas_set_color(canvas, ColorBlack);
    canvas_draw_rbox(canvas, x, pill_y, w, 9, 1);
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_str(canvas, x + 2, baseline_y, date_str);
    canvas_set_color(canvas, ColorBlack);
    return w;
}

static void draw_clipped_str(Canvas* canvas, int x, int y, int max_w, const char* str) {
    if(!str || !*str) return;
    char buf[48];
    snprintf(buf, sizeof(buf), "%s", str);
    size_t len = strlen(buf);
    while(len > 1 && (int)canvas_string_width(canvas, buf) > max_w) {
        buf[--len] = '\0';
    }
    canvas_draw_str(canvas, x, y, buf);
}

static void main_view_draw_cb(Canvas* canvas, void* model_ptr) {
    const ColisModel* m = (const ColisModel*)model_ptr;
    canvas_clear(canvas);

    // Top inverted header bar (y=0..11)
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_box(canvas, 0, 0, 128, 12);

    // Carrier pill badge
    canvas_set_font(canvas, FontSecondary);
    uint16_t badge_w = canvas_string_width(canvas, m->carrier) + 4;
    if(badge_w < 18) badge_w = 18;
    if(badge_w > 32) badge_w = 32;

    canvas_set_color(canvas, ColorWhite);
    canvas_draw_rbox(canvas, 2, 1, badge_w, 10, 1);
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_str(canvas, 4, 9, m->carrier);

    // Parcel name in header
    canvas_set_color(canvas, ColorWhite);
    draw_clipped_str(canvas, 2 + badge_w + 3, 9, 98 - (int)badge_w, m->parcel_name);

    // Right status icons inside header
    int icon_x = 120;
    if(m->has_exception || m->fetch_error) {
        canvas_draw_str_aligned(canvas, 126, 9, AlignRight, AlignBottom, "!");
        icon_x -= 7;
    }
    if(m->wifi_ok) {
        draw_wifi_icon(canvas, icon_x, 3);
        icon_x -= 8;
    }
    if(m->alert_enabled) {
        draw_bell_icon(canvas, icon_x + 1, 3);
    }

    canvas_set_color(canvas, ColorBlack);

    if(m->no_parcels) {
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(
            canvas, 64, 23, AlignCenter, AlignCenter, m->lang_en ? "No parcels" : "Aucun colis");
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, 64, 36, AlignCenter, AlignCenter, "1. WiFi & API [Opt>]");
        canvas_draw_str_aligned(
            canvas,
            64,
            46,
            AlignCenter,
            AlignCenter,
            m->lang_en ? "2. Add [OK / <List]" : "2. Ajouter [OK / <Colis]");
    } else if(!m->has_data) {
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(
            canvas,
            64,
            25,
            AlignCenter,
            AlignCenter,
            m->loading ? (m->lang_en ? "Tracking..." : "Suivi en cours...") : m->carrier);
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(
            canvas,
            64,
            37,
            AlignCenter,
            AlignCenter,
            m->status_msg[0] ? m->status_msg : m->tracking_num);
        if(m->status_msg[0]) {
            draw_clipped_str(canvas, 8, 48, 112, m->tracking_num);
        }
    } else if(m->history_mode && m->event_count > 0) {
        // History view: inverted dark pill for dates only, normal text for times & locations
        for(uint8_t row = 0; row < 2; row++) {
            uint8_t idx = m->history_idx + row;
            if(idx >= m->event_count) break;
            const TrackingEvent* ev = &m->events[idx];
            int y_top = (row == 0) ? 21 : 42;
            int y_bot = (row == 0) ? 30 : 51;

            int cx = 2;
            if(ev->date[0]) {
                char dpart[16], tpart[16];
                split_date_time(ev->date, dpart, sizeof(dpart), tpart, sizeof(tpart));
                cx += draw_date_pill(canvas, cx, y_top, dpart) + 2;
                if(tpart[0]) {
                    canvas_set_font(canvas, FontSecondary);
                    canvas_draw_str(canvas, cx, y_top, tpart);
                    cx += (int)canvas_string_width(canvas, tpart) + 3;
                }
            }
            if(ev->location[0] && cx < 120) {
                canvas_set_font(canvas, FontSecondary);
                draw_clipped_str(canvas, cx, y_top, 126 - cx, ev->location);
            }

            // Event description slightly indented with bullet
            canvas_set_font(canvas, FontSecondary);
            canvas_draw_box(canvas, 2, y_bot - 4, 2, 2);
            draw_clipped_str(canvas, 7, y_bot, 119, ev->desc[0] ? ev->desc : "-");

            if(row == 0 && (m->history_idx + 1) < m->event_count) {
                for(int x = 2; x < 126; x += 3) {
                    canvas_draw_dot(canvas, x, 32);
                }
            }
        }
    } else {
        // Summary view: Bold status + 5-step timeline + inverted dark badges for dates only
        canvas_set_font(canvas, FontPrimary);
        draw_clipped_str(canvas, 2, 21, 98, m->status_label);

        canvas_set_font(canvas, FontSecondary);
        char step_txt[10];
        snprintf(step_txt, sizeof(step_txt), "%u/5", m->step);
        canvas_draw_str_aligned(canvas, 126, 20, AlignRight, AlignBottom, step_txt);

        // 5-step timeline at y=27
        draw_progress_timeline(canvas, m->step);

        // Row 3 (baseline y=41, pill y=33..41): [box] Liv/ETA [Lun 04/01] avant/by 15:15
        draw_box_icon(canvas, 2, 35);
        if(m->eta[0]) {
            char dpart[18], tpart[20];
            split_date_time(m->eta, dpart, sizeof(dpart), tpart, sizeof(tpart));
            canvas_set_font(canvas, FontSecondary);
            const char* eta_lbl = m->lang_en ? "ETA" : "Liv";
            canvas_draw_str(canvas, 9, 41, eta_lbl);
            int cx = 9 + (int)canvas_string_width(canvas, eta_lbl) + 3;
            cx += draw_date_pill(canvas, cx, 41, dpart) + 3;
            if(tpart[0] && cx < 124) {
                canvas_set_font(canvas, FontSecondary);
                draw_clipped_str(canvas, cx, 41, 126 - cx, tpart);
            }
        } else if(m->event_count > 0 && m->events[0].desc[0]) {
            canvas_set_font(canvas, FontSecondary);
            draw_clipped_str(canvas, 10, 41, 116, m->events[0].desc);
        } else {
            canvas_set_font(canvas, FontSecondary);
            draw_clipped_str(canvas, 10, 41, 116, m->tracking_num);
        }

        // Row 4 (baseline y=51, pill y=43..51): [pin] Location  [30/12] 22:48
        draw_pin_icon(canvas, 2, 45);
        if(m->last_date[0]) {
            char dpart[16], tpart[16];
            split_date_time(m->last_date, dpart, sizeof(dpart), tpart, sizeof(tpart));
            canvas_set_font(canvas, FontSecondary);
            int dpill_w = (int)canvas_string_width(canvas, dpart) + 4;
            int time_w = tpart[0] ? ((int)canvas_string_width(canvas, tpart) + 2) : 0;
            int right_w = dpill_w + time_w;
            int date_x = 126 - right_w;

            if(m->last_location[0]) {
                int max_loc_w = date_x - 10 - 3;
                if(max_loc_w >= 12) {
                    draw_clipped_str(canvas, 10, 51, max_loc_w, m->last_location);
                }
            }
            int tx = date_x + draw_date_pill(canvas, date_x, 51, dpart) + 2;
            if(tpart[0]) {
                canvas_set_font(canvas, FontSecondary);
                canvas_draw_str(canvas, tx, 51, tpart);
            }
        } else if(m->last_location[0]) {
            canvas_set_font(canvas, FontSecondary);
            draw_clipped_str(canvas, 10, 51, 116, m->last_location);
        } else {
            canvas_set_font(canvas, FontSecondary);
            draw_clipped_str(canvas, 10, 51, 116, m->tracking_num);
        }
    }

    // Bottom 3-pill bar (y=53..63)
    uint16_t lw = draw_left_pill(canvas, m->lang_en ? "List" : "Colis");
    uint16_t rw = draw_right_pill(canvas, "Opt");

    if(m->loading) {
        draw_center_pill(canvas, m->lang_en ? "Sync..." : "MAJ...", true, false, lw, rw);
    } else if(m->needs_api_key) {
        draw_center_pill(canvas, m->lang_en ? "API Key" : "Cle API", true, false, lw, rw);
    } else if(m->fetch_error) {
        draw_center_pill(canvas, m->lang_en ? "! Net" : "! Reseau", true, false, lw, rw);
    } else if(m->history_mode && m->event_count > 0) {
        char mid[16];
        snprintf(
            mid,
            sizeof(mid),
            "%s %u/%u",
            m->lang_en ? "Log" : "Hist",
            m->history_idx + 1,
            m->event_count);
        draw_center_pill(canvas, mid, false, false, lw, rw);
    } else if(m->no_parcels) {
        draw_center_pill(canvas, m->lang_en ? "Add" : "Ajouter", false, true, lw, rw);
    } else if(m->is_cached && m->last_update[0]) {
        char mid[20];
        snprintf(mid, sizeof(mid), "%s %.5s", m->lang_en ? "Old" : "Mem", m->last_update);
        draw_center_pill(canvas, mid, false, true, lw, rw);
    } else if(m->has_data && m->last_update[0]) {
        draw_center_pill(canvas, m->last_update, false, true, lw, rw);
    } else {
        draw_center_pill(canvas, m->lang_en ? "Sync" : "Maj", false, true, lw, rw);
    }
}

// Forward declarations
static void rebuild_options_menu(ColisApp* app);
static void rebuild_parcels_menu(ColisApp* app);
static void select_active_parcel(ColisApp* app, uint8_t idx, bool trigger_fetch);
static void text_input_done_cb(void* context);

static bool main_view_input_cb(InputEvent* event, void* context) {
    ColisApp* app = (ColisApp*)context;

    // Long press OK: quick-switch to next parcel (or test chime if only 1 parcel)
    if(event->type == InputTypeLong && event->key == InputKeyOk) {
        if(!app->busy) {
            if(app->parcel_count > 1) {
                uint8_t next = (uint8_t)((app->active_parcel + 1) % app->parcel_count);
                select_active_parcel(app, next, true);
            } else {
                furi_thread_flags_set(app->worker_thread_id, AppEvtPlayJingle);
            }
        }
        return true;
    }

    if(event->type != InputTypeShort) return false;

    if(event->key == InputKeyOk) {
        if(!app->busy) {
            if(app->parcel_count == 0) {
                // Quick-add first parcel right from onboarding screen
                app->text_mode = TextModeNewParcelNum;
                g_active_text_mode = TextModeNewParcelNum;
                app->text_buf[0] = '\0';
                text_input_set_result_callback(
                    app->text_input, text_input_done_cb, app, app->text_buf, TRACK_NUM_LEN, false);
                text_input_set_header_text(
                    app->text_input, TR("Numero de suivi:", "Tracking number:"));
                view_dispatcher_switch_to_view(app->view_dispatcher, ViewTextInput);
            } else {
                app->countdown = AUTO_REFRESH_SEC;
                furi_thread_flags_set(app->worker_thread_id, AppEvtRefresh);
            }
        }
        return true;
    } else if(event->key == InputKeyLeft) {
        rebuild_parcels_menu(app);
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewParcelsMenu);
        return true;
    } else if(event->key == InputKeyRight) {
        rebuild_options_menu(app);
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewOptionsMenu);
        return true;
    } else if(event->key == InputKeyDown) {
        with_view_model(
            app->main_view,
            ColisModel * m,
            {
                if(m->event_count > 0) {
                    if(!m->history_mode) {
                        m->history_mode = true;
                        m->history_idx = 0;
                    } else if((m->history_idx + 1) < m->event_count) {
                        m->history_idx++;
                    }
                }
            },
            true);
        return true;
    } else if(event->key == InputKeyUp) {
        with_view_model(
            app->main_view,
            ColisModel * m,
            {
                if(m->history_mode) {
                    if(m->history_idx > 0) {
                        m->history_idx--;
                    } else {
                        m->history_mode = false;
                    }
                }
            },
            true);
        return true;
    } else if(event->key == InputKeyBack) {
        bool was_hist = false;
        with_view_model(
            app->main_view,
            ColisModel * m,
            {
                if(m->history_mode) {
                    m->history_mode = false;
                    was_hist = true;
                }
            },
            true);
        if(was_hist) return true;
        return false; // Let ViewDispatcher exit cleanly
    }

    return false;
}

// ---------------------------------------------------------------------------
// Parcel Switching, Menus & Text Input
// ---------------------------------------------------------------------------
static void select_active_parcel(ColisApp* app, uint8_t idx, bool trigger_fetch) {
    if(app->parcel_count == 0) {
        app->active_parcel = 0;
        app->prev_step = 0;
        app->prev_date[0] = '\0';
        with_view_model(
            app->main_view,
            ColisModel * m,
            {
                memset(m, 0, sizeof(ColisModel));
                snprintf(m->carrier, sizeof(m->carrier), "%s", TR("COLIS", "TRACK"));
                snprintf(
                    m->parcel_name,
                    sizeof(m->parcel_name),
                    "%s",
                    TR("Suivi Colis", "Parcel Track"));
                m->no_parcels = true;
                m->alert_enabled = app->alert_enabled;
                m->auto_refresh = app->auto_refresh;
                m->lang_en = app->lang_en;
                m->countdown = app->countdown;
            },
            true);
        return;
    }

    if(idx >= app->parcel_count) idx = 0;
    app->active_parcel = idx;
    app->prev_step = 0;
    app->prev_date[0] = '\0';

    const ParcelEntry* pe = &app->parcels[idx];
    with_view_model(
        app->main_view,
        ColisModel * m,
        {
            memset(m, 0, sizeof(ColisModel));
            detect_carrier_from_number(pe->number, m->carrier, sizeof(m->carrier));
            snprintf(m->parcel_name, sizeof(m->parcel_name), "%s", pe->name);
            snprintf(m->tracking_num, sizeof(m->tracking_num), "%s", pe->number);
            m->no_parcels = false;
            m->alert_enabled = app->alert_enabled;
            m->auto_refresh = app->auto_refresh;
            m->countdown = app->countdown;

            if(!load_parcel_cache(pe->number, m)) {
                snprintf(
                    m->status_msg,
                    sizeof(m->status_msg),
                    "%s",
                    TR("Appuyer OK pour MAJ", "Press OK to sync"));
            }
        },
        true);

    if(trigger_fetch && app->worker_thread_id) {
        furi_thread_flags_set(app->worker_thread_id, AppEvtRefresh);
    }
}

static void text_input_done_cb(void* context) {
    ColisApp* app = (ColisApp*)context;
    if(app->text_mode == TextModeSsid) {
        strncpy(app->ssid, app->text_buf, SSID_MAX_LEN - 1);
        app->ssid[SSID_MAX_LEN - 1] = '\0';
        trim_crlf(app->ssid);
        rebuild_options_menu(app);
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewOptionsMenu);
    } else if(app->text_mode == TextModePass) {
        strncpy(app->password, app->text_buf, PASS_MAX_LEN - 1);
        app->password[PASS_MAX_LEN - 1] = '\0';
        trim_crlf(app->password);
        furi_thread_flags_set(app->worker_thread_id, AppEvtWifiSave);
    } else if(app->text_mode == TextModeApiKey) {
        strncpy(app->api_key, app->text_buf, API_KEY_MAX_LEN - 1);
        app->api_key[API_KEY_MAX_LEN - 1] = '\0';
        sanitize_api_key(app->api_key);
        save_api_config(app);
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewMain);
        if(app->parcel_count > 0) {
            furi_thread_flags_set(app->worker_thread_id, AppEvtRefresh);
        }
    } else if(app->text_mode == TextModeNewParcelNum) {
        strncpy(app->pending_num, app->text_buf, TRACK_NUM_LEN - 1);
        app->pending_num[TRACK_NUM_LEN - 1] = '\0';
        sanitize_tracking_number(app->pending_num);
        if(app->pending_num[0] == '\0') {
            view_dispatcher_switch_to_view(
                app->view_dispatcher, app->parcel_count > 0 ? ViewParcelsMenu : ViewMain);
            return;
        }
        // Ask for friendly parcel name next
        app->text_mode = TextModeNewParcelName;
        g_active_text_mode = TextModeNewParcelName;
        char def_name[24];
        char carr[8];
        detect_carrier_from_number(app->pending_num, carr, sizeof(carr));
        snprintf(def_name, sizeof(def_name), "%s #%u", carr, app->parcel_count + 1);
        strncpy(app->text_buf, def_name, sizeof(app->text_buf) - 1);
        app->text_buf[sizeof(app->text_buf) - 1] = '\0';
        text_input_set_result_callback(
            app->text_input, text_input_done_cb, app, app->text_buf, PARCEL_NAME_LEN, false);
        text_input_set_header_text(app->text_input, TR("Nom du colis:", "Parcel name:"));
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewTextInput);
    } else if(app->text_mode == TextModeNewParcelName) {
        if(app->parcel_count < MAX_PARCELS) {
            ParcelEntry* e = &app->parcels[app->parcel_count];
            sanitize_parcel_name(app->text_buf);
            snprintf(
                e->name, sizeof(e->name), "%.23s", app->text_buf[0] ? app->text_buf : "Colis");
            snprintf(e->number, sizeof(e->number), "%.39s", app->pending_num);
            uint8_t new_idx = app->parcel_count++;
            save_parcels_config(app);
            select_active_parcel(app, new_idx, true);
        }
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewMain);
    } else if(app->text_mode == TextModeRenameParcel) {
        sanitize_parcel_name(app->text_buf);
        if(app->text_buf[0] != '\0' && app->active_parcel < app->parcel_count) {
            snprintf(
                app->parcels[app->active_parcel].name,
                sizeof(app->parcels[app->active_parcel].name),
                "%.23s",
                app->text_buf);
            save_parcels_config(app);
            sync_model_header(app);
        }
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewMain);
    } else if(app->text_mode == TextModeEditParcelNum) {
        sanitize_tracking_number(app->text_buf);
        if(app->text_buf[0] != '\0' && app->active_parcel < app->parcel_count) {
            snprintf(
                app->parcels[app->active_parcel].number,
                sizeof(app->parcels[app->active_parcel].number),
                "%.39s",
                app->text_buf);
            save_parcels_config(app);
            select_active_parcel(app, app->active_parcel, true);
        }
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewMain);
    }
}

static void options_menu_cb(void* context, uint32_t index) {
    ColisApp* app = (ColisApp*)context;
    switch(index) {
    case OptLang:
        app->lang_en = !app->lang_en;
        g_lang_en = app->lang_en;
        save_settings_config(app);
        sync_model_header(app);
        rebuild_options_menu(app);
        if(app->parcel_count > 0 && !app->busy) {
            furi_thread_flags_set(app->worker_thread_id, AppEvtRefresh);
        }
        break;
    case OptApiProvider:
        app->provider = (ApiProvider)((app->provider + 1) % ProviderCount);
        save_api_config(app);
        rebuild_options_menu(app);
        break;
    case OptApiKey:
        app->text_mode = TextModeApiKey;
        g_active_text_mode = TextModeApiKey;
        strncpy(app->text_buf, app->api_key, API_KEY_MAX_LEN - 1);
        app->text_buf[API_KEY_MAX_LEN - 1] = '\0';
        text_input_set_result_callback(
            app->text_input, text_input_done_cb, app, app->text_buf, TEXT_BUF_LEN, false);
        text_input_set_header_text(
            app->text_input,
            app->provider == ProviderCustom ?
                TR("URL Proxy (ex: https://...)", "Proxy URL (https://...)") :
                TR("Cle API (Ship24/17T/LaPoste):", "API Key (Ship24/17TRACK):"));
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewTextInput);
        break;
    case OptToggleAlert:
        app->alert_enabled = !app->alert_enabled;
        save_settings_config(app);
        sync_model_header(app);
        rebuild_options_menu(app);
        break;
    case OptToggleJingle:
        app->jingle_enabled = !app->jingle_enabled;
        save_settings_config(app);
        rebuild_options_menu(app);
        break;
    case OptToggleAutoRefresh:
        app->auto_refresh = !app->auto_refresh;
        app->countdown = AUTO_REFRESH_SEC;
        save_settings_config(app);
        sync_model_header(app);
        rebuild_options_menu(app);
        break;
    case OptToggleBacklight:
        app->backlight_always_on = !app->backlight_always_on;
        save_settings_config(app);
        notification_message(
            app->notifications,
            app->backlight_always_on ? &sequence_display_backlight_enforce_on :
                                       &sequence_display_backlight_enforce_auto);
        rebuild_options_menu(app);
        break;
    case OptTestJingle:
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewMain);
        if(!app->busy) {
            furi_thread_flags_set(app->worker_thread_id, AppEvtPlayJingle);
        }
        break;
    case OptWifiScan:
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewMain);
        furi_thread_flags_set(app->worker_thread_id, AppEvtWifiScan);
        break;
    case OptWifiSsid:
        app->text_mode = TextModeSsid;
        g_active_text_mode = TextModeSsid;
        strncpy(app->text_buf, app->ssid, SSID_MAX_LEN - 1);
        app->text_buf[SSID_MAX_LEN - 1] = '\0';
        text_input_set_result_callback(
            app->text_input, text_input_done_cb, app, app->text_buf, SSID_MAX_LEN, false);
        text_input_set_header_text(
            app->text_input, TR("Nom du reseau (SSID):", "WiFi network (SSID):"));
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewTextInput);
        break;
    case OptWifiPass:
        app->text_mode = TextModePass;
        g_active_text_mode = TextModePass;
        strncpy(app->text_buf, app->password, PASS_MAX_LEN - 1);
        app->text_buf[PASS_MAX_LEN - 1] = '\0';
        text_input_set_result_callback(
            app->text_input, text_input_done_cb, app, app->text_buf, PASS_MAX_LEN, false);
        text_input_set_header_text(app->text_input, TR("Mot de passe WiFi:", "WiFi password:"));
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewTextInput);
        break;
    case OptWifiConnect:
        furi_thread_flags_set(app->worker_thread_id, AppEvtWifiSave);
        break;
    default:
        break;
    }
}

static void rebuild_options_menu(ColisApp* app) {
    submenu_reset(app->options_menu);
    submenu_set_header(app->options_menu, "Options & WiFi");

    submenu_add_item(
        app->options_menu, TR("Langue: FR", "Lang: EN"), OptLang, options_menu_cb, app);

    char prov_lbl[32];
    snprintf(prov_lbl, sizeof(prov_lbl), "API: %s", PROVIDER_NAMES[app->provider]);
    submenu_add_item(app->options_menu, prov_lbl, OptApiProvider, options_menu_cb, app);

    submenu_add_item(
        app->options_menu,
        app->api_key[0] ? TR("Cle API: [OK] Modifier", "API Key: [OK] Edit") :
                          TR("Saisir Cle API...", "Enter API Key..."),
        OptApiKey,
        options_menu_cb,
        app);
    submenu_add_item(
        app->options_menu,
        app->alert_enabled ? TR("Vibreur MAJ: ON", "Vibrate alert: ON") :
                             TR("Vibreur MAJ: OFF", "Vibrate alert: OFF"),
        OptToggleAlert,
        options_menu_cb,
        app);
    submenu_add_item(
        app->options_menu,
        app->jingle_enabled ? TR("Sonnerie MAJ: ON", "Sound chime: ON") :
                              TR("Sonnerie MAJ: OFF", "Sound chime: OFF"),
        OptToggleJingle,
        options_menu_cb,
        app);
    submenu_add_item(
        app->options_menu,
        app->auto_refresh ? TR("Auto-MAJ 15m: ON", "Auto-sync 15m: ON") :
                            TR("Auto-MAJ 15m: OFF", "Auto-sync 15m: OFF"),
        OptToggleAutoRefresh,
        options_menu_cb,
        app);
    submenu_add_item(
        app->options_menu,
        app->backlight_always_on ? TR("Ecran allume: ON", "Backlight on: ON") :
                                   TR("Ecran allume: OFF", "Backlight on: OFF"),
        OptToggleBacklight,
        options_menu_cb,
        app);
    submenu_add_item(
        app->options_menu,
        TR("Tester Sonnerie", "Test Chime"),
        OptTestJingle,
        options_menu_cb,
        app);
    submenu_add_item(
        app->options_menu, TR("Scanner les WiFi", "Scan WiFi"), OptWifiScan, options_menu_cb, app);
    submenu_add_item(
        app->options_menu, TR("Saisir SSID", "Enter SSID"), OptWifiSsid, options_menu_cb, app);
    submenu_add_item(
        app->options_menu,
        TR("Saisir Mot de passe", "Enter Password"),
        OptWifiPass,
        options_menu_cb,
        app);
    submenu_add_item(
        app->options_menu,
        TR("Connecter & Sauver", "Connect & Save"),
        OptWifiConnect,
        options_menu_cb,
        app);
}

static void parcels_menu_cb(void* context, uint32_t index) {
    ColisApp* app = (ColisApp*)context;
    if(index < app->parcel_count) {
        select_active_parcel(app, (uint8_t)index, true);
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewMain);
    } else if(index == MAX_PARCELS + 1) {
        // Add new parcel
        app->text_mode = TextModeNewParcelNum;
        g_active_text_mode = TextModeNewParcelNum;
        app->text_buf[0] = '\0';
        text_input_set_result_callback(
            app->text_input, text_input_done_cb, app, app->text_buf, TRACK_NUM_LEN, false);
        text_input_set_header_text(app->text_input, TR("Numero de suivi:", "Tracking number:"));
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewTextInput);
    } else if(index == MAX_PARCELS + 3) {
        // Rename active parcel
        if(app->parcel_count > 0) {
            app->text_mode = TextModeRenameParcel;
            g_active_text_mode = TextModeRenameParcel;
            strncpy(app->text_buf, app->parcels[app->active_parcel].name, PARCEL_NAME_LEN - 1);
            app->text_buf[PARCEL_NAME_LEN - 1] = '\0';
            text_input_set_result_callback(
                app->text_input, text_input_done_cb, app, app->text_buf, PARCEL_NAME_LEN, false);
            text_input_set_header_text(
                app->text_input, TR("Renommer le colis:", "Rename parcel:"));
            view_dispatcher_switch_to_view(app->view_dispatcher, ViewTextInput);
        }
    } else if(index == MAX_PARCELS + 4) {
        // Edit tracking number of active parcel
        if(app->parcel_count > 0) {
            app->text_mode = TextModeEditParcelNum;
            g_active_text_mode = TextModeEditParcelNum;
            strncpy(app->text_buf, app->parcels[app->active_parcel].number, TRACK_NUM_LEN - 1);
            app->text_buf[TRACK_NUM_LEN - 1] = '\0';
            text_input_set_result_callback(
                app->text_input, text_input_done_cb, app, app->text_buf, TRACK_NUM_LEN, false);
            text_input_set_header_text(
                app->text_input, TR("Modifier le numero:", "Edit tracking #:"));
            view_dispatcher_switch_to_view(app->view_dispatcher, ViewTextInput);
        }
    } else if(index == MAX_PARCELS + 2) {
        // Delete active parcel (even the last one)
        if(app->parcel_count > 0) {
            for(uint8_t i = app->active_parcel; i + 1 < app->parcel_count; i++) {
                app->parcels[i] = app->parcels[i + 1];
            }
            app->parcel_count--;
            if(app->parcel_count > 0 && app->active_parcel >= app->parcel_count) {
                app->active_parcel = app->parcel_count - 1;
            }
            save_parcels_config(app);
            select_active_parcel(app, app->active_parcel, false);
        }
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewMain);
    }
}

static void rebuild_parcels_menu(ColisApp* app) {
    submenu_reset(app->parcels_menu);
    submenu_set_header(app->parcels_menu, TR("Mes colis:", "My parcels:"));

    for(uint8_t i = 0; i < app->parcel_count; i++) {
        char item[40];
        snprintf(
            item,
            sizeof(item),
            "%s%s",
            (i == app->active_parcel) ? "* " : "  ",
            app->parcels[i].name);
        submenu_add_item(app->parcels_menu, item, i, parcels_menu_cb, app);
    }
    if(app->parcel_count < MAX_PARCELS) {
        submenu_add_item(
            app->parcels_menu,
            TR("+ Ajouter un colis...", "+ Add parcel..."),
            MAX_PARCELS + 1,
            parcels_menu_cb,
            app);
    }
    if(app->parcel_count > 0) {
        submenu_add_item(
            app->parcels_menu,
            TR("Renommer actif...", "Rename active..."),
            MAX_PARCELS + 3,
            parcels_menu_cb,
            app);
        submenu_add_item(
            app->parcels_menu,
            TR("Modifier numero...", "Edit tracking #..."),
            MAX_PARCELS + 4,
            parcels_menu_cb,
            app);
        submenu_add_item(
            app->parcels_menu,
            TR("- Supprimer actif", "- Delete active"),
            MAX_PARCELS + 2,
            parcels_menu_cb,
            app);
    }
}

static uint32_t nav_exit_cb(void* context) {
    UNUSED(context);
    return VIEW_NONE;
}

static uint32_t nav_back_to_main_cb(void* context) {
    UNUSED(context);
    return ViewMain;
}

static uint32_t nav_back_to_options_cb(void* context) {
    UNUSED(context);
    return ViewOptionsMenu;
}

static uint32_t nav_back_from_text_cb(void* context) {
    UNUSED(context);
    if(g_active_text_mode == TextModeNewParcelNum || g_active_text_mode == TextModeNewParcelName ||
       g_active_text_mode == TextModeRenameParcel || g_active_text_mode == TextModeEditParcelNum) {
        return ViewParcelsMenu;
    }
    return ViewOptionsMenu;
}

// ---------------------------------------------------------------------------
// App Entry Point
// ---------------------------------------------------------------------------
int32_t colis_tracker_app(void* p) {
    UNUSED(p);

    ColisApp* app = calloc(1, sizeof(ColisApp));
    if(!app) return -1;

    app->resp_buf = malloc(RESP_ACCUM_SIZE);
    if(!app->resp_buf) {
        free(app);
        return -1;
    }
    app->resp_buf[0] = '\0';

    app->running = true;
    app->auto_refresh = true;
    app->alert_enabled = true;
    app->backlight_always_on = true;
    app->jingle_enabled = true;
    app->lang_en = false;
    g_lang_en = false;
    app->countdown = AUTO_REFRESH_SEC;

    load_wifi_config(app);
    load_api_config(app);
    load_settings_config(app);
    load_parcels_config(app);

    app->gui = furi_record_open(RECORD_GUI);
    app->notifications = furi_record_open(RECORD_NOTIFICATION);

    if(app->backlight_always_on) {
        notification_message(app->notifications, &sequence_display_backlight_enforce_on);
    }

    app->view_dispatcher = view_dispatcher_alloc();
    view_dispatcher_attach_to_gui(app->view_dispatcher, app->gui, ViewDispatcherTypeFullscreen);

    // Main view
    app->main_view = view_alloc();
    view_allocate_model(app->main_view, ViewModelTypeLocking, sizeof(ColisModel));
    view_set_context(app->main_view, app);
    view_set_draw_callback(app->main_view, main_view_draw_cb);
    view_set_input_callback(app->main_view, main_view_input_cb);
    view_set_previous_callback(app->main_view, nav_exit_cb);
    view_dispatcher_add_view(app->view_dispatcher, ViewMain, app->main_view);

    // Load initial parcel (cache or UPS preview) before starting worker
    select_active_parcel(app, 0, false);

    // Options & WiFi menu
    app->options_menu = submenu_alloc();
    rebuild_options_menu(app);
    view_set_previous_callback(submenu_get_view(app->options_menu), nav_back_to_main_cb);
    view_dispatcher_add_view(
        app->view_dispatcher, ViewOptionsMenu, submenu_get_view(app->options_menu));

    // WiFi scan results menu
    app->scan_menu = submenu_alloc();
    view_set_previous_callback(submenu_get_view(app->scan_menu), nav_back_to_options_cb);
    view_dispatcher_add_view(app->view_dispatcher, ViewWifiScan, submenu_get_view(app->scan_menu));

    // Parcels selector menu
    app->parcels_menu = submenu_alloc();
    rebuild_parcels_menu(app);
    view_set_previous_callback(submenu_get_view(app->parcels_menu), nav_back_to_main_cb);
    view_dispatcher_add_view(
        app->view_dispatcher, ViewParcelsMenu, submenu_get_view(app->parcels_menu));

    // Text input
    app->text_input = text_input_alloc();
    text_input_set_result_callback(
        app->text_input, text_input_done_cb, app, app->text_buf, TEXT_BUF_LEN, false);
    view_set_previous_callback(text_input_get_view(app->text_input), nav_back_from_text_cb);
    view_dispatcher_add_view(
        app->view_dispatcher, ViewTextInput, text_input_get_view(app->text_input));

    // FlipperHTTP UART init
    app->fhttp = flipper_http_alloc();
    if(app->fhttp) {
        app->fhttp->user_rx_line_cb = colis_rx_line_cb;
        app->fhttp->user_callback_context = app;

        app->worker_thread = furi_thread_alloc_ex("ColisWorker", 4096, colis_worker, app);
        furi_thread_start(app->worker_thread);
        app->worker_thread_id = furi_thread_get_id(app->worker_thread);

        app->tick_timer = furi_timer_alloc(tick_timer_callback, FuriTimerTypePeriodic, app);
        furi_timer_start(app->tick_timer, 1000);
    } else {
        set_status(app, "Erreur UART GPIO!", false);
    }

    view_dispatcher_switch_to_view(app->view_dispatcher, ViewMain);
    view_dispatcher_run(app->view_dispatcher);

    // Clean shutdown
    app->running = false;
    if(app->tick_timer) {
        furi_timer_stop(app->tick_timer);
        furi_timer_free(app->tick_timer);
    }
    if(app->worker_thread) {
        furi_thread_flags_set(app->worker_thread_id, AppEvtStop);
        furi_thread_join(app->worker_thread);
        furi_thread_free(app->worker_thread);
    }
    if(app->fhttp) {
        flipper_http_free(app->fhttp);
    }

    view_dispatcher_remove_view(app->view_dispatcher, ViewTextInput);
    view_dispatcher_remove_view(app->view_dispatcher, ViewParcelsMenu);
    view_dispatcher_remove_view(app->view_dispatcher, ViewWifiScan);
    view_dispatcher_remove_view(app->view_dispatcher, ViewOptionsMenu);
    view_dispatcher_remove_view(app->view_dispatcher, ViewMain);

    text_input_free(app->text_input);
    submenu_free(app->parcels_menu);
    submenu_free(app->scan_menu);
    submenu_free(app->options_menu);
    view_free(app->main_view);
    view_dispatcher_free(app->view_dispatcher);

    notification_message(app->notifications, &sequence_display_backlight_enforce_auto);

    furi_record_close(RECORD_NOTIFICATION);
    furi_record_close(RECORD_GUI);
    free(app->resp_buf);
    free(app);

    return 0;
}
