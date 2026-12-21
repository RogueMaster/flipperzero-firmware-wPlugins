#include "../../g5_plugin_api.h"
#include "../../oui_lookup.h"
#include "../../reveal_feedback.h"
#include "../../rgb_config.h"

#include <datetime/datetime.h>
#include <flipper_application/flipper_application.h>
#include <furi.h>
#include <furi_hal.h>
#include <furi_hal_vibro.h>
#include <gui/elements.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TAG "5GhostWifi"

#define WEP_ENABLED      0x0001
#define TKIP_ENABLED     0x0002
#define AES_ENABLED      0x0004
#define AES_CMAC_ENABLED 0x0010
#define SHARED_ENABLED   0x00008000
#define WPA_SECURITY     0x00200000
#define WPA2_SECURITY    0x00400000
#define WPA3_SECURITY    0x00800000

#define GHOST_DATA_DIR         G5_PLUGIN_DATA_DIR
#define GHOST_OUI_PATH         GHOST_DATA_DIR "/oui.txt"
#define GHOST_OUI_READ_MAX     32768u
#define GHOST_SSID_TICK_MS     160u
#define GHOST_SSID_SCROLL_STEP 1
#define GHOST_SSID_SCROLL_GAP  24

#define GHOST_EVT_MULTI_DEAUTH_START G5_EVT_MULTI_DEAUTH_START
#define GHOST_EVT_SSID_TICK          G5_EVT_SSID_TICK
#define GHOST_EVT_DEAUTH_CONFIRM     G5_EVT_DEAUTH_CONFIRM
#define GHOST_EVT_DEAUTH_CANCEL      G5_EVT_DEAUTH_CANCEL
#define GHOST_EVT_SCAN_TICK          G5_EVT_SCAN_TICK
#define GHOST_EVT_SCAN_DONE          G5_EVT_SCAN_DONE
#define GHOST_EVT_RADAR_OPEN         G5_EVT_RADAR_OPEN
#define GHOST_EVT_DEAUTH_STAT        G5_EVT_DEAUTH_STAT
#define GHOST_EVT_OPEN_STA_LIST      G5_EVT_OPEN_STA_LIST

typedef struct {
    int idx;
    char mac[13];
    int rssi;
    int frames;
} StaDetails;

typedef struct Ghost5App {
    const G5PluginHost* host;
    ViewDispatcher* view_dispatcher;
    Widget* widget;
    void* uart_helper;
    bool uart_port_busy;
    View* list_view;
    View* info_view;
    View* sta_list_view;
    FuriTimer* ssid_timer;
    FuriMutex* ap_lines_mutex;
    APDetails* wifiList;
    int wifiCount;
    int selectedWifi;
    bool wifi_sweep_done;
    bool scan_timed_out;
    bool scan_exported;
    bool scan_save_failed;
    bool multi_deauth_active;
    bool info_skip_sync;
    bool radar_pick_mode;
    int region;
    int captivePortal;
    int deauthReason;
    char customMac[18];
    StaDetails* staList;
    int staCount;
    int selectedSta;
    bool sta_scan_timed_out;
    bool sta_scan_done;
    bool sta_reuse_list;
    G5DeauthStat deauth_stat_info;
    G5DeauthStat deauth_stat_list;
    G5DeauthStat deauth_stat_pending;
    bool deauth_stat_dirty;
} Ghost5App;

static const G5PluginHost* s_wifi_host = NULL;

static __attribute__((noinline)) void uart_helper_send(void* u, const char* data, size_t len) {
    if(u) s_wifi_host->uart_send(s_wifi_host->app_ctx, data, len);
}

static inline bool fw_has_cap(Ghost5App* app, char cap) {
    UNUSED(app);
    return s_wifi_host->fw_has_cap(s_wifi_host->app_ctx, cap);
}

static inline void fw_ident_snapshot(Ghost5App* app, G5IdentInfo* out) {
    UNUSED(app);
    s_wifi_host->fw_get_ident_full(s_wifi_host->app_ctx, out);
}

static inline void ghost_ui_header(Canvas* canvas, const char* title, const char* stat) {
    s_wifi_host->ui_header(canvas, title, stat);
}

static inline void ghost_ui_header_rule(Canvas* canvas, const char* stat) {
    s_wifi_host->ui_header(canvas, "", stat);
}

static inline void ghost_ui_ssid(const char* ssid, char* out, size_t out_sz) {
    s_wifi_host->ui_ssid(ssid, out, out_sz);
}

static inline bool g5_tx_ch(int ch) {
    return s_wifi_host->audit_ch_is_tx_allowed(s_wifi_host->app_ctx, ch);
}

static inline bool wifi_valid_tx_ch_for(int ch, int region) {
    return s_wifi_host->ch_is_tx_allowed_for(ch, region);
}

#define g5_ch_cap(ch) (s_wifi_host->audit_ch_cap((ch)))

static inline const char* wifi_ch_block_button(G5ChCap cap) {
    return s_wifi_host->ch_block_button(cap);
}

static inline void g5_show_ch_block(Ghost5App* app, int ch) {
    UNUSED(app);
    s_wifi_host->audit_show_ch_block(s_wifi_host->app_ctx, ch);
}

static inline size_t wifi_format_ap_phy_tag(
    uint8_t wifi_gen,
    uint16_t bw,
    uint8_t ht,
    int8_t off,
    bool compact,
    char* out,
    size_t cap) {
    return s_wifi_host->format_ap_phy_tag(wifi_gen, bw, ht, off, compact, out, cap);
}

static inline void ghost_fled_note_queue_delay(uint32_t dur_ms) {
    s_wifi_host->led_note_queue_delay(dur_ms);
}

static View* ghost_add_canvas_view(
    Ghost5App* app,
    uint32_t view_id,
    size_t model_sz,
    ViewDrawCallback draw_cb,
    ViewInputCallback input_cb) {
    View* v = view_alloc();
    view_set_context(v, app);
    view_allocate_model(v, ViewModelTypeLocking, model_sz);
    view_set_draw_callback(v, draw_cb);
    view_set_input_callback(v, input_cb);
    view_dispatcher_add_view(app->view_dispatcher, view_id, v);
    return v;
}

static void ghost_free_canvas_view(Ghost5App* app, uint32_t view_id, View** slot) {
    if(!app || !slot || !*slot) return;
    const G5PluginHost* h = app->host;
    if(app->view_dispatcher) {
        if(h && (!h->is_tearing_down || !h->is_tearing_down(h->app_ctx))) {
            view_dispatcher_switch_to_view(
                app->view_dispatcher, h->shared_view_ids[G5_SHARED_VIEW_HOME]);
        }
        view_dispatcher_remove_view(app->view_dispatcher, view_id);
    }
    view_free(*slot);
    *slot = NULL;
}

static void wifi_free_sta_list(Ghost5App* app) {
    if(!app) return;
    if(app->ap_lines_mutex &&
       furi_mutex_acquire(app->ap_lines_mutex, FuriWaitForever) == FuriStatusOk) {
        free(app->staList);
        app->staList = NULL;
        app->staCount = 0;
        furi_mutex_release(app->ap_lines_mutex);
    } else {
        free(app->staList);
        app->staList = NULL;
        app->staCount = 0;
    }
}

static void wifi_set_skip_sync(Ghost5App* app, bool skip) {
    app->info_skip_sync = skip;
    G5PortalHandoff* ho = (app->host && app->host->portal_handoff) ?
                              app->host->portal_handoff(app->host->app_ctx) :
                              NULL;
    if(ho) {
        if(skip)
            ho->param |= G5_HANDOFF_INFO_SKIP_SYNC;
        else
            ho->param &= (uint8_t)~G5_HANDOFF_INFO_SKIP_SYNC;
    }
}

static void wifi_set_multi_deauth(Ghost5App* app, bool active) {
    app->multi_deauth_active = active;
    G5PortalHandoff* ho = (app->host && app->host->portal_handoff) ?
                              app->host->portal_handoff(app->host->app_ctx) :
                              NULL;
    if(ho) {
        if(active)
            ho->param |= G5_HANDOFF_MULTI_DEAUTH;
        else
            ho->param &= (uint8_t)~G5_HANDOFF_MULTI_DEAUTH;
    }
}

static __attribute__((noinline)) void wifi_sync_from_host(Ghost5App* app) {
    if(!app || !app->host) return;
    const G5PluginHost* h = app->host;
    app->uart_port_busy = h->uart_port_busy(h->app_ctx);
    app->uart_helper = app->uart_port_busy ? NULL : app;
    app->wifiList = h->wifi_get_list(h->app_ctx, &app->wifiCount);
    app->selectedWifi = h->audit_wifi_get_selected(h->app_ctx);
    app->wifi_sweep_done = h->audit_wifi_sweep_done(h->app_ctx);
    app->region = h->region_get(h->app_ctx);
    h->wifi_get_scan_flags(
        h->app_ctx, &app->scan_timed_out, &app->scan_exported, &app->scan_save_failed);
    G5PortalHandoff* ho = h->portal_handoff ? h->portal_handoff(h->app_ctx) : NULL;
    if(ho) {
        if((ho->flags & G5_HANDOFF_MAC_TYPE_MASK) == 3u && app->wifiList &&
           app->selectedWifi >= 0 && app->selectedWifi < app->wifiCount) {
            const char* b = app->wifiList[app->selectedWifi].APbssid;
            for(size_t k = 0; k < 6u; k++) {
                char* end = NULL;
                unsigned long v = strtoul(b, &end, 16);
                if(end == b || v > 0xFFul || (k < 5u && *end != ':')) break;
                ho->custom_mac[k] = (uint8_t)v;
                b = end + 1;
            }
        }
        snprintf(
            app->customMac,
            sizeof(app->customMac),
            "%02X:%02X:%02X:%02X:%02X:%02X",
            ho->custom_mac[0],
            ho->custom_mac[1],
            ho->custom_mac[2],
            ho->custom_mac[3],
            ho->custom_mac[4],
            ho->custom_mac[5]);
        app->captivePortal = (ho->flags & G5_HANDOFF_PORTAL_CUSTOM) ? 1 : 0;
        int rsn = (int)(ho->param & G5_HANDOFF_REASON_MASK);
        app->deauthReason = (rsn >= 0 && rsn < 25) ? rsn : 2;
        app->info_skip_sync = (ho->param & G5_HANDOFF_INFO_SKIP_SYNC) != 0u;
        app->multi_deauth_active = (ho->param & G5_HANDOFF_MULTI_DEAUTH) != 0u;
        app->radar_pick_mode = (ho->param & G5_HANDOFF_RADAR_PICK) != 0u;
    }
}

// selection. Replaces the submenu's cryptic "DP|5G|name.97" string.
#define GHOST_LIST_ROWS        4 // visible rows below the title bar (tune on hardware)
#define GHOST_LIST_TOP         13 // y of the first row box
#define GHOST_LIST_RH          12 // row height
// MULTI-AP C2: cap the scan-list multi-deauth to the firmware's G5_DEAUTH_MAX (attack.h:43). The
// FAP compiles independently of the firmware, so this constant is kept in lockstep here — the
// module refuses extras with ERR:DEAUTHADD:full, but capping FAP-side keeps the running-banner
// count and the armed target array in agreement.
#define GHOST_MULTI_DEAUTH_MAX 8
typedef struct {
    Ghost5App* app; // live wifiList / wifiCount / scan_timed_out for the draw callback
    int sel; // selected AP index
    int top; // first visible row index
    // Focus-row SSID marquee. malloc'd with the view model (not zeroed). Only the
    // Wi-Fi scan list reads it; BLE/GATT/STA views reuse ListModel and must not.
    uint16_t ssid_px;
} ListModel;

// AP detail card model. Reads the selected AP live so a deauth toggle redraws in place.
typedef struct {
    Ghost5App* app;
    // Title marquee. Only ghost_info_draw_callback reads it; ble_info reuses InfoModel.
    uint16_t ssid_px;
} InfoModel;

// Catalog requires writes under /ext/apps_data/<appid>/. Keep the literal path (not /data)

static bool ap_has_pmf(int security) {
    return (security & WPA3_SECURITY) || (security & AES_CMAC_ENABLED);
}

static const char* g5_deauth_review_ch_class(int ch) {
    const G5ChCap cap = g5_ch_cap(ch);
    if(cap == G5ChActiveTx) return "non-DFS";
    if(cap == G5ChActiveTxUnscoped) return "non-DFS*";
    return "No TX";
}

static const char* g5_deauth_review_pmf(int security, int pmf) {
    if(pmf >= 2) return "PMF:req";
    if(pmf == 1) return "PMF:opt";
    if(pmf == 0) return "PMF:off";
    return ap_has_pmf(security) ? "PMF:req?" : "PMF:off?";
}

static void g5_format_deauth_review_ch(int ch, char* out, size_t cap) {
    if(!out || cap == 0) return;
    snprintf(out, cap, "Ch %d %s %s", ch, ch > 14 ? "5G" : "2.4G", g5_deauth_review_ch_class(ch));
}

static void g5_format_deauth_review_action(int security, int pmf, char* out, size_t cap) {
    if(!out || cap == 0) return;
    snprintf(out, cap, "%s DEAUTHADD", g5_deauth_review_pmf(security, pmf));
}

static bool g5_ap_pmf_required(int security, int pmf) {
    if(pmf >= 2) return true;
    if(pmf >= 0) return false;
    return ap_has_pmf(security);
}

static const char* g5_deauth_pmf_result_text(int security, int pmf) {
    if(!g5_ap_pmf_required(security, pmf)) return NULL;
    return "Frames sent. AP states\nit ignores unprotected\nmgmt frames (PMF req).";
}

// short "2G/5G" form was dropped — "2G" reads as cellular and felt generic).
static const char* ghost_ui_band(int channel) {
    return channel > 14 ? "5 GHz" : "2.4 GHz";
}

// Long Realtek-bitmask security label for the detail card (was an inline switch).
static const char* ghost_ui_sec_full(int security) {
    if(security == 0) return "OPEN";
    if((security & WPA3_SECURITY) && (security & WPA2_SECURITY)) return "WPA2/WPA3";
    if(security & WPA3_SECURITY) return "WPA3-SAE";
    if((security & WPA2_SECURITY) && (security & WPA_SECURITY)) return "WPA/WPA2";
    if(security & WPA2_SECURITY)
        return (security & TKIP_ENABLED) && !(security & AES_ENABLED) ? "WPA2-TKIP" : "WPA2-PSK";
    if(security & WPA_SECURITY) return "WPA-PSK";
    if(security & WEP_ENABLED) return (security & SHARED_ENABLED) ? "WEP-SHARED" : "WEP";
    return "UNKNOWN";
}

// 5Ghost UI — traditional-minimal layout (light, lots of white; on 128x64 heavy fills and
// decoration just read as noise) lifted out of "generic" by ONE signature: the ghost is the
// selection cursor — it haunts the current row. No black header bar, no full-row inversion;
// identity comes from the ghost mark + clean type + functional data glyphs (signal/lock).

// secured (WPA/WPA2/WPA3) = filled padlock. Drawn in the current color.
static void ghost_ui_lock(Canvas* canvas, int x, int y, int security) {
    if(security == 0) {
        canvas_draw_frame(canvas, x + 2, y, 4, 3); // open shackle, shifted
        canvas_draw_frame(canvas, x, y + 3, 6, 6); // hollow body
    } else {
        canvas_draw_frame(canvas, x + 1, y, 4, 3); // closed shackle
        canvas_draw_box(canvas, x, y + 3, 6, 6); // filled body
    }
}

// Precise PMF tag for the detail card ("PMF!" required / "PMF" capable / "" none).
// Required PMF = deauth-immune, the high-value warning. pmf<0 falls back to heuristic.
static const char* ghost_ui_pmf_tag(int security, int pmf) {
    if(pmf >= 2) return "PMF!";
    if(pmf == 1) return "PMF";
    if(pmf < 0 && ap_has_pmf(security)) return "PMF!";
    return "";
}

// 5Ghost 阶段1 (defense+education moat): a one-word threat verdict for the AP
// detail card header. An AP that advertises no PMF has forgeable management frames
// -> it is deauth-able, so it is a valid target for the deauth / Evil-Portal
// teaching demo. When PMF is present the "PMF"/"PMF!" chip on the security line
// already conveys the protection, so the header stays clean. Mirrors the pmf-tag
// condition exactly so the two never contradict. Wording/fit tuned on hardware.
static const char* ghost_ui_threat_hint(int security, int pmf) {
    if(ghost_ui_pmf_tag(security, pmf)[0]) return ""; // has a PMF chip -> protected
    return "exposed";
}

static void deauth_stat_reset_all(Ghost5App* app) {
    if(!app) return;
    if(app->info_view) {
        with_view_model(
            app->info_view,
            void* m,
            {
                UNUSED(m);
                g5_deauth_stat_reset(&app->deauth_stat_info);
            },
            false);
    } else {
        g5_deauth_stat_reset(&app->deauth_stat_info);
    }
    if(app->list_view) {
        with_view_model(
            app->list_view,
            void* m,
            {
                UNUSED(m);
                g5_deauth_stat_reset(&app->deauth_stat_list);
            },
            false);
    } else {
        g5_deauth_stat_reset(&app->deauth_stat_list);
    }
    if(app->ap_lines_mutex &&
       furi_mutex_acquire(app->ap_lines_mutex, FuriWaitForever) == FuriStatusOk) {
        g5_deauth_stat_reset(&app->deauth_stat_pending);
        app->deauth_stat_dirty = false;
        furi_mutex_release(app->ap_lines_mutex);
    } else {
        g5_deauth_stat_reset(&app->deauth_stat_pending);
        app->deauth_stat_dirty = false;
    }
}

static bool clear_all_ap_deauth_flags(Ghost5App* app) {
    if(!app) return false;
    bool had_any = false;
    if(app->info_view) {
        with_view_model(
            app->info_view,
            void* m,
            {
                UNUSED(m);
                if(app->wifiList) {
                    for(int i = 0; i < app->wifiCount; i++) {
                        if(app->wifiList[i].deauth) {
                            app->wifiList[i].deauth = false;
                            had_any = true;
                        }
                    }
                }
            },
            false);
    } else if(app->wifiList) {
        for(int i = 0; i < app->wifiCount; i++) {
            if(app->wifiList[i].deauth) {
                app->wifiList[i].deauth = false;
                had_any = true;
            }
        }
    }
    deauth_stat_reset_all(app);
    return had_any;
}

static void ghost_oui_load(void) {
    g5_oui_reset();
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    if(!storage_file_open(file, GHOST_OUI_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
        storage_file_free(file);
        furi_record_close(RECORD_STORAGE);
        (void)0;
        return;
    }

    char buf[128];
    char line[160];
    size_t ln = 0;
    bool skip = false;
    bool capped = false;
    size_t seen = 0;
    while(!capped && seen < GHOST_OUI_READ_MAX) {
        size_t want = sizeof(buf);
        if(GHOST_OUI_READ_MAX - seen < want) want = GHOST_OUI_READ_MAX - seen;
        size_t nread = storage_file_read(file, buf, want);
        if(nread == 0) break;
        for(size_t i = 0; i < nread; i++) {
            char c = buf[i];
            seen++;
            if(c == '\n' || c == '\r') {
                if(!skip && ln > 0) {
                    line[ln] = '\0';
                    if(g5_oui_add_line(line) == G5OuiFull) capped = true;
                }
                ln = 0;
                skip = false;
                if(capped || seen >= GHOST_OUI_READ_MAX) break;
                continue;
            }
            if(skip || capped) continue;
            if(ln + 1 >= sizeof(line)) {
                skip = true;
                ln = 0;
                continue;
            }
            line[ln++] = c;
            if(seen >= GHOST_OUI_READ_MAX) break;
        }
        if(seen >= GHOST_OUI_READ_MAX) capped = true;
    }
    if(!capped && !skip && ln > 0) {
        line[ln] = '\0';
        g5_oui_add_line(line);
    }
    storage_file_close(file);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
    (void)0;
}

// V3-08B: lazy on-demand OUI table (saves 5.12 KB + eliminates startup realloc fragmentation).
// Loaded on main thread when entering AP info / STA list, and released before any .fal plugin load.
static bool ghost_oui_attempted = false;

static void ghost_oui_unload(void) {
    g5_oui_reset();
    ghost_oui_attempted = false;
}

static __attribute__((noinline)) void ghost_oui_ensure_loaded(void) {
    if(ghost_oui_attempted) return;
    ghost_oui_attempted = true;
    ghost_oui_load();
}

static const char* wifi_oui_vendor(const char* mac) {
    return g5_oui_lookup(mac);
}

static int ghost_ui_scroll_off(int full_w, int max_w, uint16_t px) {
    int excess = full_w - max_w;
    if(excess <= 0 || max_w <= 0) return 0;
    int span = excess + (GHOST_SSID_SCROLL_GAP * 2);
    if(span <= 0) return 0;
    int mod = (int)px % span;
    if(mod < GHOST_SSID_SCROLL_GAP) return 0;
    if(mod < GHOST_SSID_SCROLL_GAP + excess) return mod - GHOST_SSID_SCROLL_GAP;
    return excess;
}

// Draw `text` inside [x, x+max_w). Glyphs that are not fully inside are skipped
// so a marquee cannot paint the lock, RSSI, mesh tag, or the header stat.
static void ghost_ui_draw_window(
    Canvas* canvas,
    int x,
    int baseline,
    int max_w,
    const char* text,
    uint16_t px) {
    if(!text || !text[0] || max_w <= 0) return;
    int full = canvas_string_width(canvas, text);
    int off = ghost_ui_scroll_off(full, max_w, px);
    int cx = x - off;
    for(const char* p = text; *p; p++) {
        char g[2] = {*p, '\0'};
        int cw = canvas_string_width(canvas, g);
        if(cw < 1) cw = 1;
        if(cx >= x && cx + cw <= x + max_w) canvas_draw_str(canvas, cx, baseline, g);
        cx += cw;
        if(cx >= x + max_w) break;
    }
}

// Chop `s` so it fits max_w, then append "...". No-op when it already fits.
// Callers pass a 40-byte buffer. The 34-byte SSID slot holds 32 ASCII + NUL
// and has no room for the dots.
static void ghost_ui_fit_ellipsis(Canvas* canvas, char* s, size_t cap, int max_w) {
    if(!s || cap == 0) return;
    if(max_w <= 0) {
        s[0] = '\0';
        return;
    }
    if(canvas_string_width(canvas, s) <= max_w) return;
    const int dots_w = canvas_string_width(canvas, "...");
    if(dots_w > max_w) {
        s[0] = '\0';
        return;
    }
    size_t n = strlen(s);
    while(n > 0 && canvas_string_width(canvas, s) + dots_w > max_w)
        s[--n] = '\0';
    if(n + 4 > cap) {
        s[0] = '\0';
        return;
    }
    memcpy(s + n, "...", 4);
}

static void ghost_ssid_timer_callback(void* context) {
    Ghost5App* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, GHOST_EVT_SSID_TICK);
}

static void ghost_ssid_timer_stop(Ghost5App* app) {
    if(app && app->ssid_timer) furi_timer_stop(app->ssid_timer);
}

static void ghost_ssid_timer_start(Ghost5App* app) {
    if(app && app->ssid_timer)
        furi_timer_start(app->ssid_timer, furi_ms_to_ticks(GHOST_SSID_TICK_MS));
}

// UART-INIT: empty-state copy for scan/BLE/STA. Not a 5V sensor.
static void ghost_uart_empty_copy(
    Ghost5App* app,
    bool timed_out,
    const char* empty_main,
    const char* empty_sub,
    const char** main_out,
    const char** sub_out) {
    G5IdentInfo ident;
    fw_ident_snapshot(app, &ident);
    if(app && app->uart_port_busy) {
        *main_out = "USART busy";
        *sub_out = "Listen UART=None";
    } else if(app && timed_out && ident.status == G5_FW_NO_MODULE) {
        *main_out = "No UART reply";
        *sub_out = "OK=retry";
    } else if(app && timed_out) {
        *main_out = "No response";
        *sub_out = "OK=retry";
    } else {
        *main_out = empty_main;
        *sub_out = empty_sub;
    }
}

static void ghost_list_draw_callback(Canvas* canvas, void* model) {
    ListModel* m = model;
    Ghost5App* app = m->app;
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);

    if(!app || app->wifiCount <= 0) {
        // Wi-Fi list only. STA still uses ghost_uart_empty_copy and its "OK=retry" line.
        const char* main_s = "No APs found";
        const char* sub_s = "Right: scan";
        G5IdentInfo ident;
        fw_ident_snapshot(app, &ident);
        if(app && app->uart_port_busy) {
            main_s = "USART busy";
            sub_s = "Listen UART=None";
        } else if(app && app->scan_timed_out && ident.status == G5_FW_NO_MODULE) {
            main_s = "No UART reply";
        } else if(app && app->scan_timed_out) {
            main_s = "No response";
        }
        ghost_ui_header(canvas, (app && app->radar_pick_mode) ? "Radar" : "Scan", NULL);
        if(app && app->scan_save_failed) {
            canvas_set_font(canvas, FontPrimary);
            canvas_draw_str_aligned(canvas, 64, 28, AlignCenter, AlignCenter, main_s);
            canvas_set_font(canvas, FontSecondary);
            canvas_draw_str_aligned(canvas, 64, 44, AlignCenter, AlignCenter, "Save failed");
            canvas_draw_str_aligned(canvas, 64, 56, AlignCenter, AlignCenter, sub_s);
        } else {
            canvas_set_font(canvas, FontPrimary);
            canvas_draw_str_aligned(canvas, 64, 32, AlignCenter, AlignCenter, main_s);
            canvas_set_font(canvas, FontSecondary);
            canvas_draw_str_aligned(canvas, 64, 46, AlignCenter, AlignCenter, sub_s);
        }
        return;
    }

    // count goes in the title (left) so it can't clip under the right-edge scrollbar
    char title[24]; // "Scan: %d APs" / "Deauth: %d AP" — headroom for an 11-char int
    // MULTI-AP C2: nsel = APs ticked for a multi-deauth; nrun = APs a running round is hitting
    // (set when the round is armed, so the banner count stays correct even if the user re-ticks).
    int nsel = 0, nrun = 0;
    for(int j = 0; j < app->wifiCount; j++) {
        if(app->wifiList[j].selected) nsel++;
        if(app->wifiList[j].deauth) nrun++;
    }
    // ">scan" / "Left:N" / "Back=stop". Sized for the compiler's worst-case format analysis of
    // "Left:%d": nsel is an int with no statically-visible upper bound, so -Werror=format-truncation
    // assumes INT_MAX ("Left:2147483647" = 15 chars + NUL = 16). At runtime nsel <= wifiCount (tens),
    // so it never actually truncates — the width is purely to satisfy the static check.
    char hint[20];
    if(app->multi_deauth_active) {
        // The scan list doubles as the running banner (no separate scene): show live
        // reconnect Hits / SA-Query counters once DEAUTHSTAT arrives, else target count.
        g5_deauth_format_banner_title(&app->deauth_stat_list, nrun, title, sizeof(title));
        strncpy(hint, "Back=stop", sizeof(hint) - 1);
        hint[sizeof(hint) - 1] = '\0';
    } else if(app->scan_save_failed) {
        // Short title so "Save failed" stays on the header and does not cover the rows.
        strncpy(title, "Scan", sizeof(title) - 1);
        title[sizeof(title) - 1] = '\0';
        strncpy(hint, "Save failed", sizeof(hint) - 1);
        hint[sizeof(hint) - 1] = '\0';
    } else if(app->radar_pick_mode) {
        snprintf(title, sizeof(title), "Radar: %d APs", app->wifiCount);
        strncpy(hint, "OK:Track", sizeof(hint) - 1);
        hint[sizeof(hint) - 1] = '\0';
    } else {
        snprintf(title, sizeof(title), "Scan: %d APs", app->wifiCount);
        if(nsel > 0) {
            snprintf(hint, sizeof(hint), "Left:%d", nsel); // Left-long deauths the N ticked APs
        } else {
            strncpy(hint, ">scan", sizeof(hint) - 1); // Right key re-scans in place (R1)
            hint[sizeof(hint) - 1] = '\0';
        }
    }
    ghost_ui_header(canvas, title, hint);

    for(int row = 0; row < GHOST_LIST_ROWS; row++) {
        int i = m->top + row;
        if(i >= app->wifiCount) break;
        APDetails* ap = &app->wifiList[i];
        int y = GHOST_LIST_TOP + row * GHOST_LIST_RH; // row top
        int yb = y + GHOST_LIST_RH - 3; // text baseline
        bool sel = (i == m->sel);
        if(sel) {
            canvas_set_color(canvas, ColorBlack);
            canvas_draw_box(
                canvas, 0, y, 121, GHOST_LIST_RH); // inverted selection (room for scrollbar)
            canvas_set_color(canvas, ColorWhite);
        } else {
            canvas_set_color(canvas, ColorBlack);
        }
        canvas_set_font(canvas, FontSecondary);

        ghost_ui_lock(canvas, 3, y + 2, ap->security);

        // RSSI as a plain number on the right. A WiFi RSSI is negative dBm; 0/positive means the
        // value wasn't reported -> show "--" instead of a misleading "0".
        char rs[12]; // -Wformat-truncation: %d of an int is up to 11 chars
        if(ap->rssi < 0)
            snprintf(rs, sizeof(rs), "%d", ap->rssi);
        else
            strcpy(rs, "--");
        int rw = canvas_string_width(canvas, rs);
        canvas_draw_str(canvas, 116 - rw, yb, rs);

        // sanitize the SSID for the 1-bit font (CJK/UTF-8 names render blank otherwise)
        char name[34];
        ghost_ui_ssid(ap->APssid, name, sizeof(name));
        if(!name[0]) strcpy(name, "<hidden>");
        // same-name (Mesh / same-name neighbour) distinction: append " (k)" — the k-th AP sharing
        // this name. Reads as "there are several 'Home' APs; this is #k", clearer than a raw BSSID
        // hex. The full BSSID is on the detail page. (Mesh deauth is limited — see README.)
        char tag[16] = ""; // -Wformat-truncation headroom for " (%d)"
        if(ap->APssid && ap->APssid[0]) {
            int same = 0, idx = 0;
            for(int j = 0; j < app->wifiCount; j++) {
                if(app->wifiList[j].APssid && strcmp(app->wifiList[j].APssid, ap->APssid) == 0) {
                    same++;
                    if(j <= i) idx++;
                }
            }
            if(same > 1) snprintf(tag, sizeof(tag), " (%d)", idx);
        }
        if(g5_ch_cap(ap->channel) == G5ChDfsRestricted) {
            size_t len = strlen(tag);
            if(len + 4 < sizeof(tag)) snprintf(tag + len, sizeof(tag) - len, " DFS");
        }
        int tag_w = tag[0] ? canvas_string_width(canvas, tag) : 0;
        int full_w = canvas_string_width(canvas, name);
        // Vendor before the RSSI. No vendor keeps the old name width (ends at 110-rw).
        // Drop it when the SSID would have under 24px, so a long name still reads.
        const char* vend = wifi_oui_vendor(ap->APbssid);
        int vend_w = (vend && vend[0]) ? canvas_string_width(canvas, vend) : 0;
        int avail = 110 - rw - 13;
        int namew;
        if(avail < 0) avail = 0;
        if(vend_w > 0 && full_w + tag_w + 4 + vend_w <= avail) {
            namew = full_w;
        } else if(vend_w > 0 && avail - tag_w - 4 - vend_w >= 24) {
            namew = avail - tag_w - 4 - vend_w;
        } else {
            vend_w = 0;
            namew = avail - tag_w;
        }
        if(namew < 0) namew = 0;
        // Focus row scrolls the full sanitized name. Other rows keep the old clip,
        // but a clipped name now ends with "...". Short names and "<hidden>" are unchanged.
        // `name` stays intact — the dots go in `fitted`, never strcat'd onto name[34].
        if(sel && namew > 0 && full_w > namew) {
            ghost_ui_draw_window(canvas, 13, yb, namew, name, m->ssid_px);
            if(tag[0]) canvas_draw_str(canvas, 13 + namew, yb, tag);
        } else {
            char fitted[40];
            strncpy(fitted, name, sizeof(fitted) - 1);
            fitted[sizeof(fitted) - 1] = '\0';
            if(namew > 0 && full_w > namew)
                ghost_ui_fit_ellipsis(canvas, fitted, sizeof(fitted), namew);
            else if(namew <= 0)
                fitted[0] = '\0';
            canvas_draw_str(canvas, 13, yb, fitted);
            if(tag[0]) canvas_draw_str(canvas, 13 + canvas_string_width(canvas, fitted), yb, tag);
        }
        if(vend_w > 0) canvas_draw_str(canvas, 13 + namew + tag_w + 4, yb, vend);

        // MULTI-AP C2: a filled square at the right edge marks a ticked (selected) AP. Colour
        // follows the row (White on the inverted focus row, Black otherwise) so it reads on both;
        // sits right of the RSSI number and left of the scrollbar gutter.
        if(!app->radar_pick_mode && ap->selected)
            canvas_draw_box(canvas, 118, y + 3, 3, GHOST_LIST_RH - 6);
    }

    canvas_set_color(canvas, ColorBlack);
    if(app->wifiCount > GHOST_LIST_ROWS)
        elements_scrollbar_pos(
            canvas, 125, GHOST_LIST_TOP, 64 - GHOST_LIST_TOP, m->sel, app->wifiCount);
}

static bool ghost_list_input_callback(InputEvent* event, void* context) {
    Ghost5App* app = context;
    // MULTI-AP C2: accept Long too (Left-long arms the multi-deauth). Every other key still acts
    // on Short only, so an accidental long-press never triggers the wrong action.
    if(event->type != InputTypeShort && event->type != InputTypeRepeat &&
       event->type != InputTypeLong)
        return false;

    // Empty list: Right starts a sweep. OK does nothing. Back falls through to the scene.
    if(app->wifiCount <= 0) {
        if(event->key == InputKeyRight && event->type == InputTypeShort) {
            app->host->wifi_trigger_rescan(app->host->app_ctx);
            return true;
        }
        return false;
    }

    // MULTI-AP C2: while a multi-deauth round is running the list doubles as the running banner.
    // Back stops it in place (STOP clears the firmware target array + every UI flag) and stays on
    // the list, instead of leaving the scene. STOP is a single UART line — safe from the input
    // callback, same as the detail card's deauth Stop; only the paced ADD/RUN burst is deferred.
    if(event->key == InputKeyBack && event->type == InputTypeShort && app->multi_deauth_active) {
        uart_helper_send(app->uart_helper, "STOP\n", 5);
        app->multi_deauth_active = false;
        wifi_set_multi_deauth(app, false);
        deauth_stat_reset_all(app);
        app->host->led_reset(app->host->app_ctx);
        for(int i = 0; i < app->wifiCount; i++) {
            app->wifiList[i].deauth = false;
            app->wifiList[i].selected = false;
        }
        with_view_model(app->list_view, ListModel * m, { UNUSED(m); }, true); // redraw banner off
        return true;
    }

    // OK (short) = open the detail card for the highlighted AP. Unchanged from single-select —
    // the multi-select controls live on Left, so this muscle memory is preserved.
    if(event->key == InputKeyOk && event->type == InputTypeShort) {
        int sel = 0;
        with_view_model(app->list_view, ListModel * m, { sel = m->sel; }, false);
        if(sel < 0) sel = 0;
        if(sel >= app->wifiCount) sel = app->wifiCount - 1;
        app->selectedWifi = sel;
        app->host->audit_wifi_set_selected(app->host->app_ctx, app->selectedWifi);
        if(app->radar_pick_mode) {
            view_dispatcher_send_custom_event(app->view_dispatcher, GHOST_EVT_RADAR_OPEN);
        } else {
            app->host->wifi_next_scene(app->host->app_ctx, G5_WIFI_SCENE_INFO);
        }
        return true;
    }

    // Left (short) = tick/untick the highlighted AP for a cross-SSID multi-deauth.
    // Left (long)  = arm the deauth on every ticked AP. The paced STOP/DEAUTHADD×N/DEAUTHRUN
    //                burst holds no ViewPort lock — it is deferred to the dispatcher (C2), the
    //                same pattern as Create AP's Start (GHOST_EVT_CONFIG_AP_START).
    if(event->key == InputKeyLeft) {
        if(app->radar_pick_mode) return true;
        if(event->type == InputTypeShort) {
            with_view_model(
                app->list_view,
                ListModel * m,
                {
                    int i = m->sel;
                    if(i >= 0 && i < app->wifiCount)
                        app->wifiList[i].selected = !app->wifiList[i].selected;
                },
                true);
            return true;
        }
        if(event->type == InputTypeLong) {
            int nsel = 0;
            for(int i = 0; i < app->wifiCount; i++)
                if(app->wifiList[i].selected) nsel++;
            if(nsel > 0)
                view_dispatcher_send_custom_event(
                    app->view_dispatcher, GHOST_EVT_MULTI_DEAUTH_START);
            // nsel == 0: nothing ticked — no-op (the ">scan" hint already shows there's nothing).
            return true;
        }
        return false; // Left repeat -> ignore (no double-fire)
    }

    // Right = clear and LISTAP again. Back from the new list returns to the Scan Wi-Fi hub.
    if(event->key == InputKeyRight && event->type == InputTypeShort) {
        app->host->wifi_trigger_rescan(app->host->app_ctx);
        return true;
    }

    bool handled = false;
    with_view_model(
        app->list_view,
        ListModel * m,
        {
            int prev = m->sel;
            // wifiCount == 0 makes (wifiCount - 1) == -1. Leave sel/top alone.
            if(app->wifiCount > 0 && event->key == InputKeyUp) {
                m->sel = (m->sel > 0) ? m->sel - 1 : app->wifiCount - 1;
                if(m->sel < m->top) m->top = m->sel;
                if(m->sel >= m->top + GHOST_LIST_ROWS) m->top = m->sel - GHOST_LIST_ROWS + 1;
                handled = true;
            } else if(app->wifiCount > 0 && event->key == InputKeyDown) {
                m->sel = (m->sel < app->wifiCount - 1) ? m->sel + 1 : 0;
                if(m->sel < m->top) m->top = m->sel;
                if(m->sel >= m->top + GHOST_LIST_ROWS) m->top = m->sel - GHOST_LIST_ROWS + 1;
                handled = true;
            }
            if(handled && m->sel != prev) m->ssid_px = 0;
        },
        true);
    return handled; // Back/Left/Right unhandled -> dispatcher (Back = previous scene)
}

// 5Ghost 阶段1: scan-list ordering — strongest signal first. A scan list is most
// useful sorted by proximity (RSSI desc); invalid/unknown RSSI (>=0, shown as "--")
// sinks to the bottom. Insertion sort because Flipper's API disables qsort (same
// class as strtok/strcat); wifiCount is small (tens) so O(n^2) is fine. The struct
// carries idAP (the firmware ap_list index), which travels with each element, so an
// index-addressed firmware verb would stay correct after reordering — but every live
// verb (DEAUTH/CAPTURE) already addresses by explicit BSSID, so none are affected.
static __attribute__((noinline)) void multi_deauth_start(Ghost5App* app) {
    // Clear any stale firmware target array first, then accumulate from an empty state.
    uart_helper_send(app->uart_helper, "STOP\n", 5);
    furi_delay_ms(30);
    int added = 0;
    int skipped_dfs = 0;
    int skipped_ch = 0;
    for(int i = 0; i < app->wifiCount && added < GHOST_MULTI_DEAUTH_MAX; i++) {
        if(!app->wifiList[i].selected) continue;
        if(!g5_tx_ch(app->wifiList[i].channel)) {
            skipped_dfs++;
            if(skipped_ch == 0) skipped_ch = app->wifiList[i].channel;
            continue; // DFS / unknown: do not send DEAUTHADD
        }
        // strip colons from "AA:BB:CC:DD:EE:FF" -> 12 hex (feeds DEAUTHADD's <bssid> token)
        char bssid12[13];
        int n = 0;
        for(const char* p = app->wifiList[i].APbssid; *p && n < 12; p++)
            if(*p != ':') bssid12[n++] = *p;
        bssid12[n] = '\0';
        char cmd[44]; // "DEAUTHADD " + 12 + ' ' + 12 + ' ' + up-to-3-digit ch + "\n" + NUL = 41
        snprintf(
            cmd, sizeof(cmd), "DEAUTHADD %s FFFFFFFFFFFF %d\n", bssid12, app->wifiList[i].channel);
        uart_helper_send(app->uart_helper, cmd, strlen(cmd));
        app->wifiList[i].deauth = true; // "being deauthed" -> running-banner count
        added++;
        furi_delay_ms(30); // pace so the module's slow line reader drains each command
    }
    if(added == 0) {
        if(skipped_dfs > 0) g5_show_ch_block(app, skipped_ch);
        return;
    }
    deauth_stat_reset_all(app);
    uart_helper_send(app->uart_helper, "DEAUTHRUN\n", 10); // arm the accumulated round-robin
    wifi_set_multi_deauth(app, added > 0);
    app->host->led_set_state(
        app->host->app_ctx,
        (uint8_t)((added > 1) ? G5_FLED_ATTACK_DEAUTH_MULTI : G5_FLED_ATTACK_DEAUTH),
        0u);
    with_view_model(
        app->list_view, ListModel * m, { UNUSED(m); }, true); // switch to running banner
}

static __attribute__((noinline)) void list_networks_scene_on_enter(void* context) {
    Ghost5App* app = context;
    wifi_sync_from_host(app);
    if(!app->list_view) {
        app->list_view = ghost_add_canvas_view(
            app,
            app->host->wifi_view_ids[G5_WIFI_VIEW_LIST],
            sizeof(ListModel),
            ghost_list_draw_callback,
            ghost_list_input_callback);
    }
    app->host->set_menu_index(app->host->app_ctx, G5_MENU_IDX_LIST_WIFIS);
    ghost_oui_ensure_loaded();
    // 5Ghost 阶段1: order strongest-signal-first before the CSV export and the view
    // bind, so the on-screen list and the exported CSV share the RSSI ordering and
    // sel/top below index the sorted array. Single-threaded here (the sweep already
    // finished), so no race with the UART worker. Firmware index preserved in idAP.
    if(app->wifiCount > 1) {
        app->host->audit_wifi_sort(app->host->app_ctx);
    }
    with_view_model(
        app->list_view,
        ListModel * m,
        {
            m->app = app;
            m->sel = (app->selectedWifi >= 0 && app->selectedWifi < app->wifiCount) ?
                         app->selectedWifi :
                         0;
            if(m->sel < m->top) m->top = m->sel;
            if(m->sel >= m->top + GHOST_LIST_ROWS) m->top = m->sel - GHOST_LIST_ROWS + 1;
            if(m->top < 0) m->top = 0;
            m->ssid_px = 0;
        },
        true);
    view_dispatcher_switch_to_view(
        app->view_dispatcher, app->host->wifi_view_ids[G5_WIFI_VIEW_LIST]);
    ghost_ssid_timer_start(app);
    int deauth_cnt = 0;
    for(int i = 0; i < app->wifiCount; i++) {
        if(app->wifiList && app->wifiList[i].deauth) deauth_cnt++;
    }
    if(deauth_cnt > 0) {
        app->host->led_set_state(
            app->host->app_ctx,
            (uint8_t)((deauth_cnt > 1) ? G5_FLED_ATTACK_DEAUTH_MULTI : G5_FLED_ATTACK_DEAUTH),
            0u);
    } else {
        app->host->led_reset(app->host->app_ctx);
    }
}
static __attribute__((noinline)) bool
    list_networks_scene_on_event(void* context, SceneManagerEvent event) {
    Ghost5App* app = context;
    if(event.type == SceneManagerEventTypeBack) {
        // Skip the scan scene under this list. previous_scene would re-enter it and LISTAP again.
        app->host->wifi_back_to_hub(app->host->app_ctx);
        return true;
    }
    if(event.type == SceneManagerEventTypeCustom) {
        // Marquee tick is its own id. It must not fall through into DEAUTHADD/DEAUTHRUN.
        if(event.event == GHOST_EVT_SSID_TICK) {
            with_view_model(
                app->list_view,
                ListModel * m,
                { m->ssid_px = (uint16_t)(m->ssid_px + GHOST_SSID_SCROLL_STEP); },
                true);
            return true;
        }
        // MULTI-AP C2: Left-long posted this from the input callback; run the paced deauth burst
        // here in the dispatcher loop (no ViewPort lock held).
        if(event.event == GHOST_EVT_MULTI_DEAUTH_START) multi_deauth_start(app);
        if(event.event == GHOST_EVT_RADAR_OPEN) {
            G5IdentInfo ident;
            fw_ident_snapshot(app, &ident);
            if(ident.status == G5_FW_OFFICIAL && app->wifiList && app->selectedWifi >= 0 &&
               app->selectedWifi < app->wifiCount) {
                APDetails* ap = &app->wifiList[app->selectedWifi];
                const char* lbl = !g5_ap_is_hidden(ap->APssid) ? ap->APssid : NULL;
                if(app->host->open_wifi_radar(
                       app->host->app_ctx, 'W', ap->APbssid, (uint8_t)ap->channel, lbl)) {
                    clear_all_ap_deauth_flags(app);
                }
            }
            return true;
        }
        if(event.event == GHOST_EVT_DEAUTH_STAT) {
            G5DeauthStat snap;
            bool has_snap = false;
            if(app->ap_lines_mutex &&
               furi_mutex_acquire(app->ap_lines_mutex, FuriWaitForever) == FuriStatusOk) {
                if(app->deauth_stat_dirty) {
                    snap = app->deauth_stat_pending;
                    app->deauth_stat_dirty = false;
                    has_snap = true;
                }
                furi_mutex_release(app->ap_lines_mutex);
            }
            if(has_snap && app->multi_deauth_active) {
                with_view_model(
                    app->list_view,
                    ListModel * m,
                    {
                        UNUSED(m);
                        app->deauth_stat_list = snap;
                    },
                    true);
            }
        }
        return true;
    }
    return false;
}
static void list_networks_scene_on_exit(void* context) {
    Ghost5App* app = context;
    app->host->audit_wifi_set_selected(app->host->app_ctx, app->selectedWifi);
    ghost_ssid_timer_stop(app);
    // MULTI-AP C2: never leave the scene with a multi-deauth still running in the firmware.
    // Back-short stops it in place (input callback); this covers every other exit path (Back-long,
    // OK -> detail card, a scene switch) so the radio can't keep hitting targets after the running
    // banner is gone.
    if(app->multi_deauth_active) {
        uart_helper_send(app->uart_helper, "STOP\n", 5);
        app->multi_deauth_active = false;
        wifi_set_multi_deauth(app, false);
        deauth_stat_reset_all(app);
        for(int i = 0; i < app->wifiCount; i++) {
            app->wifiList[i].deauth = false;
            app->wifiList[i].selected = false;
        }
    }
    app->host->led_reset(app->host->app_ctx);
}

static __attribute__((noinline)) int g5_detail_deauth_launch(Ghost5App* app) {
    if(!app || !app->wifiList || app->selectedWifi < 0 || app->selectedWifi >= app->wifiCount) {
        return 0;
    }
    // 5Ghost: Deauth ALL APs sharing this SSID. A Mesh network broadcasts the same
    // name on multiple BSSIDs (different nodes/bands); deauthing only the selected BSSID
    // misses the node the client roamed to, so it looks like the attack "does nothing".
    // Accumulate the whole same-SSID group into the firmware's DEAUTHADD target array, then
    // DEAUTHRUN once so the service loop round-robins every node (MULTI-AP Card C1).
    const char* target_ssid = app->wifiList[app->selectedWifi].APssid;
    bool ssid_empty = g5_ap_is_hidden(target_ssid);
    deauth_stat_reset_all(app);
    // Clear any stale firmware target array first, then accumulate. Card A's STOP now
    // clears unconditionally (even when the radio is already IDLE), so this reliably
    // starts from an empty array rather than appending onto leftovers.
    uart_helper_send(app->uart_helper, "STOP\n", 5);
    int added = 0;
    // Accumulate protocol: DEAUTHADD <bssid12hex> <client12hex> <ch> per node; client =
    // broadcast FFFFFFFFFFFF deauths every station of that BSSID. The firmware caps the
    // array at G5_DEAUTH_MAX (8) and refuses extras (ERR:DEAUTHADD:full) without harm —
    // a mesh rarely broadcasts one name on more than 8 BSSIDs.
    for(int i = 0; i < app->wifiCount; i++) {
        bool same = ssid_empty ? (i == app->selectedWifi) :
                                 (app->wifiList[i].APssid != NULL &&
                                  strcmp(app->wifiList[i].APssid, target_ssid) == 0);
        if(!same) continue;
        if(!g5_tx_ch(app->wifiList[i].channel)) continue; // DFS sibling: no DEAUTHADD
        app->wifiList[i].deauth = true;
        char bssid12[13]; // strip colons from "AA:BB:CC:DD:EE:FF" -> 12 hex
        int n = 0;
        for(const char* p = app->wifiList[i].APbssid; *p && n < 12; p++)
            if(*p != ':') bssid12[n++] = *p;
        bssid12[n] = '\0';
        char cmd[44]; // "DEAUTHADD " + 12 + ' ' + 12 + ' ' + up-to-3-digit ch + "\n" + NUL = 41
        snprintf(
            cmd, sizeof(cmd), "DEAUTHADD %s FFFFFFFFFFFF %d\n", bssid12, app->wifiList[i].channel);
        uart_helper_send(app->uart_helper, cmd, strlen(cmd));
        added++;
    }
    if(added > 0) {
        uart_helper_send(app->uart_helper, "DEAUTHRUN\n", 10); // arm the accumulated round-robin
        app->host->led_set_state(
            app->host->app_ctx,
            (uint8_t)((added > 1) ? G5_FLED_ATTACK_DEAUTH_MULTI : G5_FLED_ATTACK_DEAUTH),
            0u);
    }
    return added;
}

static void info_wifi_button_press(GuiButtonType result, InputType type, void* context) {
    Ghost5App* app = context;
    if(result == GuiButtonTypeCenter && type == 0) {
        if(!app->wifiList || app->selectedWifi < 0 || app->selectedWifi >= app->wifiCount) {
            return;
        }
        APDetails* ap = &app->wifiList[app->selectedWifi];
        bool starting = (ap->deauth == false);
        if(starting) {
            if(!g5_tx_ch(ap->channel)) {
                g5_show_ch_block(app, ap->channel);
                return;
            }
            wifi_set_skip_sync(app, true);
            app->host->wifi_next_scene(app->host->app_ctx, G5_WIFI_SCENE_DEAUTH_CONFIRM);
            return;
        } else {
            // Firmware STOP is global (back to IDLE, stops all attack); selective
            // per-AP stop is deferred to P5. Clear every deauth flag so the UI matches.
            uart_helper_send(app->uart_helper, "STOP\n", 5);
            deauth_stat_reset_all(app);
            for(int i = 0; i < app->wifiCount; i++)
                app->wifiList[i].deauth = false;
            app->host->led_reset(app->host->app_ctx);
        }
        // redraw the detail card in place (the deauth flag flipped); don't re-run on_enter,
        // which would needlessly re-send APMAC/REASON/PORTAL to the module.
        with_view_model(app->info_view, InfoModel * m, { UNUSED(m); }, true);
    } else if(result == GuiButtonTypeLeft && type == 0) {
        app->host->wifi_handoff_to_portal(app->host->app_ctx, G5_HANDOFF_WIFI_TO_EDIT);
    } else if(result == GuiButtonTypeRight && type == 0) {
        if(!fw_has_cap(app, 'E')) return;
        if(!app->wifiList || app->selectedWifi < 0 || app->selectedWifi >= app->wifiCount) return;
        APDetails* tgt = &app->wifiList[app->selectedWifi];
        if(g5_ap_is_hidden(tgt->APssid)) return;
        if(clear_all_ap_deauth_flags(app)) {
            app->host->led_reset(app->host->app_ctx);
        }
        app->host->wifi_handoff_to_portal(app->host->app_ctx, G5_HANDOFF_WIFI_TO_EVIL);
    }
}
// 5Ghost P8 UI redesign: AP detail card. Big SSID + band chip, lock + full security
// + inverted PMF! chip (deauth-immune warning), channel + signal bars + RSSI, MAC, and
// an Edit / Deauth / Evil button row. Own Canvas View (no longer shares app->widget).

static void ghost_info_draw_callback(Canvas* canvas, void* model) {
    InfoModel* m = model;
    Ghost5App* app = m->app;
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    if(!app || !app->wifiList || app->selectedWifi < 0 || app->selectedWifi >= app->wifiCount) {
        ghost_ui_header(canvas, "AP INFO", NULL);
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, 64, 38, AlignCenter, AlignCenter, "No AP selected");
        return;
    }
    APDetails* ap = &app->wifiList[app->selectedWifi];

    // header: SSID (title) + a one-word threat verdict (right-aligned stat) that
    // teaches the PMF->attack relationship (ghost_ui_threat_hint). A long name
    // scrolls inside the same header band. A second line would cover the lock
    // (y=17) and, if the body moved down, the Edit/Deauth/Evil buttons.
    char ssid[34];
    if(g5_ap_is_hidden(ap->APssid)) {
        strcpy(ssid, "<hidden>");
    } else {
        ghost_ui_ssid(ap->APssid, ssid, sizeof(ssid));
        if(!ssid[0]) strcpy(ssid, "<hidden>");
    }
    const char* threat = ghost_ui_threat_hint(ap->security, ap->pmf);
    int stat_w = 0;
    if(threat[0]) {
        canvas_set_font(canvas, FontSecondary);
        stat_w = canvas_string_width(canvas, threat) + 6; // gap before the title
    }
    int max_w = 122 - stat_w;
    canvas_set_font(canvas, FontPrimary);
    int full_w = canvas_string_width(canvas, ssid);
    if(max_w > 0 && full_w > max_w) {
        ghost_ui_draw_window(canvas, 2, 9, max_w, ssid, m->ssid_px);
        ghost_ui_header_rule(canvas, threat[0] ? threat : NULL);
    } else {
        ghost_ui_header(canvas, ssid, threat[0] ? threat : NULL);
    }

    canvas_set_font(canvas, FontSecondary);
    // line 1..4 compact layout (y=21, 30, 39, 49) so explicit ▲Radar / ▼STA D-pad hints
    // sit cleanly above the bottom button bar without clipping any field.
    const char* pmf = ghost_ui_pmf_tag(ap->security, ap->pmf);
    int sec_maxw = 110;
    if(pmf[0]) {
        int w = canvas_string_width(canvas, pmf);
        canvas_draw_box(canvas, 126 - w - 2, 14, w + 3, 9);
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_str(canvas, 126 - w, 21, pmf);
        canvas_set_color(canvas, ColorBlack);
        sec_maxw = 126 - w - 2 - 16;
    }
    ghost_ui_lock(canvas, 4, 14, ap->security);
    char sec[28];
    if(ap->eap) {
        strncpy(sec, "Enterprise (No PSK)", sizeof(sec) - 1);
        sec[sizeof(sec) - 1] = '\0';
        if(canvas_string_width(canvas, sec) > sec_maxw) {
            strncpy(sec, "Ent (No PSK)", sizeof(sec) - 1);
            sec[sizeof(sec) - 1] = '\0';
        }
    } else {
        strncpy(sec, ghost_ui_sec_full(ap->security), sizeof(sec) - 1);
        sec[sizeof(sec) - 1] = '\0';
    }
    while(sec[0] && canvas_string_width(canvas, sec) > sec_maxw)
        sec[strlen(sec) - 1] = '\0';
    canvas_draw_str(canvas, 14, 21, sec);

    // line 2: channel + WiFi 5/6 / width / HT tag on the left, RSSI right-aligned.
    // Falls back cleanly (RSSI -> dBm, full -> compact PHY tag, then legacy band) so
    // labels never paint over RSSI on the 128px display.
    char rs[20]; // headroom for "%d RSSI" or "%ddBm"
    snprintf(rs, sizeof(rs), "%d RSSI", ap->rssi);
    int rw = canvas_string_width(canvas, rs);
    char phy_full[24];
    char phy_compact[20];
    wifi_format_ap_phy_tag(
        ap->wifi_gen, ap->bw, ap->ht, ap->off, false, phy_full, sizeof(phy_full));
    wifi_format_ap_phy_tag(
        ap->wifi_gen, ap->bw, ap->ht, ap->off, true, phy_compact, sizeof(phy_compact));
    char cb[40];
    const G5ChCap ch_cap = g5_ch_cap(ap->channel);
    const char* phy = phy_full;
    for(int attempt = 0; attempt < 3; attempt++) {
        if(attempt == 1) {
            snprintf(rs, sizeof(rs), "%ddBm", ap->rssi);
            rw = canvas_string_width(canvas, rs);
        } else if(attempt == 2) {
            phy = phy_compact;
        }
        if(ch_cap == G5ChDfsRestricted && phy[0])
            snprintf(cb, sizeof(cb), "Ch %d DFS %s", ap->channel, phy);
        else if(ch_cap == G5ChDfsRestricted)
            snprintf(cb, sizeof(cb), "Ch %d DFS", ap->channel);
        else if((ch_cap == G5ChActiveTx || ch_cap == G5ChActiveTxUnscoped) && phy[0])
            snprintf(cb, sizeof(cb), "Ch %d %s", ap->channel, phy);
        else if(ch_cap == G5ChActiveTx || ch_cap == G5ChActiveTxUnscoped)
            snprintf(cb, sizeof(cb), "Ch %d   %s", ap->channel, ghost_ui_band(ap->channel));
        else if(phy[0])
            snprintf(cb, sizeof(cb), "Ch %d ? %s", ap->channel, phy);
        else
            snprintf(cb, sizeof(cb), "Ch %d ?", ap->channel);
        if(!phy[0] || canvas_string_width(canvas, cb) + rw + 2 <= 122) break;
    }
    // 122 px is x=4 through x=126. Drop PHY rather than paint over RSSI.
    if(phy[0] && canvas_string_width(canvas, cb) + rw + 2 > 122) {
        if(ch_cap == G5ChDfsRestricted)
            snprintf(cb, sizeof(cb), "Ch %d DFS", ap->channel);
        else if(ch_cap == G5ChActiveTx || ch_cap == G5ChActiveTxUnscoped)
            snprintf(cb, sizeof(cb), "Ch %d   %s", ap->channel, ghost_ui_band(ap->channel));
        else
            snprintf(cb, sizeof(cb), "Ch %d ?", ap->channel);
    }
    canvas_draw_str(canvas, 4, 30, cb);
    canvas_draw_str(canvas, 126 - rw, 30, rs);

    // line 3: live deauth management-frame feedback while deauth is active,
    // otherwise MAC + Country/OUI.
    const bool hidden = g5_ap_is_hidden(ap->APssid);
    if(ap->deauth) {
        char dline[36];
        g5_deauth_format_detail_line(&app->deauth_stat_info, dline, sizeof(dline));
        canvas_draw_str(canvas, 4, 39, dline);
    } else {
        canvas_draw_str(canvas, 4, 39, ap->APbssid);
        int mac_w = canvas_string_width(canvas, ap->APbssid);
        int right_edge = 126;
        if(ap->cc[0]) {
            int cw = canvas_string_width(canvas, ap->cc);
            if(126 - cw > 4 + mac_w + 4) {
                canvas_draw_str(canvas, 126 - cw, 39, ap->cc);
                right_edge = 126 - cw - 4;
            }
        }
        const char* oui_vend = wifi_oui_vendor(ap->APbssid);
        if(oui_vend) {
            int vw = canvas_string_width(canvas, oui_vend);
            if(right_edge - vw > 4 + mac_w + 4)
                canvas_draw_str(canvas, right_edge - vw, 39, oui_vend);
        }
    }

    // line 4: explicit 1-bit pixel ▲Radar / ▼STA D-pad discovery bar (avoids UTF-8 glyph blanks).
    G5IdentInfo nav_ident;
    fw_ident_snapshot(app, &nav_ident);
    const bool can_radar = (nav_ident.status == G5_FW_OFFICIAL && fw_has_cap(app, 'R'));
    if(can_radar) {
        canvas_draw_dot(canvas, 24, 44);
        canvas_draw_line(canvas, 23, 45, 25, 45);
        canvas_draw_line(canvas, 22, 46, 26, 46);
        canvas_draw_str(canvas, 29, 49, "Radar");
        canvas_draw_line(canvas, 78, 44, 82, 44);
        canvas_draw_line(canvas, 79, 45, 81, 45);
        canvas_draw_dot(canvas, 80, 46);
        canvas_draw_str(canvas, 85, 49, "STA");
    } else {
        canvas_draw_line(canvas, 51, 44, 55, 44);
        canvas_draw_line(canvas, 52, 45, 54, 45);
        canvas_draw_dot(canvas, 53, 46);
        canvas_draw_str(canvas, 58, 49, "STA");
    }

    // action row: visible APs show Edit | Deauth/Stop | Evil; hidden APs expose
    // symmetric dual-entry 3-key bar Radar | Deauth/Stop | STA (Up/Left=Radar, Down/Right=STA).
    if(!hidden) {
        elements_button_left(canvas, "Edit");
        {
            const char* block = wifi_ch_block_button(g5_ch_cap(ap->channel));
            if(!block && !g5_tx_ch(ap->channel)) block = "No TX";
            if(block)
                elements_button_center(canvas, block);
            else
                elements_button_center(canvas, ap->deauth ? "Stop" : "Deauth");
        }
        elements_button_right(canvas, "Evil");
    } else {
        if(can_radar) {
            elements_button_left(canvas, "Radar");
        }
        {
            const char* block = wifi_ch_block_button(g5_ch_cap(ap->channel));
            if(!block && !g5_tx_ch(ap->channel)) block = "No TX";
            if(block)
                elements_button_center(canvas, block);
            else
                elements_button_center(canvas, ap->deauth ? "Stop" : "Deauth");
        }
        elements_button_right(canvas, "STA");
    }
}

static bool ghost_info_input_callback(InputEvent* event, void* context) {
    Ghost5App* app = context;
    if(event->type != InputTypeShort) return false;
    if(!app->wifiList || app->selectedWifi < 0 || app->selectedWifi >= app->wifiCount)
        return false;
    if(event->key == InputKeyUp) {
        // V3-05: one-key entry into RF Signal Foxhunt Radar (works for hidden APs too).
        view_dispatcher_send_custom_event(app->view_dispatcher, GHOST_EVT_RADAR_OPEN);
        return true;
    }
    const bool hidden = g5_ap_is_hidden(app->wifiList[app->selectedWifi].APssid);
    switch(event->key) {
    case InputKeyLeft:
        if(hidden) {
            view_dispatcher_send_custom_event(app->view_dispatcher, GHOST_EVT_RADAR_OPEN);
        } else {
            info_wifi_button_press(GuiButtonTypeLeft, InputTypePress, app);
        }
        return true;
    case InputKeyOk:
        info_wifi_button_press(GuiButtonTypeCenter, InputTypePress, app);
        return true;
    case InputKeyRight:
        if(hidden) {
            view_dispatcher_send_custom_event(app->view_dispatcher, GHOST_EVT_OPEN_STA_LIST);
        } else {
            info_wifi_button_press(GuiButtonTypeRight, InputTypePress, app);
        }
        return true;
    case InputKeyDown:
        // 5Ghost FUNC-A + V3-07: open station (client) list for any AP including hidden APs.
        view_dispatcher_send_custom_event(app->view_dispatcher, GHOST_EVT_OPEN_STA_LIST);
        return true;
    default:
        return false; // Back -> dispatcher (Back = previous scene)
    }
}

static __attribute__((noinline)) void info_wifi_scene_on_enter(void* context) {
    Ghost5App* app = context;
    wifi_sync_from_host(app);
    if(!app->info_view) {
        app->info_view = ghost_add_canvas_view(
            app,
            app->host->wifi_view_ids[G5_WIFI_VIEW_INFO],
            sizeof(InfoModel),
            ghost_info_draw_callback,
            ghost_info_input_callback);
    }
    ghost_oui_ensure_loaded();
    with_view_model(
        app->info_view,
        InfoModel * m,
        {
            m->app = app;
            m->ssid_px = 0;
        },
        true);
    view_dispatcher_switch_to_view(
        app->view_dispatcher, app->host->wifi_view_ids[G5_WIFI_VIEW_INFO]);
    if(app->wifiList && app->selectedWifi >= 0 && app->selectedWifi < app->wifiCount &&
       app->wifiList[app->selectedWifi].deauth) {
        int deauth_cnt = 0;
        for(int i = 0; i < app->wifiCount; i++) {
            if(app->wifiList[i].deauth) deauth_cnt++;
        }
        app->host->led_set_state(
            app->host->app_ctx,
            (uint8_t)((deauth_cnt > 1) ? G5_FLED_ATTACK_DEAUTH_MULTI : G5_FLED_ATTACK_DEAUTH),
            0u);
    } else {
        app->host->led_reset(app->host->app_ctx);
    }

    if(app->info_skip_sync) {
        wifi_set_skip_sync(app, false);
        ghost_ssid_timer_start(app);
        return;
    }

    G5IdentInfo ident;
    fw_ident_snapshot(app, &ident);
    if(ident.status != G5_FW_OFFICIAL) {
        // Unofficial / auth=N hardware is scan-only; skip write-side APMAC/REASON/PORTAL
        // commands so viewing an AP detail card never triggers ERR:AUTH popups.
        ghost_ssid_timer_start(app);
        return;
    }

    // push the current attack params to the firmware (unchanged from the widget version)
    char cmd[26] = "";
    snprintf(cmd, 25, "APMAC %s\n", app->customMac);
    uart_helper_send(app->uart_helper, cmd, strlen(cmd));
    furi_delay_ms(200);
    snprintf(cmd, 13, "REASON %d\n", app->deauthReason);
    uart_helper_send(app->uart_helper, cmd, strlen(cmd));
    furi_delay_ms(200);
    snprintf(cmd, 13, "PORTAL %d\n", app->captivePortal);
    uart_helper_send(app->uart_helper, cmd, strlen(cmd));
    furi_delay_ms(200);
    // After the UART burst. The tick must not re-enter this function.
    ghost_ssid_timer_start(app);
}
static __attribute__((noinline)) bool
    info_wifi_scene_on_event(void* context, SceneManagerEvent event) {
    Ghost5App* app = context;
    if(event.type == SceneManagerEventTypeCustom && event.event == GHOST_EVT_SSID_TICK) {
        with_view_model(
            app->info_view,
            InfoModel * m,
            { m->ssid_px = (uint16_t)(m->ssid_px + GHOST_SSID_SCROLL_STEP); },
            true);
        return true;
    }
    if(event.type == SceneManagerEventTypeCustom && event.event == GHOST_EVT_DEAUTH_STAT) {
        G5DeauthStat snap;
        bool has_snap = false;
        if(app->ap_lines_mutex &&
           furi_mutex_acquire(app->ap_lines_mutex, FuriWaitForever) == FuriStatusOk) {
            if(app->deauth_stat_dirty) {
                snap = app->deauth_stat_pending;
                app->deauth_stat_dirty = false;
                has_snap = true;
            }
            furi_mutex_release(app->ap_lines_mutex);
        }
        if(has_snap && app->wifiList && app->selectedWifi >= 0 &&
           app->selectedWifi < app->wifiCount && app->wifiList[app->selectedWifi].deauth) {
            with_view_model(
                app->info_view,
                InfoModel * m,
                {
                    UNUSED(m);
                    app->deauth_stat_info = snap;
                },
                true);
        }
        return true;
    }
    if(event.type == SceneManagerEventTypeCustom && event.event == GHOST_EVT_OPEN_STA_LIST) {
        clear_all_ap_deauth_flags(app);
        app->host->wifi_next_scene(app->host->app_ctx, G5_WIFI_SCENE_STA_LIST);
        return true;
    }
    if(event.type == SceneManagerEventTypeCustom && event.event == GHOST_EVT_RADAR_OPEN) {
        G5IdentInfo ident;
        fw_ident_snapshot(app, &ident);
        if(ident.status != G5_FW_OFFICIAL || !fw_has_cap(app, 'R')) {
            return true;
        }
        if(app->wifiList && app->selectedWifi >= 0 && app->selectedWifi < app->wifiCount) {
            APDetails* ap = &app->wifiList[app->selectedWifi];
            const char* lbl = !g5_ap_is_hidden(ap->APssid) ? ap->APssid : NULL;
            if(app->host->open_wifi_radar(
                   app->host->app_ctx, 'W', ap->APbssid, (uint8_t)ap->channel, lbl)) {
                clear_all_ap_deauth_flags(app);
                wifi_set_skip_sync(app, true);
            }
        }
        return true;
    }
    return false;
}
static void info_wifi_scene_on_exit(void* context) {
    Ghost5App* app = context;
    ghost_ssid_timer_stop(app);
    app->host->led_reset(app->host->app_ctx);
}

static void deauth_confirm_button_cb(GuiButtonType result, InputType type, void* context) {
    Ghost5App* app = context;
    if(type != InputTypeShort) return;
    if(result == GuiButtonTypeLeft) {
        view_dispatcher_send_custom_event(app->view_dispatcher, GHOST_EVT_DEAUTH_CANCEL);
    } else if(result == GuiButtonTypeRight) {
        view_dispatcher_send_custom_event(app->view_dispatcher, GHOST_EVT_DEAUTH_CONFIRM);
    }
}

static void deauth_confirm_scene_on_enter(void* context) {
    Ghost5App* app = context;
    widget_reset(app->widget);
    widget_add_string_element(app->widget, 64, 2, AlignCenter, AlignTop, FontPrimary, "TX Review");
    if(app->wifiList && app->selectedWifi >= 0 && app->selectedWifi < app->wifiCount) {
        const APDetails* ap = &app->wifiList[app->selectedWifi];
        char ch_line[32];
        char act_line[32];
        g5_format_deauth_review_ch(ap->channel, ch_line, sizeof(ch_line));
        g5_format_deauth_review_action(ap->security, ap->pmf, act_line, sizeof(act_line));
        widget_add_string_element(
            app->widget, 64, 15, AlignCenter, AlignTop, FontSecondary, ap->APbssid);
        widget_add_string_element(
            app->widget, 64, 26, AlignCenter, AlignTop, FontSecondary, ch_line);
        widget_add_string_element(
            app->widget, 64, 37, AlignCenter, AlignTop, FontSecondary, act_line);
        widget_add_button_element(
            app->widget, GuiButtonTypeRight, "Send", deauth_confirm_button_cb, app);
    }
    widget_add_button_element(
        app->widget, GuiButtonTypeLeft, "Cancel", deauth_confirm_button_cb, app);
    view_dispatcher_switch_to_view(
        app->view_dispatcher, app->host->shared_view_ids[G5_SHARED_VIEW_WIDGET]);
}

static __attribute__((noinline)) bool
    deauth_confirm_scene_on_event(void* context, SceneManagerEvent event) {
    Ghost5App* app = context;
    if(event.type != SceneManagerEventTypeCustom) return false;
    if(event.event == GHOST_EVT_DEAUTH_CANCEL) {
        wifi_set_skip_sync(app, true);
        app->host->prev_scene(app->host->app_ctx);
        return true;
    }
    if(event.event == GHOST_EVT_DEAUTH_CONFIRM) {
        if(!app->wifiList || app->selectedWifi < 0 || app->selectedWifi >= app->wifiCount) {
            wifi_set_skip_sync(app, true);
            app->host->prev_scene(app->host->app_ctx);
            return true;
        }
        const APDetails* ap = &app->wifiList[app->selectedWifi];
        if(!g5_tx_ch(ap->channel)) {
            int ch = ap->channel;
            wifi_set_skip_sync(app, true);
            app->host->prev_scene(app->host->app_ctx);
            wifi_set_skip_sync(app, true);
            g5_show_ch_block(app, ch);
            return true;
        }
        const int security = ap->security;
        const int pmf = ap->pmf;
        const int added = g5_detail_deauth_launch(app);
        wifi_set_skip_sync(app, true);
        app->host->prev_scene(app->host->app_ctx);
        if(added > 0) {
            const char* pmf_note = g5_deauth_pmf_result_text(security, pmf);
            if(pmf_note != NULL) {
                wifi_set_skip_sync(app, true);
                app->host->show_error_popup(app->host->app_ctx, "PMF Required", pmf_note);
            }
        }
        return true;
    }
    return false;
}

static void deauth_confirm_scene_on_exit(void* context) {
    Ghost5App* app = context;
    widget_reset(app->widget);
}

// V3-08A: BLE scan/list/detail/GATT/raw/Saved-Adverts migrated to fap/plugins/ble/ble_plugin.c

// ============================ 5Ghost FUNC-A: station list ====================
// WiFi station (client) list for ONE AP. Rich rows (MAC + RSSI), mirrors the
// wifi/BLE list views. OK on a row sends a PRECISE per-client DEAUTH (that
// station's MAC as the <client> token, not the broadcast FFFFFFFFFFFF).
static void sta_list_draw_callback(Canvas* canvas, void* model) {
    ListModel* m = model;
    Ghost5App* app = m->app;
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);

    const bool locked = app && app->ap_lines_mutex &&
                        furi_mutex_acquire(app->ap_lines_mutex, FuriWaitForever) == FuriStatusOk;
    if(!app || app->staCount <= 0 || !app->staList) {
        if(locked) furi_mutex_release(app->ap_lines_mutex);
        const char* main_s;
        const char* sub_s;
        ghost_uart_empty_copy(
            app,
            app && app->sta_scan_timed_out,
            "No clients",
            "5GHz AP, or none active",
            &main_s,
            &sub_s);
        ghost_ui_header(canvas, "Clients", NULL);
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(canvas, 64, 32, AlignCenter, AlignCenter, main_s);
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, 64, 46, AlignCenter, AlignCenter, sub_s);
        return;
    }

    char title[24];
    if(app->selectedWifi >= 0 && app->selectedWifi < app->wifiCount &&
       g5_ch_cap(app->wifiList[app->selectedWifi].channel) == G5ChDfsRestricted)
        snprintf(title, sizeof(title), "DFS RX %d", app->staCount);
    else
        snprintf(title, sizeof(title), "Clients: %d", app->staCount);
    ghost_ui_header(canvas, title, ">:Radar");

    for(int row = 0; row < GHOST_LIST_ROWS; row++) {
        int i = m->top + row;
        if(i >= app->staCount) break;
        StaDetails* st = &app->staList[i];
        int y = GHOST_LIST_TOP + row * GHOST_LIST_RH;
        int yb = y + GHOST_LIST_RH - 3;
        bool sel = (i == m->sel);
        if(sel) {
            canvas_set_color(canvas, ColorBlack);
            canvas_draw_box(canvas, 0, y, 121, GHOST_LIST_RH); // room for scrollbar
            canvas_set_color(canvas, ColorWhite);
        } else {
            canvas_set_color(canvas, ColorBlack);
        }
        canvas_set_font(canvas, FontSecondary);

        // RSSI right-aligned (negative dBm; 0/positive = not reported -> "--")
        char rs[12];
        if(st->rssi < 0)
            snprintf(rs, sizeof(rs), "%d", st->rssi);
        else
            strcpy(rs, "--");
        int rw = canvas_string_width(canvas, rs);
        canvas_draw_str(canvas, 116 - rw, yb, rs);

        // MAC from the colon-less 12hex. Vendor after it when both fit; otherwise
        // the colon MAC alone, same as before.
        char mac[18];
        snprintf(
            mac,
            sizeof(mac),
            "%c%c:%c%c:%c%c:%c%c:%c%c:%c%c",
            st->mac[0],
            st->mac[1],
            st->mac[2],
            st->mac[3],
            st->mac[4],
            st->mac[5],
            st->mac[6],
            st->mac[7],
            st->mac[8],
            st->mac[9],
            st->mac[10],
            st->mac[11]);
        const char* vend = wifi_oui_vendor(st->mac);
        int limit = 112 - rw;
        if(limit < 0) limit = 0;
        int mac_px = canvas_string_width(canvas, mac);
        int vend_w = (vend && vend[0]) ? canvas_string_width(canvas, vend) : 0;
        if(vend_w > 0 && mac_px + 4 + vend_w <= limit) {
            canvas_draw_str(canvas, 4, yb, mac);
            canvas_draw_str(canvas, 4 + mac_px + 4, yb, vend);
        } else if(vend_w > 0) {
            char compact[13];
            memcpy(compact, st->mac, 12);
            compact[12] = '\0';
            int cw = canvas_string_width(canvas, compact);
            if(cw + 4 + vend_w <= limit) {
                canvas_draw_str(canvas, 4, yb, compact);
                canvas_draw_str(canvas, 4 + cw + 4, yb, vend);
            } else {
                while(mac[0] && canvas_string_width(canvas, mac) > limit)
                    mac[strlen(mac) - 1] = '\0';
                canvas_draw_str(canvas, 4, yb, mac);
            }
        } else {
            while(mac[0] && canvas_string_width(canvas, mac) > limit)
                mac[strlen(mac) - 1] = '\0';
            canvas_draw_str(canvas, 4, yb, mac);
        }
    }

    canvas_set_color(canvas, ColorBlack);
    if(app->staCount > GHOST_LIST_ROWS)
        elements_scrollbar_pos(
            canvas, 125, GHOST_LIST_TOP, 64 - GHOST_LIST_TOP, m->sel, app->staCount);
    if(locked) furi_mutex_release(app->ap_lines_mutex);
}

static bool sta_list_input_callback(InputEvent* event, void* context) {
    Ghost5App* app = context;
    if(event->type != InputTypeShort && event->type != InputTypeRepeat) return false;

    if(app->staCount <= 0) return false; // Back -> dispatcher -> previous scene

    if(event->key == InputKeyUp || event->key == InputKeyDown) {
        with_view_model(
            app->sta_list_view,
            ListModel * m,
            {
                if(event->key == InputKeyUp) {
                    if(m->sel > 0) m->sel--;
                } else {
                    if(m->sel < app->staCount - 1) m->sel++;
                }
                if(m->sel < m->top) m->top = m->sel;
                if(m->sel >= m->top + GHOST_LIST_ROWS) m->top = m->sel - GHOST_LIST_ROWS + 1;
            },
            true);
        return true;
    }

    if(event->key == InputKeyRight && event->type == InputTypeShort) {
        int sel = 0;
        with_view_model(app->sta_list_view, ListModel * m, { sel = m->sel; }, false);
        if(sel < 0) sel = 0;
        if(sel >= app->staCount) sel = app->staCount - 1;
        app->selectedSta = sel;
        view_dispatcher_send_custom_event(app->view_dispatcher, GHOST_EVT_RADAR_OPEN);
        return true;
    }

    if(event->key == InputKeyOk) {
        int sel = 0;
        with_view_model(app->sta_list_view, ListModel * m, { sel = m->sel; }, false);
        if(sel < 0) sel = 0;
        if(sel >= app->staCount) sel = app->staCount - 1;
        app->selectedSta = sel;
        // A3 precise deauth: bssid = selected AP (colon-less), client = this station's
        // MAC (already colon-less 12hex from STASCAN), ch = AP channel. Unlike the detail
        // card's broadcast FFFFFFFFFFFF, this deauths ONLY this one station.
        if(app->selectedWifi >= 0 && app->selectedWifi < app->wifiCount) {
            APDetails* ap = &app->wifiList[app->selectedWifi];
            if(!g5_tx_ch(ap->channel)) {
                g5_show_ch_block(app, ap->channel);
                return true;
            }
            char bssid12[13];
            int n = 0;
            for(const char* p = ap->APbssid; *p && n < 12; p++)
                if(*p != ':') bssid12[n++] = *p;
            bssid12[n] = '\0';
            char cmd[48];
            snprintf(
                cmd, sizeof(cmd), "DEAUTH %s %s %d\n", bssid12, app->staList[sel].mac, ap->channel);
            uart_helper_send(app->uart_helper, cmd, strlen(cmd));
            app->host->notify_single_vibro(app->host->app_ctx);
            ghost_fled_note_queue_delay(60u);
            app->host->led_set_state(app->host->app_ctx, (uint8_t)(G5_FLED_ATTACK_DEAUTH), 0u);
        }
        return true;
    }
    return false;
}

static void sta_list_finish_scan(Ghost5App* app, bool timed_out) {
    app->host->wifi_sta_scan_end(app->host->app_ctx, false);
    app->sta_scan_timed_out = timed_out;
    with_view_model(
        app->sta_list_view,
        ListModel * m,
        {
            m->app = app;
            m->sel = 0;
            m->top = 0;
        },
        true);
    view_dispatcher_switch_to_view(
        app->view_dispatcher, app->host->wifi_view_ids[G5_WIFI_VIEW_STA]);
}

// staListScene: send STASCAN for the selected AP, show live non-blocking progress view until
// STA:OK (or timeout), then show the client list. Back sends STOP and exits in <100ms.
static __attribute__((noinline)) void sta_list_scene_on_enter(void* context) {
    Ghost5App* app = context;
    wifi_sync_from_host(app);
    ghost_oui_ensure_loaded();
    if(!app->sta_list_view) {
        app->sta_list_view = ghost_add_canvas_view(
            app,
            app->host->wifi_view_ids[G5_WIFI_VIEW_STA],
            sizeof(ListModel),
            sta_list_draw_callback,
            sta_list_input_callback);
    }

    if(app->sta_reuse_list && app->staList && app->staCount > 0) {
        app->sta_reuse_list = false;
        int sel = app->selectedSta;
        if(sel < 0) sel = 0;
        if(sel >= app->staCount) sel = app->staCount - 1;
        int top = 0;
        if(sel >= GHOST_LIST_ROWS) top = sel - GHOST_LIST_ROWS + 1;
        with_view_model(
            app->sta_list_view,
            ListModel * m,
            {
                m->app = app;
                m->sel = sel;
                m->top = top;
            },
            true);
        view_dispatcher_switch_to_view(
            app->view_dispatcher, app->host->wifi_view_ids[G5_WIFI_VIEW_STA]);
        return;
    }
    app->sta_reuse_list = false;

    app->host->wifi_sta_scan_end(app->host->app_ctx, false);
    wifi_free_sta_list(app); // fixed-width rows: single free
    app->staList = NULL;
    app->staCount = 0;

    if(app->uart_port_busy || !app->uart_helper || app->selectedWifi < 0 ||
       app->selectedWifi >= app->wifiCount) {
        sta_list_finish_scan(app, true);
        return;
    }

    // STASCAN scans ONE AP's clients on its channel: colon-less BSSID + channel + 8s.
    APDetails* ap = &app->wifiList[app->selectedWifi];
    app->sta_scan_done = false;
    app->sta_scan_timed_out = false;
    app->host->wifi_sta_scan_begin(app->host->app_ctx, ap->channel);
    app->host->led_set_state(app->host->app_ctx, (uint8_t)G5_FLED_SCAN_STA, 0u);
    char bssid12[13];
    int n = 0;
    for(const char* p = ap->APbssid; *p && n < 12; p++)
        if(*p != ':') bssid12[n++] = *p;
    bssid12[n] = '\0';
    char cmd[48];
    snprintf(cmd, sizeof(cmd), "STASCAN %s %d 8\n", bssid12, ap->channel);
    uart_helper_send(app->uart_helper, cmd, strlen(cmd));
}

static __attribute__((noinline)) bool
    sta_list_scene_on_event(void* context, SceneManagerEvent event) {
    Ghost5App* app = context;
    if(event.type == SceneManagerEventTypeBack) {
        if(app->host->audit_scan_is_mode(app->host->app_ctx, G5_PLUGIN_SCAN_MODE_STA)) {
            app->host->wifi_sta_scan_end(app->host->app_ctx, true);
        }
        return false;
    }
    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == GHOST_EVT_RADAR_OPEN) {
            G5IdentInfo ident;
            fw_ident_snapshot(app, &ident);
            if(ident.status != G5_FW_OFFICIAL) {
                return true;
            }
            if(app->staList && app->selectedSta >= 0 && app->selectedSta < app->staCount &&
               app->wifiList && app->selectedWifi >= 0 && app->selectedWifi < app->wifiCount) {
                StaDetails* st = &app->staList[app->selectedSta];
                APDetails* ap = &app->wifiList[app->selectedWifi];
                const char* vend = wifi_oui_vendor(st->mac);
                if(app->host->open_wifi_radar(
                       app->host->app_ctx, 'S', st->mac, (uint8_t)ap->channel, vend)) {
                    app->sta_reuse_list = true;
                }
            }
            return true;
        }
        if(!app->host->audit_scan_is_mode(app->host->app_ctx, G5_PLUGIN_SCAN_MODE_STA)) {
            return false;
        }
        if(event.event == GHOST_EVT_SCAN_DONE) {
            if(app->host->scan_done_matches_gen(app->host->app_ctx)) {
                app->sta_scan_done = true;
                app->host->wifi_sta_scan_end(app->host->app_ctx, false);
                sta_list_finish_scan(app, false);
            }
            return true;
        }
        if(event.event == GHOST_EVT_SCAN_TICK) {
            if(app->sta_scan_done || app->host->scan_done_matches_gen(app->host->app_ctx)) {
                app->host->wifi_sta_scan_end(app->host->app_ctx, false);
                sta_list_finish_scan(app, false);
                return true;
            }
            int elapsed = 0;
            int wait_left = 0;
            app->host->scan_tick_advance(app->host->app_ctx, &elapsed, &wait_left);
            if((elapsed & 1) == 0) {
                app->host->led_pulse_state(app->host->app_ctx, (uint8_t)G5_FLED_SCAN_STA);
            }
            if(wait_left <= 0) {
                app->host->wifi_sta_scan_end(app->host->app_ctx, true);
                sta_list_finish_scan(app, true);
                return true;
            }
            app->host->audit_scan_progress_refresh(app->host->app_ctx);
            return true;
        }
    }
    return false;
}

static void sta_list_scene_on_exit(void* context) {
    Ghost5App* app = context;
    if(app->host->audit_scan_is_mode(app->host->app_ctx, G5_PLUGIN_SCAN_MODE_STA)) {
        app->host->wifi_sta_scan_end(app->host->app_ctx, true);
    } else {
        app->host->led_reset(app->host->app_ctx);
    }
    ghost_free_canvas_view(app, app->host->wifi_view_ids[G5_WIFI_VIEW_STA], &app->sta_list_view);
}
// ========================== end 5Ghost FUNC-A: station list ==================

static bool wifi_plugin_on_uart_line(void* ctx, const char* line, uint32_t* out_custom_event) {
    Ghost5App* app = ctx;
    if(!app || !line) return false;

    if(strncmp(line, "STA:", 4) == 0 && strncmp(line, "STA:OK", 6) != 0) {
        if(!app->host->wifi_sta_rx_accepts(app->host->app_ctx)) {
            return true;
        }
        if(!app->ap_lines_mutex ||
           furi_mutex_acquire(app->ap_lines_mutex, FuriWaitForever) != FuriStatusOk) {
            return true;
        }
        char buffer[64];
        strncpy(buffer, line + 4, sizeof(buffer) - 1);
        buffer[sizeof(buffer) - 1] = '\0';
        char* fields[4] = {0};
        int nf = 0;
        char* p = buffer;
        fields[nf++] = p;
        while(nf < 4 && (p = strchr(p, '|')) != NULL) {
            *p = '\0';
            p++;
            fields[nf++] = p;
        }
        if(nf >= 4) {
            StaDetails d = {0};
            d.idx = atoi(fields[0]);
            strncpy(d.mac, fields[1], sizeof(d.mac) - 1);
            d.rssi = atoi(fields[2]);
            d.frames = atoi(fields[3]);
            StaDetails* grown =
                realloc(app->staList, sizeof(StaDetails) * (size_t)(app->staCount + 1));
            if(grown) {
                app->staList = grown;
                app->staList[app->staCount] = d;
                app->staCount++;
            }
        }
        furi_mutex_release(app->ap_lines_mutex);
        /* Return false so host uart_process_line also increments host app->staCount for live progress bar. */
        return false;
    }

    if(strncmp(line, "DEAUTHSTAT:", 11) == 0) {
        G5DeauthStat parsed;
        if(g5_deauth_parse_stat(line, &parsed)) {
            if(app->ap_lines_mutex &&
               furi_mutex_acquire(app->ap_lines_mutex, FuriWaitForever) == FuriStatusOk) {
                app->deauth_stat_pending = parsed;
                app->deauth_stat_dirty = true;
                furi_mutex_release(app->ap_lines_mutex);
            }
            if(out_custom_event) *out_custom_event = GHOST_EVT_DEAUTH_STAT;
        }
        return true;
    }

    return false;
}

static void* wifi_plugin_create(const G5PluginHost* host) {
    if(!host || host->abi_version != G5_PLUGIN_API_VER) return NULL;
    Ghost5App* app = calloc(1, sizeof(Ghost5App));
    if(!app) return NULL;
    app->ap_lines_mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    if(!app->ap_lines_mutex) {
        free(app);
        return NULL;
    }
    s_wifi_host = host;
    app->host = host;
    app->view_dispatcher = host->view_dispatcher;
    app->widget = host->widget;
    app->ssid_timer = furi_timer_alloc(ghost_ssid_timer_callback, FuriTimerTypePeriodic, app);
    g5_deauth_stat_reset(&app->deauth_stat_info);
    g5_deauth_stat_reset(&app->deauth_stat_list);
    g5_deauth_stat_reset(&app->deauth_stat_pending);
    wifi_sync_from_host(app);
    return app;
}

static void wifi_plugin_destroy(void* ctx) {
    Ghost5App* app = ctx;
    if(!app) return;
    const G5PluginHost* h = app->host;

    if(app->ssid_timer) {
        furi_timer_stop(app->ssid_timer);
        furi_timer_free(app->ssid_timer);
        app->ssid_timer = NULL;
    }
    if(h && h->audit_scan_is_mode && h->audit_scan_is_mode(h->app_ctx, G5_PLUGIN_SCAN_MODE_STA)) {
        h->wifi_sta_scan_end(h->app_ctx, true);
    }

    if(h) {
        ghost_free_canvas_view(app, h->wifi_view_ids[G5_WIFI_VIEW_LIST], &app->list_view);
        ghost_free_canvas_view(app, h->wifi_view_ids[G5_WIFI_VIEW_INFO], &app->info_view);
        ghost_free_canvas_view(app, h->wifi_view_ids[G5_WIFI_VIEW_STA], &app->sta_list_view);
        if(h->widget) widget_reset(h->widget);
    }

    wifi_free_sta_list(app);
    ghost_oui_unload();
    if(app->ap_lines_mutex) furi_mutex_free(app->ap_lines_mutex);
    s_wifi_host = NULL;
    free(app);
}

static void wifi_plugin_on_scene_enter(void* ctx, uint8_t local_scene) {
    switch((G5WifiSceneId)local_scene) {
    case G5_WIFI_SCENE_LIST:
        list_networks_scene_on_enter(ctx);
        break;
    case G5_WIFI_SCENE_INFO:
        info_wifi_scene_on_enter(ctx);
        break;
    case G5_WIFI_SCENE_DEAUTH_CONFIRM:
        deauth_confirm_scene_on_enter(ctx);
        break;
    case G5_WIFI_SCENE_STA_LIST:
        sta_list_scene_on_enter(ctx);
        break;
    default:
        break;
    }
}

static bool wifi_plugin_on_scene_event(void* ctx, uint8_t local_scene, SceneManagerEvent event) {
    switch((G5WifiSceneId)local_scene) {
    case G5_WIFI_SCENE_LIST:
        return list_networks_scene_on_event(ctx, event);
    case G5_WIFI_SCENE_INFO:
        return info_wifi_scene_on_event(ctx, event);
    case G5_WIFI_SCENE_DEAUTH_CONFIRM:
        return deauth_confirm_scene_on_event(ctx, event);
    case G5_WIFI_SCENE_STA_LIST:
        return sta_list_scene_on_event(ctx, event);
    default:
        return false;
    }
}

static void wifi_plugin_on_scene_exit(void* ctx, uint8_t local_scene) {
    switch((G5WifiSceneId)local_scene) {
    case G5_WIFI_SCENE_LIST:
        list_networks_scene_on_exit(ctx);
        break;
    case G5_WIFI_SCENE_INFO:
        info_wifi_scene_on_exit(ctx);
        break;
    case G5_WIFI_SCENE_DEAUTH_CONFIRM:
        deauth_confirm_scene_on_exit(ctx);
        break;
    case G5_WIFI_SCENE_STA_LIST:
        sta_list_scene_on_exit(ctx);
        break;
    default:
        break;
    }
}

static const G5PluginVtable kWifiPluginVtable = {
    .abi_version = G5_PLUGIN_API_VER,
    .kind = G5_PLUGIN_WIFI,
    .create = wifi_plugin_create,
    .destroy = wifi_plugin_destroy,
    .on_scene_enter = wifi_plugin_on_scene_enter,
    .on_scene_event = wifi_plugin_on_scene_event,
    .on_scene_exit = wifi_plugin_on_scene_exit,
    .on_uart_line = wifi_plugin_on_uart_line,
};

static const FlipperAppPluginDescriptor kWifiPluginDescriptor = {
    .appid = G5_PLUGIN_APP_ID,
    .ep_api_version = G5_PLUGIN_API_VER,
    .entry_point = &kWifiPluginVtable,
};

const FlipperAppPluginDescriptor* g5_wifi_plugin_ep(void) {
    return &kWifiPluginDescriptor;
}
