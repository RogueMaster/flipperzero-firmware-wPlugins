#include "../../config_ap_layout.h"
#include "../../evil_funnel.h"
#include "../../g5_plugin_api.h"

#include <datetime/datetime.h>
#include <dialogs/dialogs.h>
#include <flipper_application/flipper_application.h>
#include <furi.h>
#include <furi_hal.h>
#include <furi_hal_random.h>
#include <furi_hal_vibro.h>
#include <gui/modules/text_box.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TAG "5GhostPortal"

#define MAC_LENGH                   6
#define CUSTOM_PORTAL_IDX           1
#define CUSTOM_PORTAL_MAX           4096u
#define CUSTOM_PORTAL_BASENAME_MAX  32u
#define CAPTIVE_PORTAL_SIZE         2
#define GHOST_CHANNEL_COUNT         59u
#define GHOST_CREDS_MAX             1000u
#define GHOST_EVIL_CRED_Q_SLOTS     4u
#define GHOST_EVIL_CRED_MAX         128u
#define GHOST_EVIL_DISP_MAX         (GHOST_CREDS_MAX + 256u)
#define G5_EVIL_VIBRO_MS            45u
#define G5_EVIL_VIBRO_GAP_MS        600u
#define PORTAL_ACK_TIMEOUT_MS       1000u
#define PORTAL_STOP_TIMEOUT_MS      2500u
#define PORTAL_STOP_TEARDOWN_MS     400u
#define PORTAL_PHTML_BEGIN_MS       1500u
#define PORTAL_PHTML_CHUNK_MS       1000u
#define PORTAL_APSTART_TIMEOUT_MS   7000u

typedef enum {
    G5PortalProtoIdle = 0,
    G5PortalProtoWaitStop,
    G5PortalProtoWaitPhtml,
    G5PortalProtoWaitPassword,
    G5PortalProtoWaitApmac,
    G5PortalProtoWaitChannel,
    G5PortalProtoWaitPortal,
    G5PortalProtoWaitApstart,
} G5PortalProtoWait;

typedef enum {
    G5PortalAckPending = 0,
    G5PortalAckOk,
    G5PortalAckErr,
    G5PortalAckTimeout,
} G5PortalAckStatus;

#define GHOST_EVT_EV_CRED               G5_EVT_EV_CRED
#define GHOST_EVT_LOAD_PORTAL           G5_EVT_LOAD_PORTAL
#define GHOST_EVT_CONFIG_AP_REBUILD     G5_EVT_CONFIG_AP_REBUILD
#define GHOST_EVT_CONFIG_ATTACK_REBUILD G5_EVT_CONFIG_ATTACK_REBUILD
#define GHOST_EVT_CONFIG_AP_START       G5_EVT_CONFIG_AP_START
#define GHOST_EVT_EV_STAT               G5_EVT_EV_STAT
#define GHOST_EVT_EV_VIBRO_OFF          G5_EVT_EV_VIBRO_OFF

static const char* const captive_portals[CAPTIVE_PORTAL_SIZE] = {
    "Default",
    "Custom (SD)",
};

typedef enum {
    GhostPortalLoadCancelled,
    GhostPortalLoadReady,
    GhostPortalLoadFailed,
} GhostPortalLoadResult;

static const char* const deauth_reasons[25] = {
    "0:Reserved",       "1:Unspecified",   "2:Auth invalid",  "3:Leaving BSS",
    "4:Inactivity",     "5:AP full",       "6:Class2 unauth", "7:Class3 unassoc",
    "8:STA left BSS",   "9:STA unauth",    "10:Bad power cap","11:Bad channels",
    "12:BSS transition","13:Invalid IE",   "14:MIC failure",  "15:4-way timeout",
    "16:Group timeout", "17:IE mismatch",  "18:Bad grp cipher","19:Bad pair cipher",
    "20:Invalid AKMP",  "21:Bad RSNE ver", "22:Bad RSNE cap", "23:802.1X failed",
    "24:Cipher policy",
};

static const char* const mac_type[4] = {
    "Default",
    "Random",
    "Custom",
    "Same as AP",
};

static const char* const securityType[2] = {
    "OPEN",
    "WPA",
};

static const uint8_t kChannelNums[GHOST_CHANNEL_COUNT] = {
    1,   2,   3,   4,   5,   6,   7,   8,   9,   10,  11,  12,  13,  14,  36,
    38,  40,  42,  44,  46,  48,  50,  52,  54,  56,  58,  60,  62,  64,  100,
    102, 104, 106, 108, 110, 112, 114, 116, 118, 120, 122, 124, 126, 128, 132,
    134, 136, 138, 140, 142, 144, 149, 151, 153, 155, 157, 159, 161, 165,
};

typedef struct {
    const G5PluginHost* host;
    ViewDispatcher* view_dispatcher;
    VariableItemList* variableList;
    TextInput* text_input;
    ByteInput* byteInput;
    Submenu* submenu;
    Widget* widget;
    TextBox* text_box;
    View* channel_view;
    FuriMutex* ap_lines_mutex;
    int submenuIndex;
    char ssidAP[32];
    uint8_t ssidAPLength;
    char passwordAP[64];
    int passwordAPLength;
    int securityAP;
    uint8_t channelAP;
    int captivePortal;
    int deauthReason;
    int mac_type;
    char customMac[18];
    uint8_t byte_input_store[MAC_LENGH];
    G5PortalProtoWait proto_wait;
    G5PortalAckStatus proto_ack;
    char proto_err[32];
    bool proto_stop_dirty;
    bool evil_ap_running;
    bool evil_clone_failed;
    char evil_clone_err[96];
    bool custom_portal_ready;
    bool custom_portal_load_failed;
    char custom_portal_basename[CUSTOM_PORTAL_BASENAME_MAX];
    GhostConfigApLayout config_ap_layout;
    char creds_path[128];
    int evil_target_ch;
    int evil_actual_ch;
    char evil_status[160];
    FuriTimer* evil_vibro_timer;
    G5EvilFunnel evil_funnel;
    G5EvilFunnel evil_funnel_pending;
    bool evil_stat_dirty;
    bool evil_vibro_active;
    bool evil_has_vibro;
    uint32_t evil_last_vibro_tick;
    uint8_t evil_display_idx;
    char* evil_display[2];
    char (*evil_cred_q)[GHOST_EVIL_CRED_MAX];
    uint8_t evil_cred_q_head;
    uint8_t evil_cred_q_tail;
    uint8_t evil_cred_q_count;
    char* credentials;
} PortalPluginCtx;

static const G5PluginHost* s_portal_host = NULL;

static View* portal_add_canvas_view(
    PortalPluginCtx* app,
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

static void portal_free_canvas_view(PortalPluginCtx* app, uint32_t view_id, View** slot) {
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

static void ghost_format_channel(char* out, size_t sz, uint8_t idx) {
    uint8_t ch = (idx < GHOST_CHANNEL_COUNT) ? kChannelNums[idx] : 1u;
    snprintf(out, sz, "%u", (unsigned)ch);
}

static bool portal_parse_mac(const char* mac_str, uint8_t* out_bytes) {
    if(!mac_str || !out_bytes) return false;
    const char* p = mac_str;
    for(size_t i = 0; i < MAC_LENGH; i++) {
        char* end = NULL;
        unsigned long v = strtoul(p, &end, 16);
        if(end == p || v > 0xFFul) return false;
        out_bytes[i] = (uint8_t)v;
        if(i + 1 < MAC_LENGH) {
            if(*end != ':') return false;
            p = end + 1;
        }
    }
    return true;
}

static void portal_sync_to_handoff(const PortalPluginCtx* app) {
    if(!app || !app->host || !app->host->portal_handoff) return;
    G5PortalHandoff* ho = app->host->portal_handoff(app->host->app_ctx);
    if(!ho) return;
    memcpy(ho->custom_mac, app->byte_input_store, MAC_LENGH);
    uint8_t flags = (uint8_t)(ho->flags & G5_HANDOFF_MODE_MASK);
    flags |= (uint8_t)(app->mac_type & (int)G5_HANDOFF_MAC_TYPE_MASK);
    if(app->captivePortal == CUSTOM_PORTAL_IDX) flags |= G5_HANDOFF_PORTAL_CUSTOM;
    if(app->custom_portal_ready) flags |= G5_HANDOFF_PORTAL_READY;
    if(app->custom_portal_load_failed) flags |= G5_HANDOFF_PORTAL_FAILED;
    ho->flags = flags;
    uint8_t param = (uint8_t)(ho->param & (uint8_t)~G5_HANDOFF_REASON_MASK);
    param |= (uint8_t)(app->deauthReason & (int)G5_HANDOFF_REASON_MASK);
    ho->param = param;
}

static void portal_sync_from_handoff(PortalPluginCtx* app) {
    if(!app || !app->host || !app->host->portal_handoff) return;
    G5PortalHandoff* ho = app->host->portal_handoff(app->host->app_ctx);
    if(!ho) return;
    memcpy(app->byte_input_store, ho->custom_mac, MAC_LENGH);
    snprintf(
        app->customMac,
        sizeof(app->customMac),
        "%02X:%02X:%02X:%02X:%02X:%02X",
        app->byte_input_store[0],
        app->byte_input_store[1],
        app->byte_input_store[2],
        app->byte_input_store[3],
        app->byte_input_store[4],
        app->byte_input_store[5]);
    app->mac_type = (int)(ho->flags & G5_HANDOFF_MAC_TYPE_MASK);
    app->captivePortal = (ho->flags & G5_HANDOFF_PORTAL_CUSTOM) ? CUSTOM_PORTAL_IDX : 0;
    app->custom_portal_ready = (ho->flags & G5_HANDOFF_PORTAL_READY) != 0u;
    app->custom_portal_load_failed = (ho->flags & G5_HANDOFF_PORTAL_FAILED) != 0u;
    if(app->custom_portal_ready && app->custom_portal_basename[0] == '\0') {
        snprintf(
            app->custom_portal_basename,
            sizeof(app->custom_portal_basename),
            "Loaded (SD)");
    }
    int rsn = (int)(ho->param & G5_HANDOFF_REASON_MASK);
    app->deauthReason = (rsn >= 0 && rsn < 25) ? rsn : 2;
}

static size_t g5_format_evil_status(char* out, size_t cap, int target_ch, int actual_ch) {
    if(!out || cap == 0) return 0;
    int n;
    if(actual_ch < 1 || actual_ch > 13) {
        n = snprintf(out, cap, "Portal active (ch ?).\nWaiting for portal login.");
    } else if(target_ch > 0 && target_ch != actual_ch) {
        n = snprintf(
            out,
            cap,
            "Portal on 2.4G ch %d\n(target was ch %d).\nWaiting for portal login.",
            actual_ch,
            target_ch);
    } else {
        n = snprintf(
            out,
            cap,
            "Portal up on 2.4G ch %d.\nWaiting for portal login.\nCaptured logins show below.",
            actual_ch);
    }
    if(n < 0) {
        out[0] = '\0';
        return 0;
    }
    if((size_t)n >= cap) {
        out[cap - 1] = '\0';
        return cap - 1;
    }
    return (size_t)n;
}

static char* ghost_creds_ensure(PortalPluginCtx* app) {
    if(!app->credentials) app->credentials = calloc(1, GHOST_CREDS_MAX);
    return app->credentials;
}

static void ghost_creds_clear(PortalPluginCtx* app) {
    if(app->credentials) app->credentials[0] = '\0';
}

static char* ghost_evil_display_next(PortalPluginCtx* app) {
    uint8_t next = (uint8_t)(app->evil_display_idx ^ 1u);
    if(!app->evil_display[next]) {
        app->evil_display[next] = malloc(GHOST_EVIL_DISP_MAX);
        if(!app->evil_display[next]) return NULL;
    }
    app->evil_display_idx = next;
    return app->evil_display[next];
}

static void evil_vibro_timer_callback(void* context) {
    PortalPluginCtx* app = context;
    if(app && app->view_dispatcher) {
        view_dispatcher_send_custom_event(app->view_dispatcher, GHOST_EVT_EV_VIBRO_OFF);
    }
}

static void evil_vibro_stop(PortalPluginCtx* app) {
    if(!app) return;
    if(app->evil_vibro_timer) furi_timer_stop(app->evil_vibro_timer);
    if(app->evil_vibro_active) {
        furi_hal_vibro_on(false);
        app->evil_vibro_active = false;
    }
}

static void evil_vibro_free_timer(PortalPluginCtx* app) {
    if(app && app->evil_vibro_timer) {
        furi_timer_stop(app->evil_vibro_timer);
        furi_timer_free(app->evil_vibro_timer);
        app->evil_vibro_timer = NULL;
    }
}

static void evil_vibro_pulse(PortalPluginCtx* app) {
    if(!app) return;
    if(!app->evil_vibro_timer) {
        app->evil_vibro_timer =
            furi_timer_alloc(evil_vibro_timer_callback, FuriTimerTypeOnce, app);
    }
    if(!app->evil_vibro_timer) return;
    app->evil_vibro_active = true;
    furi_hal_vibro_on(true);
    furi_timer_start(app->evil_vibro_timer, furi_ms_to_ticks(G5_EVIL_VIBRO_MS));
}

static void evil_funnel_reset_session(PortalPluginCtx* app) {
    g5_evil_funnel_reset(&app->evil_funnel);
    app->evil_has_vibro = false;
    app->evil_last_vibro_tick = 0u;
    if(app->ap_lines_mutex &&
       furi_mutex_acquire(app->ap_lines_mutex, FuriWaitForever) == FuriStatusOk) {
        g5_evil_funnel_reset(&app->evil_funnel_pending);
        app->evil_stat_dirty = false;
        app->evil_cred_q_head = 0u;
        app->evil_cred_q_tail = 0u;
        app->evil_cred_q_count = 0u;
        furi_mutex_release(app->ap_lines_mutex);
    }
}

static bool portal_line_is(const char* line, const char* token) {
    const size_t n = strlen(token);
    if(strncmp(line, token, n) != 0) return false;
    const char c = line[n];
    return c == '\0' || c == '\r' || c == '\n' || c == ' ';
}

static void portal_copy_line_trimmed(char* dst, size_t cap, const char* src) {
    if(!dst || cap == 0) return;
    size_t i = 0;
    while(src && src[i] && src[i] != '\r' && src[i] != '\n' && i < cap - 1) {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

static G5PortalAckStatus portal_proto_tx_wait(
    PortalPluginCtx* app,
    const char* cmd,
    size_t len,
    G5PortalProtoWait wait_kind,
    uint32_t timeout_ms,
    char* err_out,
    size_t err_cap) {
    const G5PluginHost* h = app->host;
    if(err_out && err_cap > 0) err_out[0] = '\0';

    if(!h || !h->uart_send || (h->uart_port_busy && h->uart_port_busy(h->app_ctx))) {
        if(app->ap_lines_mutex &&
           furi_mutex_acquire(app->ap_lines_mutex, FuriWaitForever) == FuriStatusOk) {
            app->proto_wait = G5PortalProtoIdle;
            app->proto_ack = G5PortalAckTimeout;
            furi_mutex_release(app->ap_lines_mutex);
        } else {
            app->proto_wait = G5PortalProtoIdle;
            app->proto_ack = G5PortalAckTimeout;
        }
        return G5PortalAckTimeout;
    }

    if(app->ap_lines_mutex &&
       furi_mutex_acquire(app->ap_lines_mutex, FuriWaitForever) == FuriStatusOk) {
        app->proto_wait = wait_kind;
        app->proto_ack = G5PortalAckPending;
        app->proto_err[0] = '\0';
        furi_mutex_release(app->ap_lines_mutex);
    } else {
        app->proto_wait = wait_kind;
        app->proto_ack = G5PortalAckPending;
        app->proto_err[0] = '\0';
    }

    h->uart_send(h->app_ctx, cmd, len);

    const uint32_t start_tick = furi_get_tick();
    const uint32_t timeout_ticks = furi_ms_to_ticks(timeout_ms);
    G5PortalAckStatus ack = G5PortalAckPending;

    for(;;) {
        if(app->ap_lines_mutex &&
           furi_mutex_acquire(app->ap_lines_mutex, FuriWaitForever) == FuriStatusOk) {
            ack = app->proto_ack;
            if(ack != G5PortalAckPending) {
                if(err_out && err_cap > 0) {
                    snprintf(err_out, err_cap, "%s", app->proto_err);
                }
                app->proto_wait = G5PortalProtoIdle;
            }
            furi_mutex_release(app->ap_lines_mutex);
        } else {
            ack = app->proto_ack;
            if(ack != G5PortalAckPending) {
                app->proto_wait = G5PortalProtoIdle;
            }
        }
        if(ack != G5PortalAckPending) return ack;
        if((uint32_t)(furi_get_tick() - start_tick) >= timeout_ticks) break;
        furi_delay_ms(10);
    }

    if(app->ap_lines_mutex &&
       furi_mutex_acquire(app->ap_lines_mutex, FuriWaitForever) == FuriStatusOk) {
        ack = app->proto_ack;
        if(ack == G5PortalAckPending) {
            ack = G5PortalAckTimeout;
            app->proto_ack = G5PortalAckTimeout;
        } else if(err_out && err_cap > 0) {
            snprintf(err_out, err_cap, "%s", app->proto_err);
        }
        app->proto_wait = G5PortalProtoIdle;
        furi_mutex_release(app->ap_lines_mutex);
    } else {
        ack = G5PortalAckTimeout;
        app->proto_wait = G5PortalProtoIdle;
    }
    return ack;
}

static bool portal_str_has_ctrl(const char* s) {
    if(!s) return false;
    for(size_t i = 0; s[i] != '\0'; i++) {
        const unsigned char c = (unsigned char)s[i];
        if(c < 0x20u || c == 0x7Fu) return true;
    }
    return false;
}

static bool portal_sync_stop_barrier_ex(
    PortalPluginCtx* app,
    uint32_t timeout_ms,
    G5PortalAckStatus* ack_out,
    char* err_out,
    size_t err_cap) {
    char local_err[32];
    char* eb = (err_out && err_cap > 0) ? err_out : local_err;
    size_t ec = (err_out && err_cap > 0) ? err_cap : sizeof(local_err);
    const G5PortalAckStatus ack =
        portal_proto_tx_wait(app, "STOP\n", 5, G5PortalProtoWaitStop, timeout_ms, eb, ec);
    if(ack_out) *ack_out = ack;
    const bool ok = (ack == G5PortalAckOk);
    if(app->ap_lines_mutex &&
       furi_mutex_acquire(app->ap_lines_mutex, FuriWaitForever) == FuriStatusOk) {
        app->proto_stop_dirty = !ok;
        if(ok) app->evil_ap_running = false;
        furi_mutex_release(app->ap_lines_mutex);
    } else {
        app->proto_stop_dirty = !ok;
        if(ok) app->evil_ap_running = false;
    }
    return ok;
}

static bool portal_sync_stop_barrier(PortalPluginCtx* app, uint32_t timeout_ms) {
    return portal_sync_stop_barrier_ex(app, timeout_ms, NULL, NULL, 0);
}

static void portal_format_proto_err(
    char* out,
    size_t cap,
    const char* step,
    G5PortalAckStatus ack,
    const char* err) {
    if(!out || cap == 0) return;
    if(ack == G5PortalAckTimeout) {
        snprintf(out, cap, "Module no reply\n(%s timeout).", step);
        return;
    }
    if(err && strcmp(err, "AUTH") == 0) {
        snprintf(out, cap, "Unofficial module\nScan only");
    } else if(err && strcmp(err, "APSTART:busy") == 0) {
        snprintf(out, cap, "Module busy.\nWait and retry.");
    } else if(err && strcmp(err, "APSTART:timeout") == 0) {
        snprintf(out, cap, "SoftAP start failed\n(BW16 timeout).");
    } else if(err && strcmp(err, "APSTART:socket") == 0) {
        snprintf(out, cap, "Portal server bind\nfailed on module.");
    } else if(err && strcmp(err, "APSTART:mem") == 0) {
        snprintf(out, cap, "Module low memory.\nStop & retry.");
    } else if(err && strcmp(err, "APSTART:mac") == 0) {
        snprintf(out, cap, "AP MAC change\nfailed on module.");
    } else if(err && strncmp(err, "APMAC:", 6) == 0) {
        snprintf(out, cap, "Invalid AP MAC.\nUse unicast MAC.");
    } else if(err && strncmp(err, "PASSWORD:", 9) == 0) {
        snprintf(out, cap, "WPA password must be\n8-63 characters.");
    } else if(err && err[0]) {
        snprintf(out, cap, "%s failed:\n%s", step, err);
    } else {
        snprintf(out, cap, "%s failed.", step);
    }
}

static bool portal_run_ap_start_fsm(
    PortalPluginCtx* app,
    const char* ssid,
    bool use_wpa,
    const char* password,
    int mac_mode,
    const char* custom_mac,
    int actual_ch,
    int portal_idx,
    char* fail_msg,
    size_t fail_cap) {
    if(fail_msg && fail_cap > 0) fail_msg[0] = '\0';
    const size_t slen = ssid ? strlen(ssid) : 0u;
    if(slen == 0u || slen > 32u || portal_str_has_ctrl(ssid)) {
        if(fail_msg && fail_cap > 0) {
            snprintf(
                fail_msg,
                fail_cap,
                slen == 0u ? "AP SSID cannot be\nempty." : "Invalid AP SSID\n(1-32 printable).");
        }
        return false;
    }
    if(use_wpa) {
        const size_t plen = password ? strlen(password) : 0u;
        if(plen < 8u || plen > 63u || portal_str_has_ctrl(password)) {
            if(fail_msg && fail_cap > 0) {
                snprintf(fail_msg, fail_cap, "WPA password must be\n8-63 characters.");
            }
            return false;
        }
    }
    if(mac_mode != 0) {
        const size_t mlen = custom_mac ? strlen(custom_mac) : 0u;
        if(mlen != 17u || portal_str_has_ctrl(custom_mac)) {
            if(fail_msg && fail_cap > 0) {
                snprintf(fail_msg, fail_cap, "Invalid AP MAC.\nUse unicast MAC.");
            }
            return false;
        }
    }

    char cmd[80];
    char err[32];
    G5PortalAckStatus ack;

    /* Unconditional STOP barrier before APSTART: returns <10ms when BW16 is IDLE
     * (preserving uploaded custom portal HTML in shared pool) and guarantees clean
     * teardown if BW16 stayed s_active across plugin reload or Flipper reboot. */
    if(!portal_sync_stop_barrier_ex(app, PORTAL_STOP_TIMEOUT_MS, &ack, err, sizeof(err))) {
        portal_format_proto_err(fail_msg, fail_cap, "STOP", ack, err);
        return false;
    }

    int cmd_n;
    if(use_wpa) {
        cmd_n = snprintf(cmd, sizeof(cmd), "PASSWORD %s\n", password);
    } else {
        cmd_n = snprintf(cmd, sizeof(cmd), "PASSWORD \n");
    }
    if(cmd_n <= 0 || (size_t)cmd_n >= sizeof(cmd)) {
        portal_format_proto_err(fail_msg, fail_cap, "PASSWORD", G5PortalAckErr, "PASSWORD:args");
        return false;
    }
    ack = portal_proto_tx_wait(
        app, cmd, (size_t)cmd_n, G5PortalProtoWaitPassword, PORTAL_ACK_TIMEOUT_MS, err, sizeof(err));
    if(ack != G5PortalAckOk) {
        portal_format_proto_err(fail_msg, fail_cap, "PASSWORD", ack, err);
        return false;
    }

    if(mac_mode == 0) {
        ack = portal_proto_tx_wait(
            app,
            "APMAC DEFAULT\n",
            14,
            G5PortalProtoWaitApmac,
            PORTAL_ACK_TIMEOUT_MS,
            err,
            sizeof(err));
        /* Backward-compat with v3.0.0 BW16 fw: APMAC DEFAULT returns ERR:APMAC:mac
         * (or ERR:UNKNOWN on older fw) without mutating the factory MAC; treat that
         * reply as accepted while still failing on ERR:AUTH or module timeout. */
        const bool compat_ok =
            (ack == G5PortalAckOk) ||
            (ack == G5PortalAckErr &&
             (strncmp(err, "APMAC:", 6) == 0 || strcmp(err, "UNKNOWN") == 0));
        if(!compat_ok) {
            portal_format_proto_err(fail_msg, fail_cap, "APMAC", ack, err);
            return false;
        }
    } else {
        cmd_n = snprintf(cmd, sizeof(cmd), "APMAC %s\n", custom_mac);
        if(cmd_n <= 0 || (size_t)cmd_n >= sizeof(cmd)) {
            portal_format_proto_err(fail_msg, fail_cap, "APMAC", G5PortalAckErr, "APMAC:mac");
            return false;
        }
        ack = portal_proto_tx_wait(
            app, cmd, (size_t)cmd_n, G5PortalProtoWaitApmac, PORTAL_ACK_TIMEOUT_MS, err, sizeof(err));
        if(ack != G5PortalAckOk) {
            portal_format_proto_err(fail_msg, fail_cap, "APMAC", ack, err);
            return false;
        }
    }

    cmd_n = snprintf(cmd, sizeof(cmd), "CHANNEL %d\n", actual_ch);
    if(cmd_n <= 0 || (size_t)cmd_n >= sizeof(cmd)) {
        portal_format_proto_err(fail_msg, fail_cap, "CHANNEL", G5PortalAckErr, "CHANNEL:args");
        return false;
    }
    ack = portal_proto_tx_wait(
        app, cmd, (size_t)cmd_n, G5PortalProtoWaitChannel, PORTAL_ACK_TIMEOUT_MS, err, sizeof(err));
    if(ack != G5PortalAckOk) {
        portal_format_proto_err(fail_msg, fail_cap, "CHANNEL", ack, err);
        return false;
    }

    cmd_n = snprintf(cmd, sizeof(cmd), "PORTAL %d\n", portal_idx);
    if(cmd_n <= 0 || (size_t)cmd_n >= sizeof(cmd)) {
        portal_format_proto_err(fail_msg, fail_cap, "PORTAL", G5PortalAckErr, "PORTAL:args");
        return false;
    }
    ack = portal_proto_tx_wait(
        app, cmd, (size_t)cmd_n, G5PortalProtoWaitPortal, PORTAL_ACK_TIMEOUT_MS, err, sizeof(err));
    if(ack != G5PortalAckOk) {
        portal_format_proto_err(fail_msg, fail_cap, "PORTAL", ack, err);
        return false;
    }

    cmd_n = snprintf(cmd, sizeof(cmd), "APSTART %s\n", ssid);
    if(cmd_n <= 0 || (size_t)cmd_n >= sizeof(cmd)) {
        portal_format_proto_err(fail_msg, fail_cap, "APSTART", G5PortalAckErr, "APSTART:ssid");
        return false;
    }
    ack = portal_proto_tx_wait(
        app,
        cmd,
        (size_t)cmd_n,
        G5PortalProtoWaitApstart,
        PORTAL_APSTART_TIMEOUT_MS,
        err,
        sizeof(err));
    if(ack == G5PortalAckOk) return true;

    if(ack == G5PortalAckTimeout) {
        /* Tear down any late-starting SoftAP on BW16 so no orphan AP lingers. */
        portal_sync_stop_barrier(app, 1000u);
    }
    portal_format_proto_err(fail_msg, fail_cap, "APSTART", ack, err);
    return false;
}

static G5PortalAckStatus ghost_phtml_send_wait(
    PortalPluginCtx* app,
    const char* line,
    size_t len,
    uint32_t timeout_ms,
    char* err_out,
    size_t err_cap) {
    return portal_proto_tx_wait(
        app, line, len, G5PortalProtoWaitPhtml, timeout_ms, err_out, err_cap);
}

static bool portal_upload_phtml_bytes(
    PortalPluginCtx* app,
    const uint8_t* htmlbuf,
    size_t htmllen) {
    if(!htmlbuf || htmllen == 0u || htmllen > CUSTOM_PORTAL_MAX) return false;

    bool ok = portal_sync_stop_barrier(app, PORTAL_STOP_TIMEOUT_MS);
    char err[32] = "";
    if(ok) {
        G5PortalAckStatus begin_ack = ghost_phtml_send_wait(
            app, "PHTMLBEGIN\n", 11, PORTAL_PHTML_BEGIN_MS, err, sizeof(err));
        if(begin_ack == G5PortalAckErr && strcmp(err, "PHTML:state") == 0) {
            if(portal_sync_stop_barrier(app, PORTAL_STOP_TIMEOUT_MS)) {
                begin_ack = ghost_phtml_send_wait(
                    app, "PHTMLBEGIN\n", 11, PORTAL_PHTML_BEGIN_MS, err, sizeof(err));
            }
        }
        ok = (begin_ack == G5PortalAckOk);
        if(!ok) {
            FURI_LOG_W(TAG, "PHTMLBEGIN failed ack=%d err=%s", begin_ack, err);
        }
    } else {
        FURI_LOG_W(TAG, "Custom portal aborted: STOP barrier timed out");
    }

    static const char hexd[] = "0123456789abcdef";
    const size_t CHUNK = 40;
    char line[10 + 40 * 2 + 2];
    for(size_t off = 0; ok && off < htmllen; off += CHUNK) {
        size_t n = (htmllen - off < CHUNK) ? (htmllen - off) : CHUNK;
        memcpy(line, "PHTMLDATA ", 10);
        for(size_t i = 0; i < n; i++) {
            line[10 + i * 2] = hexd[htmlbuf[off + i] >> 4];
            line[10 + i * 2 + 1] = hexd[htmlbuf[off + i] & 0x0F];
        }
        line[10 + n * 2] = '\n';
        line[10 + n * 2 + 1] = '\0';
        const G5PortalAckStatus data_ack = ghost_phtml_send_wait(
            app, line, 10 + n * 2 + 1, PORTAL_PHTML_CHUNK_MS, err, sizeof(err));
        if(data_ack != G5PortalAckOk) {
            FURI_LOG_W(TAG, "PHTMLDATA failed off=%u ack=%d err=%s", (unsigned)off, data_ack, err);
            ok = false;
        }
    }
    return ok;
}

static void ghost_portal_mark_failed(PortalPluginCtx* app) {
    app->custom_portal_ready = false;
    app->custom_portal_load_failed = true;
    app->custom_portal_basename[0] = '\0';
    portal_sync_to_handoff(app);
}

static GhostPortalLoadResult ghost_load_custom_portal(PortalPluginCtx* app) {
    const G5PluginHost* h = app->host;
    Storage* storage = furi_record_open(RECORD_STORAGE);
    storage_simply_mkdir(storage, G5_PLUGIN_DATA_DIR "/portals");

    DialogsApp* dialogs = furi_record_open(RECORD_DIALOGS);
    FuriString* path = furi_string_alloc_set(G5_PLUGIN_DATA_DIR "/portals");
    DialogsFileBrowserOptions opts;
    dialog_file_browser_set_basic_options(&opts, ".html", NULL);
    opts.base_path = G5_PLUGIN_DATA_DIR "/portals";
    bool picked = dialog_file_browser_show(dialogs, path, path, &opts);
    furi_record_close(RECORD_DIALOGS);
    if(!picked) {
        furi_string_free(path);
        furi_record_close(RECORD_STORAGE);
        return GhostPortalLoadCancelled;
    }

    char selected_basename[CUSTOM_PORTAL_BASENAME_MAX];
    h->copy_basename(
        selected_basename, sizeof(selected_basename), furi_string_get_cstr(path));

    uint8_t* htmlbuf = malloc(CUSTOM_PORTAL_MAX);
    size_t htmllen = 0;
    File* file = htmlbuf ? storage_file_alloc(storage) : NULL;
    const bool opened =
        (file != NULL) &&
        storage_file_open(file, furi_string_get_cstr(path), FSAM_READ, FSOM_OPEN_EXISTING);
    bool read_ok = false;
    if(opened) {
        const uint64_t file_size = storage_file_size(file);
        if(file_size > 0 && file_size <= CUSTOM_PORTAL_MAX) {
            htmllen = storage_file_read(file, htmlbuf, (size_t)file_size);
            read_ok = htmllen == (size_t)file_size;
        }
        storage_file_close(file);
    }
    if(file) storage_file_free(file);
    furi_string_free(path);
    furi_record_close(RECORD_STORAGE);
    if(!read_ok) {
        free(htmlbuf);
        ghost_portal_mark_failed(app);
        h->notify_saved(h->app_ctx, false);
        return GhostPortalLoadFailed;
    }

    view_dispatcher_switch_to_view(
        app->view_dispatcher, h->shared_view_ids[G5_SHARED_VIEW_LOADING]);

    const bool ok = portal_upload_phtml_bytes(app, htmlbuf, htmllen);
    free(htmlbuf);

    if(ok) {
        app->captivePortal = CUSTOM_PORTAL_IDX;
        app->custom_portal_ready = true;
        app->custom_portal_load_failed = false;
        snprintf(
            app->custom_portal_basename,
            sizeof(app->custom_portal_basename),
            "%s",
            selected_basename);
        portal_sync_to_handoff(app);
    } else {
        ghost_portal_mark_failed(app);
    }
    h->notify_saved(h->app_ctx, ok);
    return ok ? GhostPortalLoadReady : GhostPortalLoadFailed;
}

static void custom_portal_file_scene_on_enter(void* context) {
    PortalPluginCtx* app = context;
    const GhostPortalLoadResult result = ghost_load_custom_portal(app);
    FURI_LOG_I(TAG, "Custom portal file result=%d ready=%d", result, app->custom_portal_ready);
    app->host->prev_scene(app->host->app_ctx);
}

static bool custom_portal_file_scene_on_event(void* context, SceneManagerEvent event) {
    UNUSED(context);
    UNUSED(event);
    return false;
}

static void custom_portal_file_scene_on_exit(void* context) {
    UNUSED(context);
}

static void ghost_save_cred(PortalPluginCtx* app, const char* cred) {
    const G5PluginHost* h = app->host;
    Storage* storage = furi_record_open(RECORD_STORAGE);
    h->ensure_data_dir(storage);
    if(app->creds_path[0] == '\0') {
        DateTime dt;
        furi_hal_rtc_get_datetime(&dt);
        snprintf(
            app->creds_path,
            sizeof(app->creds_path),
            G5_PLUGIN_DATA_DIR "/creds/creds_%04d%02d%02d_%02d%02d%02d.txt",
            dt.year,
            dt.month,
            dt.day,
            dt.hour,
            dt.minute,
            dt.second);
    }
    File* file = storage_file_alloc(storage);
    bool ok = false;
    if(storage_file_open(file, app->creds_path, FSAM_WRITE, FSOM_OPEN_APPEND)) {
        storage_file_write(file, cred, strlen(cred));
        storage_file_write(file, "\n", 1);
        ok = true;
    } else {
        FURI_LOG_E(TAG, "5Ghost: cred save failed: %s", storage_file_get_error_desc(file));
    }
    storage_file_close(file);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
    h->notify_saved(h->app_ctx, ok);
}

static void generate_mac_address(unsigned char mac[6]) {
    furi_hal_random_fill_buf(mac, 6);
    mac[0] &= 0xFE;
    mac[0] |= 0x02;
}

static void portal_type_change_call_back(VariableItem* item) {
    int index = variable_item_get_current_value_index(item);
    PortalPluginCtx* app = variable_item_get_context(item);
    variable_item_set_current_value_text(item, captive_portals[index]);
    app->captivePortal = index;
    portal_sync_to_handoff(app);
    if(app->host->get_menu_index(app->host->app_ctx) == G5_MENU_IDX_CREATE_AP) {
        view_dispatcher_send_custom_event(app->view_dispatcher, GHOST_EVT_CONFIG_AP_REBUILD);
    }
}

static void deauth_reason_change_call_back(VariableItem* item) {
    int index = variable_item_get_current_value_index(item);
    PortalPluginCtx* app = variable_item_get_context(item);
    variable_item_set_current_value_text(item, deauth_reasons[index]);
    app->deauthReason = index;
    portal_sync_to_handoff(app);
}

static void mac_type_change_call_back(VariableItem* item) {
    int index = variable_item_get_current_value_index(item);
    PortalPluginCtx* app = variable_item_get_context(item);
    const G5PluginHost* h = app->host;
    variable_item_set_current_value_text(item, mac_type[index]);
    app->mac_type = index;
    if(app->mac_type == 0) {
        snprintf(app->customMac, sizeof(app->customMac), "00:E0:4C:01:02:03");
        portal_parse_mac(app->customMac, app->byte_input_store);
    } else if(app->mac_type == 3) {
        G5PluginApInfo ap_info;
        int sel = h->audit_wifi_get_selected(h->app_ctx);
        if(h->audit_wifi_get_ap(h->app_ctx, sel, &ap_info) && ap_info.bssid && ap_info.bssid[0]) {
            snprintf(app->customMac, sizeof(app->customMac), "%s", ap_info.bssid);
            portal_parse_mac(app->customMac, app->byte_input_store);
        }
    } else if(app->mac_type == 1) {
        unsigned char random_mac[6];
        generate_mac_address(random_mac);
        snprintf(
            app->customMac,
            sizeof(app->customMac),
            "%02X:%02X:%02X:%02X:%02X:%02X",
            random_mac[0],
            random_mac[1],
            random_mac[2],
            random_mac[3],
            random_mac[4],
            random_mac[5]);
        portal_parse_mac(app->customMac, app->byte_input_store);
    }
    portal_sync_to_handoff(app);

    int menu_idx = h->get_menu_index(h->app_ctx);
    if(menu_idx == G5_MENU_IDX_LIST_WIFIS) {
        view_dispatcher_send_custom_event(app->view_dispatcher, GHOST_EVT_CONFIG_ATTACK_REBUILD);
    } else if(menu_idx == G5_MENU_IDX_CREATE_AP) {
        view_dispatcher_send_custom_event(app->view_dispatcher, GHOST_EVT_CONFIG_AP_REBUILD);
    }
}

static void config_attack_change_call_back(void* context, uint32_t index) {
    PortalPluginCtx* app = context;
    if(index == 2) {
        view_dispatcher_send_custom_event(app->view_dispatcher, GHOST_EVT_LOAD_PORTAL);
    } else if(index == 4) {
        app->host->portal_next_scene(app->host->app_ctx, G5_PORTAL_SCENE_CUSTOM_MAC);
    }
}

static void config_attack_scene_on_enter(void* context) {
    PortalPluginCtx* app = context;
    const G5PluginHost* h = app->host;
    portal_sync_from_handoff(app);
    h->set_menu_index(h->app_ctx, G5_MENU_IDX_LIST_WIFIS);

    VariableItem* item;
    variable_item_list_reset(app->variableList);
    item = variable_item_list_add(
        app->variableList, "Deauth Reason", 25, deauth_reason_change_call_back, app);
    variable_item_set_current_value_index(item, app->deauthReason);
    variable_item_set_current_value_text(item, deauth_reasons[app->deauthReason]);

    item = variable_item_list_add(
        app->variableList, "Portal Type", CAPTIVE_PORTAL_SIZE, portal_type_change_call_back, app);
    variable_item_set_current_value_index(item, app->captivePortal);
    variable_item_set_current_value_text(item, captive_portals[app->captivePortal]);

    variable_item_list_add(app->variableList, "Load Custom Portal", 0, NULL, app);

    item =
        variable_item_list_add(app->variableList, "Mac Type", 4, mac_type_change_call_back, app);
    variable_item_set_current_value_index(item, app->mac_type);
    variable_item_set_current_value_text(item, mac_type[app->mac_type]);
    view_dispatcher_switch_to_view(
        app->view_dispatcher, h->shared_view_ids[G5_SHARED_VIEW_VARLIST]);

    if(app->mac_type == 2) {
        variable_item_list_add(app->variableList, app->customMac, 0, NULL, NULL);
    }
    variable_item_list_set_enter_callback(app->variableList, config_attack_change_call_back, app);
}

static bool config_attack_scene_on_event(void* context, SceneManagerEvent event) {
    PortalPluginCtx* app = context;
    if(event.type == SceneManagerEventTypeCustom && event.event == GHOST_EVT_LOAD_PORTAL) {
        app->host->portal_next_scene(app->host->app_ctx, G5_PORTAL_SCENE_PORTAL_FILE);
        return true;
    }
    if(event.type == SceneManagerEventTypeCustom &&
       event.event == GHOST_EVT_CONFIG_ATTACK_REBUILD) {
        config_attack_scene_on_enter(app);
        return true;
    }
    return false;
}

static void config_attack_scene_on_exit(void* context) {
    PortalPluginCtx* app = context;
    if(app->host && app->host->varlist_noop_enter_cb) {
        variable_item_list_set_enter_callback(
            app->variableList, app->host->varlist_noop_enter_cb, NULL);
    }
    variable_item_list_reset(app->variableList);
}

static void security_change_callback(VariableItem* item) {
    PortalPluginCtx* app = variable_item_get_context(item);
    uint8_t index = variable_item_get_current_value_index(item);
    variable_item_set_current_value_text(item, securityType[index]);
    app->securityAP = index;
    view_dispatcher_send_custom_event(app->view_dispatcher, GHOST_EVT_CONFIG_AP_REBUILD);
}

static void channel_change_callback(VariableItem* item) {
    PortalPluginCtx* app = variable_item_get_context(item);
    uint8_t index = variable_item_get_current_value_index(item);
    if(index >= GHOST_CHANNEL_COUNT) index = 0;
    char ch_buf[8];
    ghost_format_channel(ch_buf, sizeof(ch_buf), index);
    variable_item_set_current_value_text(item, ch_buf);
    app->channelAP = index;
}

static void config_ap_start(PortalPluginCtx* app) {
    const G5PluginHost* h = app->host;
    int actual_ch =
        (app->channelAP < GHOST_CHANNEL_COUNT) ? (int)kChannelNums[app->channelAP] : 0;
    if(actual_ch < 1 || actual_ch > 13 || !h->audit_ch_is_tx_allowed(h->app_ctx, actual_ch)) {
        h->audit_show_ch_block(h->app_ctx, actual_ch);
        return;
    }
    app->evil_target_ch = 0;
    app->evil_actual_ch = actual_ch;
    evil_funnel_reset_session(app);
    app->creds_path[0] = '\0';
    app->evil_clone_failed = false;

    view_dispatcher_switch_to_view(
        app->view_dispatcher, h->shared_view_ids[G5_SHARED_VIEW_LOADING]);

    char fail_msg[96];
    if(portal_run_ap_start_fsm(
           app,
           app->ssidAP,
           app->securityAP == 1,
           app->passwordAP,
           app->mac_type,
           app->customMac,
           actual_ch,
           app->captivePortal,
           fail_msg,
           sizeof(fail_msg))) {
        h->portal_next_scene(h->app_ctx, G5_PORTAL_SCENE_EVIL_CREDS);
    } else {
        view_dispatcher_switch_to_view(
            app->view_dispatcher, h->shared_view_ids[G5_SHARED_VIEW_VARLIST]);
        h->show_error_popup(h->app_ctx, "ERROR", fail_msg);
    }
}

static void config_ap_text_input_done(void* context) {
    PortalPluginCtx* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, GHOST_EVT_CONFIG_AP_REBUILD);
}

static void config_ap_change_call_back(void* context, uint32_t index) {
    PortalPluginCtx* app = context;
    const G5PluginHost* h = app->host;
    if(index == app->config_ap_layout.ap_name) {
        text_input_reset(app->text_input);
        text_input_set_header_text(app->text_input, "Acces Point Name");
        text_input_set_result_callback(
            app->text_input,
            config_ap_text_input_done,
            app,
            app->ssidAP,
            app->ssidAPLength,
            true);
        view_dispatcher_switch_to_view(
            app->view_dispatcher, h->shared_view_ids[G5_SHARED_VIEW_TEXT_INPUT]);
    } else if(index == app->config_ap_layout.password) {
        text_input_reset(app->text_input);
        text_input_set_header_text(app->text_input, "Acces Point Password");
        text_input_set_result_callback(
            app->text_input,
            config_ap_text_input_done,
            app,
            app->passwordAP,
            (size_t)app->passwordAPLength,
            true);
        view_dispatcher_switch_to_view(
            app->view_dispatcher, h->shared_view_ids[G5_SHARED_VIEW_TEXT_INPUT]);
    } else if(index == app->config_ap_layout.portal_file) {
        view_dispatcher_send_custom_event(app->view_dispatcher, GHOST_EVT_LOAD_PORTAL);
    } else if(index == app->config_ap_layout.custom_mac) {
        h->portal_next_scene(h->app_ctx, G5_PORTAL_SCENE_CUSTOM_MAC);
    } else if(index == app->config_ap_layout.start) {
        if(app->captivePortal == CUSTOM_PORTAL_IDX && !app->custom_portal_ready) {
            h->show_error_popup(
                h->app_ctx,
                "ERROR",
                app->custom_portal_load_failed ?
                    "Portal upload failed.\nSelect Portal File again." :
                    "Custom portal not ready.\nSelect Portal File first.");
            return;
        }
        view_dispatcher_send_custom_event(app->view_dispatcher, GHOST_EVT_CONFIG_AP_START);
    }
}

static void config_ap_scene_on_enter(void* context) {
    PortalPluginCtx* app = context;
    const G5PluginHost* h = app->host;
    VariableItem* item;
    portal_sync_from_handoff(app);
    if(app->mac_type > 2) {
        app->mac_type = 0;
        snprintf(app->customMac, sizeof(app->customMac), "00:E0:4C:01:02:03");
        portal_parse_mac(app->customMac, app->byte_input_store);
        portal_sync_to_handoff(app);
    }
    h->set_menu_index(h->app_ctx, G5_MENU_IDX_CREATE_AP);
    ghost_creds_clear(app);
    app->creds_path[0] = '\0';
    variable_item_list_reset(app->variableList);
    app->config_ap_layout = ghost_config_ap_layout(
        app->securityAP == 1,
        app->mac_type == 2,
        app->captivePortal == CUSTOM_PORTAL_IDX);
    uint32_t row = 0;

    furi_check(row++ == app->config_ap_layout.ap_name);
    item = variable_item_list_add(app->variableList, "AP NAME", 1, NULL, NULL);
    variable_item_set_current_value_text(item, app->ssidAP);
    variable_item_set_current_value_index(item, 0);

    furi_check(row++ == app->config_ap_layout.security);
    item = variable_item_list_add(app->variableList, "SECURITY", 2, security_change_callback, app);
    variable_item_set_current_value_text(item, securityType[app->securityAP]);
    variable_item_set_current_value_index(item, app->securityAP);

    if(app->securityAP != 0) {
        furi_check(row++ == app->config_ap_layout.password);
        item = variable_item_list_add(app->variableList, "Password", 1, NULL, NULL);
        variable_item_set_current_value_text(item, app->passwordAP);
        variable_item_set_current_value_index(item, 0);
    }

    furi_check(row++ == app->config_ap_layout.channel);
    item = variable_item_list_add(
        app->variableList, "Channel", GHOST_CHANNEL_COUNT, channel_change_callback, app);
    char ch_buf[8];
    ghost_format_channel(ch_buf, sizeof(ch_buf), app->channelAP);
    variable_item_set_current_value_text(item, ch_buf);
    variable_item_set_current_value_index(item, app->channelAP);

    furi_check(row++ == app->config_ap_layout.portal_type);
    item = variable_item_list_add(
        app->variableList, "Portal Type", CAPTIVE_PORTAL_SIZE, portal_type_change_call_back, app);
    variable_item_set_current_value_index(item, app->captivePortal);
    variable_item_set_current_value_text(item, captive_portals[app->captivePortal]);

    if(app->captivePortal == CUSTOM_PORTAL_IDX) {
        furi_check(row++ == app->config_ap_layout.portal_file);
        item = variable_item_list_add(app->variableList, "Portal File", 1, NULL, app);
        variable_item_set_current_value_index(item, 0);
        variable_item_set_current_value_text(
            item,
            app->custom_portal_ready ?
                app->custom_portal_basename :
                (app->custom_portal_load_failed ? "Upload failed" : "Select..."));
    }

    furi_check(row++ == app->config_ap_layout.mac_type);
    item =
        variable_item_list_add(app->variableList, "Mac Type", 3, mac_type_change_call_back, app);
    variable_item_set_current_value_index(item, app->mac_type);
    variable_item_set_current_value_text(item, mac_type[app->mac_type]);

    if(app->mac_type == 2) {
        furi_check(row++ == app->config_ap_layout.custom_mac);
        variable_item_list_add(app->variableList, app->customMac, 0, NULL, NULL);
    }

    furi_check(row++ == app->config_ap_layout.start);
    variable_item_list_add(app->variableList, "Start", 1, NULL, app);
    variable_item_list_set_enter_callback(app->variableList, config_ap_change_call_back, app);
    furi_check(row == app->config_ap_layout.count);

    view_dispatcher_switch_to_view(
        app->view_dispatcher, h->shared_view_ids[G5_SHARED_VIEW_VARLIST]);
}

static bool config_ap_scene_on_event(void* context, SceneManagerEvent event) {
    PortalPluginCtx* app = context;
    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == GHOST_EVT_LOAD_PORTAL) {
            app->host->portal_next_scene(app->host->app_ctx, G5_PORTAL_SCENE_PORTAL_FILE);
            return true;
        }
        if(event.event == GHOST_EVT_CONFIG_AP_REBUILD) {
            config_ap_scene_on_enter(app);
            return true;
        }
        if(event.event == GHOST_EVT_CONFIG_AP_START) {
            config_ap_start(app);
            return true;
        }
        return true;
    }
    return false;
}

static void config_ap_scene_on_exit(void* context) {
    PortalPluginCtx* app = context;
    if(app->host && app->host->varlist_noop_enter_cb) {
        variable_item_list_set_enter_callback(
            app->variableList, app->host->varlist_noop_enter_cb, NULL);
    }
    variable_item_list_reset(app->variableList);
    text_input_reset(app->text_input);
}

static void portal_free_textbox(PortalPluginCtx* app) {
    if(!app || !app->text_box) return;
    const G5PluginHost* h = app->host;
    text_box_reset(app->text_box);
    if(h && h->view_dispatcher) {
        if(!h->is_tearing_down || !h->is_tearing_down(h->app_ctx)) {
            view_dispatcher_switch_to_view(
                h->view_dispatcher, h->shared_view_ids[G5_SHARED_VIEW_HOME]);
        }
        view_dispatcher_remove_view(h->view_dispatcher, h->evil_creds_view_id);
    }
    text_box_free(app->text_box);
    app->text_box = NULL;
}

static void evil_creds_refresh_view(PortalPluginCtx* app) {
    if(!app || !app->text_box) return;
    if(app->evil_status[0] == '\0') {
        g5_format_evil_status(
            app->evil_status, sizeof(app->evil_status), app->evil_target_ch, app->evil_actual_ch);
    }
    char* disp = ghost_evil_display_next(app);
    if(!disp) {
        text_box_set_text(app->text_box, app->evil_status);
        return;
    }
    if(app->ap_lines_mutex &&
       furi_mutex_acquire(app->ap_lines_mutex, FuriWaitForever) == FuriStatusOk) {
        g5_evil_format_dashboard(
            disp, GHOST_EVIL_DISP_MAX, &app->evil_funnel, app->evil_status, app->credentials);
        furi_mutex_release(app->ap_lines_mutex);
    } else {
        g5_evil_format_dashboard(
            disp, GHOST_EVIL_DISP_MAX, &app->evil_funnel, app->evil_status, app->credentials);
    }
    text_box_set_text(app->text_box, disp);
}

static void portal_launch_wifi_evil_clone(PortalPluginCtx* app) {
    const G5PluginHost* h = app->host;
    portal_sync_from_handoff(app);
    app->evil_clone_failed = false;
    app->evil_clone_err[0] = '\0';

    G5PluginApInfo tgt;
    int sel = h->audit_wifi_get_selected(h->app_ctx);
    if(!h->audit_wifi_get_ap(h->app_ctx, sel, &tgt) || !tgt.ssid || !tgt.ssid[0]) {
        app->evil_clone_failed = true;
        snprintf(app->evil_clone_err, sizeof(app->evil_clone_err), "Target AP SSID missing.");
        return;
    }

    int clone_ch = tgt.channel;
    if(clone_ch < 1 || clone_ch > 13 || !h->audit_ch_is_tx_allowed(h->app_ctx, clone_ch)) {
        clone_ch = 6;
    }
    app->evil_target_ch = tgt.channel;
    app->evil_actual_ch = clone_ch;

    evil_funnel_reset_session(app);
    ghost_creds_clear(app);
    app->creds_path[0] = '\0';

    view_dispatcher_switch_to_view(
        app->view_dispatcher, h->shared_view_ids[G5_SHARED_VIEW_LOADING]);

    if(!portal_run_ap_start_fsm(
           app,
           tgt.ssid,
           false,
           "",
           app->mac_type,
           app->customMac,
           clone_ch,
           app->captivePortal,
           app->evil_clone_err,
           sizeof(app->evil_clone_err))) {
        app->evil_clone_failed = true;
    }
}

static void evil_creds_scene_on_enter(void* context) {
    PortalPluginCtx* app = context;
    const G5PluginHost* h = app->host;
    G5PortalHandoff* ho = h->portal_handoff ? h->portal_handoff(h->app_ctx) : NULL;
    if(ho && ((ho->flags >> G5_HANDOFF_MODE_SHIFT) == G5_HANDOFF_WIFI_TO_EVIL)) {
        ho->flags &= (uint8_t)~G5_HANDOFF_MODE_MASK;
        portal_launch_wifi_evil_clone(app);
    }

    if(!app->text_box) {
        app->text_box = text_box_alloc();
        view_dispatcher_add_view(
            app->view_dispatcher, h->evil_creds_view_id, text_box_get_view(app->text_box));
    }
    char (*new_q)[GHOST_EVIL_CRED_MAX] = calloc(GHOST_EVIL_CRED_Q_SLOTS, GHOST_EVIL_CRED_MAX);
    bool locked = app->ap_lines_mutex &&
                  furi_mutex_acquire(app->ap_lines_mutex, FuriWaitForever) == FuriStatusOk;
    char (*old_q)[GHOST_EVIL_CRED_MAX] = app->evil_cred_q;
    app->evil_cred_q = new_q;
    if(locked) furi_mutex_release(app->ap_lines_mutex);
    free(old_q);
    evil_vibro_stop(app);
    text_box_reset(app->text_box);
    text_box_set_font(app->text_box, TextBoxFontText);
    if(app->evil_clone_failed) {
        snprintf(
            app->evil_status,
            sizeof(app->evil_status),
            "Portal start failed:\n%s\n\nPress Back to return.",
            app->evil_clone_err[0] ? app->evil_clone_err : "APSTART error.");
        text_box_set_text(app->text_box, app->evil_status);
        view_dispatcher_switch_to_view(app->view_dispatcher, h->evil_creds_view_id);
        h->notify_saved(h->app_ctx, false);
        return;
    }
    g5_format_evil_status(
        app->evil_status, sizeof(app->evil_status), app->evil_target_ch, app->evil_actual_ch);
    if(app->ap_lines_mutex &&
       furi_mutex_acquire(app->ap_lines_mutex, FuriWaitForever) == FuriStatusOk) {
        if(app->evil_stat_dirty) {
            app->evil_funnel = app->evil_funnel_pending;
            app->evil_stat_dirty = false;
        }
        furi_mutex_release(app->ap_lines_mutex);
    }
    evil_creds_refresh_view(app);
    view_dispatcher_switch_to_view(app->view_dispatcher, h->evil_creds_view_id);
    h->led_set_state(h->app_ctx, (uint8_t)G5_FLED_EVIL_PORTAL, 0u);
}

static bool evil_creds_scene_on_event(void* context, SceneManagerEvent event) {
    PortalPluginCtx* app = context;
    const G5PluginHost* h = app->host;
    if(app->evil_clone_failed) return false;
    if(event.type != SceneManagerEventTypeCustom) return false;

    if(event.event == GHOST_EVT_EV_VIBRO_OFF) {
        evil_vibro_stop(app);
        return true;
    }

    if(event.event == GHOST_EVT_EV_STAT) {
        G5EvilFunnel snap;
        bool has_snap = false;
        if(app->ap_lines_mutex &&
           furi_mutex_acquire(app->ap_lines_mutex, FuriWaitForever) == FuriStatusOk) {
            if(app->evil_stat_dirty) {
                snap = app->evil_funnel_pending;
                app->evil_stat_dirty = false;
                has_snap = true;
            }
            furi_mutex_release(app->ap_lines_mutex);
        }
        if(has_snap) {
            const uint32_t now = furi_get_tick();
            const uint32_t gap = furi_ms_to_ticks(G5_EVIL_VIBRO_GAP_MS);
            if(g5_evil_funnel_apply_stat(
                   &app->evil_funnel,
                   &snap,
                   now,
                   &app->evil_has_vibro,
                   &app->evil_last_vibro_tick,
                   gap)) {
                evil_vibro_pulse(app);
            }
            evil_creds_refresh_view(app);
        }
        return true;
    }

    if(event.event == GHOST_EVT_EV_CRED) {
        bool drained_any = false;
        for(;;) {
            char cred_item[GHOST_EVIL_CRED_MAX];
            bool has_item = false;
            if(app->ap_lines_mutex &&
               furi_mutex_acquire(app->ap_lines_mutex, FuriWaitForever) == FuriStatusOk) {
                if(app->evil_cred_q && app->evil_cred_q_count > 0u) {
                    strncpy(
                        cred_item,
                        app->evil_cred_q[app->evil_cred_q_head],
                        sizeof(cred_item) - 1);
                    cred_item[sizeof(cred_item) - 1] = '\0';
                    app->evil_cred_q_head =
                        (uint8_t)((app->evil_cred_q_head + 1u) % GHOST_EVIL_CRED_Q_SLOTS);
                    app->evil_cred_q_count--;
                    has_item = true;
                }
                furi_mutex_release(app->ap_lines_mutex);
            }
            if(!has_item) break;
            drained_any = true;
            ghost_save_cred(app, cred_item);
            if(!app->evil_funnel.has_stat) {
                g5_evil_funnel_on_local_cred(&app->evil_funnel);
            }
        }
        if(drained_any) {
            h->led_event(h->app_ctx, (uint8_t)G5_FLED_EVT_EVIL_CRED);
            h->led_set_state(h->app_ctx, (uint8_t)G5_FLED_EVIL_PORTAL, 0u);
            evil_creds_refresh_view(app);
        }
        return true;
    }
    return false;
}

static void evil_creds_scene_on_exit(void* context) {
    PortalPluginCtx* app = context;
    const G5PluginHost* h = app->host;
    evil_vibro_stop(app);
    evil_vibro_free_timer(app);
    const bool tearing_down =
        (h && h->is_tearing_down && h->is_tearing_down(h->app_ctx));
    bool need_stop = !app->evil_clone_failed;
    if(app->ap_lines_mutex &&
       furi_mutex_acquire(app->ap_lines_mutex, FuriWaitForever) == FuriStatusOk) {
        if(app->evil_ap_running || app->proto_stop_dirty) need_stop = true;
        furi_mutex_release(app->ap_lines_mutex);
    } else if(app->evil_ap_running || app->proto_stop_dirty) {
        need_stop = true;
    }
    if(need_stop) {
        if(!tearing_down && app->view_dispatcher && h) {
            view_dispatcher_switch_to_view(
                app->view_dispatcher, h->shared_view_ids[G5_SHARED_VIEW_LOADING]);
        }
        portal_sync_stop_barrier(
            app, tearing_down ? PORTAL_STOP_TEARDOWN_MS : PORTAL_STOP_TIMEOUT_MS);
    }
    h->led_reset(h->app_ctx);
    bool locked = app->ap_lines_mutex &&
                  furi_mutex_acquire(app->ap_lines_mutex, FuriWaitForever) == FuriStatusOk;
    char (*old_q)[GHOST_EVIL_CRED_MAX] = app->evil_cred_q;
    app->evil_cred_q = NULL;
    app->evil_cred_q_head = 0u;
    app->evil_cred_q_tail = 0u;
    app->evil_cred_q_count = 0u;
    if(locked) furi_mutex_release(app->ap_lines_mutex);
    free(old_q);
    portal_free_textbox(app);
    free(app->evil_display[0]);
    free(app->evil_display[1]);
    app->evil_display[0] = NULL;
    app->evil_display[1] = NULL;
    free(app->credentials);
    app->credentials = NULL;
    app->evil_clone_failed = false;
}

static void mac_key_input_byte_input_callback(void* context) {
    PortalPluginCtx* app = context;
    snprintf(
        app->customMac,
        sizeof(app->customMac),
        "%02X:%02X:%02X:%02X:%02X:%02X",
        app->byte_input_store[0],
        app->byte_input_store[1],
        app->byte_input_store[2],
        app->byte_input_store[3],
        app->byte_input_store[4],
        app->byte_input_store[5]);
    portal_sync_to_handoff(app);
    view_dispatcher_send_custom_event(app->view_dispatcher, G5_EVT_DEFERRED_PREV_SCENE);
}

static void custom_ap_mac_scene_on_enter(void* context) {
    PortalPluginCtx* app = context;
    const G5PluginHost* h = app->host;
    byte_input_set_header_text(app->byteInput, "Set the AP MAC");
    byte_input_set_result_callback(
        app->byteInput,
        mac_key_input_byte_input_callback,
        NULL,
        app,
        app->byte_input_store,
        MAC_LENGH);
    view_dispatcher_switch_to_view(
        app->view_dispatcher, h->shared_view_ids[G5_SHARED_VIEW_BYTE_INPUT]);
}

static bool custom_ap_mac_scene_on_event(void* context, SceneManagerEvent event) {
    UNUSED(context);
    UNUSED(event);
    return false;
}

static void custom_ap_mac_scene_on_exit(void* context) {
    PortalPluginCtx* app = context;
    const G5PluginHost* h = app->host;
    byte_input_set_result_callback(h->byte_input, NULL, NULL, NULL, NULL, 0);
    byte_input_set_header_text(h->byte_input, h->empty_str);
}

static void beacon_networks_text_input_callback(void* context) {
    PortalPluginCtx* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, G5_EVT_BEACON_SSID_SAVE);
}

static void listed_beacon_items_callback(void* context, uint32_t index) {
    PortalPluginCtx* app = context;
    const G5PluginHost* h = app->host;
    app->submenuIndex = (int)index;
    switch(index) {
    case 0:
        h->portal_next_scene(h->app_ctx, G5_PORTAL_SCENE_BEACON_CUSTOM);
        break;
    case 1:
        h->uart_send(h->app_ctx, "BEACONSPAM RANDOM\n", 18);
        h->portal_next_scene(h->app_ctx, G5_PORTAL_SCENE_BEACON_INFO);
        break;
    case 2:
        h->uart_send(h->app_ctx, "BEACONSPAM GHOST\n", 17);
        h->portal_next_scene(h->app_ctx, G5_PORTAL_SCENE_BEACON_INFO);
        break;
    default:
        break;
    }
}

static void beacon_network_scene_on_enter(void* context) {
    PortalPluginCtx* app = context;
    const G5PluginHost* h = app->host;
    h->set_menu_index(h->app_ctx, G5_MENU_IDX_CUSTOM_BEACON);
    submenu_reset(app->submenu);
    submenu_set_header(app->submenu, "Select type of beacon");
    submenu_add_item(app->submenu, "Custom AP Beacon", 0, listed_beacon_items_callback, app);
    submenu_add_item(app->submenu, "Random AP Beacon", 1, listed_beacon_items_callback, app);
    submenu_add_item(app->submenu, "Ghost AP Beacon", 2, listed_beacon_items_callback, app);
    view_dispatcher_switch_to_view(
        app->view_dispatcher, h->shared_view_ids[G5_SHARED_VIEW_SUBMENU]);
}

static bool beacon_network_scene_on_event(void* context, SceneManagerEvent event) {
    UNUSED(context);
    UNUSED(event);
    return false;
}

static void beacon_network_scene_on_exit(void* context) {
    PortalPluginCtx* app = context;
    submenu_reset(app->submenu);
}

static void custom_beacon_scene_on_enter(void* context) {
    PortalPluginCtx* app = context;
    const G5PluginHost* h = app->host;
    text_input_reset(app->text_input);
    text_input_set_header_text(app->text_input, "Acces Point Name");
    text_input_set_result_callback(
        app->text_input,
        beacon_networks_text_input_callback,
        app,
        app->ssidAP,
        app->ssidAPLength,
        true);
    view_dispatcher_switch_to_view(
        app->view_dispatcher, h->shared_view_ids[G5_SHARED_VIEW_TEXT_INPUT]);
}

static bool custom_beacon_scene_on_event(void* context, SceneManagerEvent event) {
    PortalPluginCtx* app = context;
    const G5PluginHost* h = app->host;
    if(event.type == SceneManagerEventTypeCustom && event.event == G5_EVT_BEACON_SSID_SAVE) {
        char cmd[40];
        snprintf(cmd, sizeof(cmd), "BEACON %s\n", app->ssidAP);
        h->uart_send(h->app_ctx, cmd, strlen(cmd));
        h->portal_next_scene(h->app_ctx, G5_PORTAL_SCENE_BEACON_INFO);
        return true;
    }
    return false;
}

static void custom_beacon_scene_on_exit(void* context) {
    PortalPluginCtx* app = context;
    text_input_reset(app->text_input);
}

static void beacon_info_scene_on_enter(void* context) {
    PortalPluginCtx* app = context;
    const G5PluginHost* h = app->host;
    widget_reset(app->widget);

    switch(app->submenuIndex) {
    case 0:
        widget_add_string_element(
            app->widget, 64, 10, AlignCenter, AlignTop, FontPrimary, app->ssidAP);
        widget_add_string_element(
            app->widget, 64, 30, AlignCenter, AlignTop, FontSecondary, "Broadcast only -");
        widget_add_string_element(
            app->widget, 64, 42, AlignCenter, AlignTop, FontSecondary, "not joinable.");
        widget_add_string_element(
            app->widget, 64, 54, AlignCenter, AlignTop, FontSecondary, "Capture? Create AP.");
        break;
    case 1:
        widget_add_string_element(
            app->widget, 64, 10, AlignCenter, AlignTop, FontPrimary, "Random");
        widget_add_string_element(
            app->widget, 64, 34, AlignCenter, AlignTop, FontSecondary, "Flooding fake APs");
        break;
    case 2:
        widget_add_string_element(
            app->widget, 90, 10, AlignCenter, AlignTop, FontPrimary, "Ghost");
        widget_add_string_multiline_element(
            app->widget,
            128,
            32,
            AlignRight,
            AlignCenter,
            FontSecondary,
            "Haunting the\nairwaves");
        widget_add_string_element(
            app->widget, 90, 54, AlignCenter, AlignTop, FontSecondary, "5Ghost Beacon");
        if(h->icon_about) {
            widget_add_icon_element(app->widget, 2, 7, h->icon_about);
        }
        break;
    default:
        break;
    }
    view_dispatcher_switch_to_view(
        app->view_dispatcher, h->shared_view_ids[G5_SHARED_VIEW_WIDGET]);
    h->led_set_state(
        h->app_ctx,
        (uint8_t)((app->submenuIndex == 0) ? G5_FLED_ATTACK_BEACON : G5_FLED_ATTACK_BEACON_SPAM),
        0u);
}

static bool beacon_info_scene_on_event(void* context, SceneManagerEvent event) {
    UNUSED(context);
    UNUSED(event);
    return false;
}

static void beacon_info_scene_on_exit(void* context) {
    PortalPluginCtx* app = context;
    const G5PluginHost* h = app->host;
    widget_reset(app->widget);
    h->uart_send(h->app_ctx, "STOP\n", 5);
    h->led_reset(h->app_ctx);
}


// ============================================================================
// 5Ghost P8: Channel Analyzer (hosted in 5ghost_plugin_portal.fal to keep all .fal <= 18.50 KB)
// ============================================================================
typedef struct {
    uint16_t count24[14];
    uint16_t max24;
    int best24;
    int total24;
    int ap_total;
    uint8_t ch5[32];
    uint16_t cnt5[32];
    int n5;
    uint16_t max5;
    int best5;
    int total5;
} ChannelStats;

typedef struct {
    ChannelStats s;
    int scroll;
    int nu;
} ChannelModel;

#define CHAN_SLOT 16
#define CHAN_VIS  7

static bool portal_chf_parse(const char* s, int* ch_out, int* frames_out) {
    if(!s || strncmp(s, "CHF:", 4) != 0) return false;
    const char* p = s + 4;
    char* end = NULL;
    long ch = strtol(p, &end, 10);
    if(end == p || *end != '|' || ch < 1 || ch > 196) return false;
    p = end + 1;
    long total = 0;
    int seen = 0;
    while(*p && *p != '\r' && *p != '\n') {
        char key = *p;
        if((key == 'b' || key == 'p' || key == 'd' || key == 'x') && p[1] == '=') {
            long v = strtol(p + 2, &end, 10);
            if(end == p + 2 || v < 0) return false;
            total += v;
            if(total > 65535) total = 65535;
            seen++;
            p = end;
            if(*p == '|') p++;
        } else {
            return false;
        }
    }
    if(seen < 3) return false;
    *ch_out = (int)ch;
    *frames_out = (int)total;
    return true;
}

static void channel_note(ChannelStats* s, int ch, int add) {
    if(add <= 0) return;
    if(add > 65535) add = 65535;
    if(ch >= 1 && ch <= 13) {
        uint32_t sum = (uint32_t)s->count24[ch] + (uint32_t)add;
        if(sum > 65535u) sum = 65535u;
        s->count24[ch] = (uint16_t)sum;
        s->total24 += add;
        if(s->count24[ch] > s->max24) s->max24 = s->count24[ch];
    } else if(ch > 14) {
        s->total5 += add;
        int j = 0;
        for(; j < s->n5; j++)
            if(s->ch5[j] == (uint8_t)ch) break;
        if(j == s->n5 && s->n5 < (int)sizeof(s->ch5)) {
            s->ch5[s->n5] = (uint8_t)ch;
            s->n5++;
        }
        if(j < (int)sizeof(s->ch5)) {
            uint32_t sum = (uint32_t)s->cnt5[j] + (uint32_t)add;
            if(sum > 65535u) sum = 65535u;
            s->cnt5[j] = (uint16_t)sum;
            if(s->cnt5[j] > s->max5) s->max5 = s->cnt5[j];
        }
    }
}

static void channel_compute_stats(ChannelStats* s, PortalPluginCtx* app) {
    const G5PluginHost* h = app->host;
    memset(s, 0, sizeof(*s));
    s->best24 = -1;
    s->best5 = -1;
    int region = h->region_get(h->app_ctx);
    int wifi_count = 0;
    bool used_frames = false;
    h->wifi_lock(h->app_ctx);
    APDetails* wifi_list = h->wifi_get_list(h->app_ctx, &wifi_count);

    for(int i = 0; i < wifi_count; i++) {
        int ch = wifi_list[i].channel;
        if((ch >= 1 && ch <= 13) || ch > 14) s->ap_total++;
    }

    const char* raw = h->wifi_get_chf_lines ? h->wifi_get_chf_lines(h->app_ctx) : NULL;
    if(raw && raw[0]) {
        const char* p = raw;
        while(*p) {
            const char* nl = strchr(p, '\n');
            size_t l = nl ? (size_t)(nl - p) : strlen(p);
            if(l > 0u && l < 120u) {
                char line[128];
                memcpy(line, p, l);
                line[l] = '\0';
                int ch = 0, frames = 0;
                if(portal_chf_parse(line, &ch, &frames) && frames > 0) {
                    used_frames = true;
                }
            }
            if(!nl) break;
            p = nl + 1;
        }
        if(used_frames) {
            p = raw;
            while(*p) {
                const char* nl = strchr(p, '\n');
                size_t l = nl ? (size_t)(nl - p) : strlen(p);
                if(l > 0u && l < 120u) {
                    char line[128];
                    memcpy(line, p, l);
                    line[l] = '\0';
                    int ch = 0, frames = 0;
                    if(portal_chf_parse(line, &ch, &frames)) {
                        channel_note(s, ch, frames);
                    }
                }
                if(!nl) break;
                p = nl + 1;
            }
        }
    }

    if(!used_frames) {
        for(int i = 0; i < wifi_count; i++) {
            channel_note(s, wifi_list[i].channel, 1);
        }
    }
    h->wifi_unlock(h->app_ctx);

    if(s->total24 > 0) {
        const int cand[3] = {1, 6, 11};
        int best_cost = 100000;
        for(int k = 0; k < 3; k++) {
            int c = cand[k], cost = 0;
            if(!h->ch_is_tx_allowed_for(c, region)) continue;
            for(int ch = c - 2; ch <= c + 2; ch++)
                if(ch >= 1 && ch <= 13) cost += s->count24[ch];
            if(cost < best_cost) {
                best_cost = cost;
                s->best24 = c;
            }
        }
    }
    for(int a = 1; a < s->n5; a++) {
        uint8_t kc = s->ch5[a];
        uint16_t kn = s->cnt5[a];
        int b = a - 1;
        while(b >= 0 && s->ch5[b] > kc) {
            s->ch5[b + 1] = s->ch5[b];
            s->cnt5[b + 1] = s->cnt5[b];
            b--;
        }
        s->ch5[b + 1] = kc;
        s->cnt5[b + 1] = kn;
    }
    if(s->n5 > 0) {
        int best_cost = 100000;
        for(int j = 0; j < s->n5; j++) {
            if(!h->ch_is_tx_allowed_for(s->ch5[j], region)) continue;
            if(s->cnt5[j] < best_cost ||
               (s->cnt5[j] == best_cost && s->best5 > 0 && s->ch5[j] < s->best5)) {
                best_cost = s->cnt5[j];
                s->best5 = s->ch5[j];
            }
        }
    }
}

static void channel_analyzer_draw_callback(Canvas* canvas, void* model) {
    ChannelModel* m = model;
    ChannelStats* s = &m->s;
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);

    int total = s->total24 + s->total5;
    if(total == 0) {
        s_portal_host->ui_header(canvas, "Channel Map", NULL);
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(canvas, 64, 32, AlignCenter, AlignCenter, "No scan data");
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, 64, 46, AlignCenter, AlignCenter, "Run Scan first");
        return;
    }

    char hstat[20]; // -Wformat-truncation headroom for "%d APs"
    snprintf(hstat, sizeof(hstat), "%d APs", s->ap_total);
    s_portal_host->ui_header(canvas, "Channel Map", hstat);

    // Unified channel axis: present 2.4G channels, then present 5G channels (already sorted).
    // Bar height is the weight (frames, or AP count when this sweep had no CHF weight).
    // Not a percent. Left/Right pans across all channels.
    uint8_t uch[40];
    uint16_t ucnt[40];
    bool ubest[40];
    int nu = 0;
    for(int ch = 1; ch <= 13 && nu < 40; ch++) {
        if(s->count24[ch] > 0) {
            uch[nu] = ch;
            ucnt[nu] = s->count24[ch];
            ubest[nu] = (ch == s->best24);
            nu++;
        }
    }
    int first5 = nu; // index where 5G begins (for the band divider)
    for(int j = 0; j < s->n5 && nu < 40; j++) {
        uch[nu] = s->ch5[j];
        ucnt[nu] = s->cnt5[j];
        ubest[nu] = (s->ch5[j] == s->best5);
        nu++;
    }
    int maxc = s->max24 > s->max5 ? s->max24 : s->max5;
    if(maxc < 1) maxc = 1;

    const int base_y = 47, top_y = 16;
    int start = m->scroll;
    if(start < 0) start = 0;
    if(start > nu - 1) start = nu - 1;
    int end = start + CHAN_VIS;
    if(end > nu) end = nu;
    canvas_set_font(canvas, FontSecondary);
    for(int i = start; i < end; i++) {
        int x = 6 + (i - start) * CHAN_SLOT;
        int h = 1 + (int)(((uint32_t)ucnt[i] * (uint32_t)(base_y - top_y)) / (uint32_t)maxc);
        int bw = CHAN_SLOT - 5;
        if(ubest[i])
            canvas_draw_box(canvas, x, base_y - h, bw, h); // filled = recommended
        else
            canvas_draw_frame(canvas, x, base_y - h, bw, h); // outline = busy
        char cl[6];
        snprintf(cl, sizeof(cl), "%d", uch[i]);
        int clw = canvas_string_width(canvas, cl);
        canvas_draw_str(canvas, x + (bw - clw) / 2, base_y + 9, cl); // channel num centered under bar
        if(i == first5 && i > start)
            canvas_draw_line(canvas, x - 3, top_y, x - 3, base_y); // 2.4G | 5G divider
    }
    canvas_draw_line(canvas, 0, base_y, 127, base_y); // baseline

    // pan arrows when there are channels off-screen
    if(start > 0) canvas_draw_str(canvas, 0, 33, "<");
    if(end < nu) canvas_draw_str(canvas, 123, 33, ">");

    // footer: suggestions only. Both bands split the line (task#12). A band with
    // no region-legal channel is omitted, so a DFS-only scan does not print "5G: -1".
    const bool show24 = s->best24 > 0;
    const bool show5 = s->best5 > 0;
    if(show24 && show5) {
        char f24[24], f5[16]; // int worst case; -Wformat-truncation
        snprintf(f24, sizeof(f24), "Best 2.4G: %d", s->best24);
        snprintf(f5, sizeof(f5), "5G: %d", s->best5);
        canvas_draw_str(canvas, 2, 63, f24);
        canvas_draw_str(canvas, 124 - canvas_string_width(canvas, f5), 63, f5);
    } else if(show24 || show5) {
        char foot[32]; // int worst case; -Wformat-truncation
        if(show24)
            snprintf(foot, sizeof(foot), "Best 2.4G channel %d", s->best24);
        else
            snprintf(foot, sizeof(foot), "Best 5G channel %d", s->best5);
        canvas_draw_str(canvas, 2, 63, foot);
    }
}

static bool channel_analyzer_input_callback(InputEvent* event, void* context) {
    PortalPluginCtx* app = context;
    // Left/Up pans left, Right/Down pans right across the unified channel spectrum.
    // Back falls through (return false) to the dispatcher's navigation handler.
    if(event->type != InputTypeShort && event->type != InputTypeRepeat) return false;
    bool handled = false;
    with_view_model(
        app->channel_view,
        ChannelModel * m,
        {
            int maxs = m->nu - CHAN_VIS;
            if(maxs < 0) maxs = 0;
            if(event->key == InputKeyLeft || event->key == InputKeyUp) {
                if(m->scroll > 0) m->scroll--;
                handled = true;
            } else if(event->key == InputKeyRight || event->key == InputKeyDown) {
                if(m->scroll < maxs) m->scroll++;
                handled = true;
            }
        },
        true);
    return handled;
}

static __attribute__((noinline)) void channel_analyzer_scene_on_enter(void* context) {
    PortalPluginCtx* app = context;
    if(!app->channel_view) {
        app->channel_view = portal_add_canvas_view(
            app,
            app->host->wifi_view_ids[G5_WIFI_VIEW_CHANNEL],
            sizeof(ChannelModel),
            channel_analyzer_draw_callback,
            channel_analyzer_input_callback);
    }
    with_view_model(
        app->channel_view,
        ChannelModel * m,
        {
            channel_compute_stats(&m->s, app);
            int nu = 0;
            for(int ch = 1; ch <= 13; ch++)
                if(m->s.count24[ch] > 0) nu++;
            nu += m->s.n5;
            m->nu = nu;
            m->scroll = 0;
        },
        true);
    view_dispatcher_switch_to_view(app->view_dispatcher, app->host->wifi_view_ids[G5_WIFI_VIEW_CHANNEL]);
}
static bool channel_analyzer_scene_on_event(void* context, SceneManagerEvent event) {
    UNUSED(context);
    UNUSED(event);
    return false; // Back is handled by the dispatcher's navigation callback -> previous scene
}
static void channel_analyzer_scene_on_exit(void* context) {
    PortalPluginCtx* app = context;
    portal_free_canvas_view(app, app->host->wifi_view_ids[G5_WIFI_VIEW_CHANNEL], &app->channel_view);
}

static void portal_proto_complete(
    PortalPluginCtx* app,
    G5PortalProtoWait expected,
    bool is_ok,
    const char* err_src) {
    if(app->ap_lines_mutex &&
       furi_mutex_acquire(app->ap_lines_mutex, FuriWaitForever) == FuriStatusOk) {
        if(app->proto_wait == expected) {
            if(!is_ok && err_src) {
                portal_copy_line_trimmed(app->proto_err, sizeof(app->proto_err), err_src);
            }
            app->proto_ack = is_ok ? G5PortalAckOk : G5PortalAckErr;
            app->proto_wait = G5PortalProtoIdle;
        }
        furi_mutex_release(app->ap_lines_mutex);
    }
}

static bool portal_plugin_on_uart_line(void* ctx, const char* line, uint32_t* out_custom_event) {
    PortalPluginCtx* app = ctx;
    if(!app || !line) return false;

    if(portal_line_is(line, "OK:STOP")) {
        if(app->ap_lines_mutex &&
           furi_mutex_acquire(app->ap_lines_mutex, FuriWaitForever) == FuriStatusOk) {
            app->evil_ap_running = false;
            app->proto_stop_dirty = false;
            if(app->proto_wait == G5PortalProtoWaitStop) {
                app->proto_ack = G5PortalAckOk;
                app->proto_wait = G5PortalProtoIdle;
            }
            furi_mutex_release(app->ap_lines_mutex);
        }
        return true;
    }

    if(portal_line_is(line, "EVOFF")) {
        if(app->ap_lines_mutex &&
           furi_mutex_acquire(app->ap_lines_mutex, FuriWaitForever) == FuriStatusOk) {
            app->evil_ap_running = false;
            furi_mutex_release(app->ap_lines_mutex);
        }
        return true;
    }

    if(portal_line_is(line, "PHTMLOK")) {
        portal_proto_complete(app, G5PortalProtoWaitPhtml, true, NULL);
        return true;
    }

    if(strncmp(line, "ERR:PHTML:", 10) == 0) {
        portal_proto_complete(app, G5PortalProtoWaitPhtml, false, line + 4);
        return true;
    }

    if(portal_line_is(line, "OK:PASSWORD") || strncmp(line, "ERR:PASSWORD:", 13) == 0) {
        portal_proto_complete(app, G5PortalProtoWaitPassword, line[0] == 'O', line + 4);
        return true;
    }

    if(portal_line_is(line, "OK:APMAC") || strncmp(line, "ERR:APMAC:", 10) == 0) {
        portal_proto_complete(app, G5PortalProtoWaitApmac, line[0] == 'O', line + 4);
        return true;
    }

    if(portal_line_is(line, "OK:CHANNEL") || strncmp(line, "ERR:CHANNEL:", 12) == 0) {
        portal_proto_complete(app, G5PortalProtoWaitChannel, line[0] == 'O', line + 4);
        return true;
    }

    if(portal_line_is(line, "OK:PORTAL") || strncmp(line, "ERR:PORTAL:", 11) == 0) {
        portal_proto_complete(app, G5PortalProtoWaitPortal, line[0] == 'O', line + 4);
        return true;
    }

    if(portal_line_is(line, "OK:APSTART") || portal_line_is(line, "EVON")) {
        if(app->ap_lines_mutex &&
           furi_mutex_acquire(app->ap_lines_mutex, FuriWaitForever) == FuriStatusOk) {
            app->evil_ap_running = true;
            if(app->proto_wait == G5PortalProtoWaitApstart) {
                app->proto_ack = G5PortalAckOk;
                app->proto_wait = G5PortalProtoIdle;
            }
            furi_mutex_release(app->ap_lines_mutex);
        }
        return true;
    }

    if(strncmp(line, "ERR:APSTART:", 12) == 0) {
        if(app->ap_lines_mutex &&
           furi_mutex_acquire(app->ap_lines_mutex, FuriWaitForever) == FuriStatusOk) {
            app->evil_ap_running = false;
            if(app->proto_wait == G5PortalProtoWaitApstart) {
                portal_copy_line_trimmed(app->proto_err, sizeof(app->proto_err), line + 4);
                app->proto_ack = G5PortalAckErr;
                app->proto_wait = G5PortalProtoIdle;
            }
            furi_mutex_release(app->ap_lines_mutex);
        }
        return true;
    }

    if(portal_line_is(line, "ERR:AUTH") || portal_line_is(line, "ERR:UNKNOWN")) {
        bool handled = false;
        if(app->ap_lines_mutex &&
           furi_mutex_acquire(app->ap_lines_mutex, FuriWaitForever) == FuriStatusOk) {
            if(app->proto_wait != G5PortalProtoIdle) {
                portal_copy_line_trimmed(app->proto_err, sizeof(app->proto_err), line + 4);
                app->proto_ack = G5PortalAckErr;
                app->proto_wait = G5PortalProtoIdle;
                handled = true;
            }
            furi_mutex_release(app->ap_lines_mutex);
        }
        return handled;
    }

    if(strncmp(line, "EVSTAT:", 7) == 0) {
        G5EvilFunnel parsed;
        if(g5_evil_parse_evstat(line, &parsed)) {
            if(app->ap_lines_mutex &&
               furi_mutex_acquire(app->ap_lines_mutex, FuriWaitForever) == FuriStatusOk) {
                app->evil_funnel_pending = parsed;
                app->evil_stat_dirty = true;
                furi_mutex_release(app->ap_lines_mutex);
            }
            if(out_custom_event) *out_custom_event = GHOST_EVT_EV_STAT;
        }
        return true;
    }

    if(strncmp(line, "EV:", 3) == 0 || strncmp(line, "CREDS:", 6) == 0) {
        const char* src = (line[0] == 'E') ? (line + 3) : (line + 6);
        char cred[GHOST_EVIL_CRED_MAX];
        size_t n = 0;
        while(src[n] && src[n] != '|' && src[n] != '\r' && src[n] != '\n' &&
              n < sizeof(cred) - 1) {
            cred[n] = src[n];
            n++;
        }
        cred[n] = '\0';
        if(n == 0) return true;
        bool queued = false;
        if(app->ap_lines_mutex &&
           furi_mutex_acquire(app->ap_lines_mutex, FuriWaitForever) == FuriStatusOk) {
            if(app->evil_cred_q) {
                char* creds = ghost_creds_ensure(app);
                if(creds) {
                    size_t cl = strlen(creds);
                    if(cl + 1 < GHOST_CREDS_MAX) {
                        snprintf(creds + cl, GHOST_CREDS_MAX - cl, "%s\n", cred);
                    }
                }
                if(app->evil_cred_q_count == GHOST_EVIL_CRED_Q_SLOTS) {
                    app->evil_cred_q_head =
                        (uint8_t)((app->evil_cred_q_head + 1u) % GHOST_EVIL_CRED_Q_SLOTS);
                    app->evil_cred_q_count--;
                }
                strncpy(
                    app->evil_cred_q[app->evil_cred_q_tail], cred, GHOST_EVIL_CRED_MAX - 1);
                app->evil_cred_q[app->evil_cred_q_tail][GHOST_EVIL_CRED_MAX - 1] = '\0';
                app->evil_cred_q_tail =
                    (uint8_t)((app->evil_cred_q_tail + 1u) % GHOST_EVIL_CRED_Q_SLOTS);
                app->evil_cred_q_count++;
                queued = true;
            }
            furi_mutex_release(app->ap_lines_mutex);
        }
        if(queued && out_custom_event) *out_custom_event = GHOST_EVT_EV_CRED;
        return true;
    }

    return false;
}

static void* portal_plugin_create(const G5PluginHost* host) {
    if(!host || host->abi_version != G5_PLUGIN_API_VER) return NULL;
    PortalPluginCtx* app = calloc(1, sizeof(PortalPluginCtx));
    if(!app) return NULL;
    app->ap_lines_mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    if(!app->ap_lines_mutex) {
        free(app);
        return NULL;
    }
    s_portal_host = host;
    app->host = host;
    app->view_dispatcher = host->view_dispatcher;
    app->variableList = host->variable_list;
    app->text_input = host->text_input;
    app->byteInput = host->byte_input;
    app->submenu = host->submenu;
    app->widget = host->widget;
    app->ssidAPLength = sizeof(app->ssidAP);
    snprintf(app->ssidAP, sizeof(app->ssidAP), "PINGEQUA");
    app->passwordAPLength = (int)sizeof(app->passwordAP);
    snprintf(app->passwordAP, sizeof(app->passwordAP), "password123");
    app->channelAP = 9u;
    app->deauthReason = 2;
    g5_evil_funnel_reset(&app->evil_funnel);
    g5_evil_funnel_reset(&app->evil_funnel_pending);
    portal_sync_from_handoff(app);
    app->config_ap_layout = ghost_config_ap_layout(
        app->securityAP == 1,
        app->mac_type == 2,
        app->captivePortal == CUSTOM_PORTAL_IDX);
    return app;
}

static void portal_plugin_destroy(void* ctx) {
    PortalPluginCtx* app = ctx;
    if(!app) return;
    const G5PluginHost* h = app->host;

    evil_vibro_stop(app);
    if(app->evil_vibro_timer) {
        furi_timer_stop(app->evil_vibro_timer);
        furi_timer_free(app->evil_vibro_timer);
        app->evil_vibro_timer = NULL;
    }
    portal_free_textbox(app);
    if(h) portal_free_canvas_view(app, h->wifi_view_ids[G5_WIFI_VIEW_CHANNEL], &app->channel_view);
    s_portal_host = NULL;

    if(h) {
        if(h->variable_list) {
            if(h->varlist_noop_enter_cb) {
                variable_item_list_set_enter_callback(
                    h->variable_list, h->varlist_noop_enter_cb, NULL);
            }
            variable_item_list_reset(h->variable_list);
        }
        if(h->submenu) {
            submenu_reset(h->submenu);
            submenu_set_header(h->submenu, NULL);
        }
        if(h->widget) widget_reset(h->widget);
        if(h->text_input) text_input_reset(h->text_input);
        if(h->byte_input) {
            byte_input_set_result_callback(h->byte_input, NULL, NULL, NULL, NULL, 0);
            byte_input_set_header_text(h->byte_input, h->empty_str);
        }
    }

    bool locked = app->ap_lines_mutex &&
                  furi_mutex_acquire(app->ap_lines_mutex, FuriWaitForever) == FuriStatusOk;
    char (*old_q)[GHOST_EVIL_CRED_MAX] = app->evil_cred_q;
    app->evil_cred_q = NULL;
    if(locked) furi_mutex_release(app->ap_lines_mutex);
    free(old_q);
    free(app->evil_display[0]);
    free(app->evil_display[1]);
    free(app->credentials);
    if(app->ap_lines_mutex) furi_mutex_free(app->ap_lines_mutex);
    free(app);
}

static void portal_plugin_on_scene_enter(void* ctx, uint8_t local_scene) {
    switch((G5PortalSceneId)local_scene) {
    case G5_PORTAL_SCENE_CONFIG_AP:
        config_ap_scene_on_enter(ctx);
        break;
    case G5_PORTAL_SCENE_PORTAL_FILE:
        custom_portal_file_scene_on_enter(ctx);
        break;
    case G5_PORTAL_SCENE_EVIL_CREDS:
        evil_creds_scene_on_enter(ctx);
        break;
    case G5_PORTAL_SCENE_CONFIG_ATTACK:
        config_attack_scene_on_enter(ctx);
        break;
    case G5_PORTAL_SCENE_CUSTOM_MAC:
        custom_ap_mac_scene_on_enter(ctx);
        break;
    case G5_PORTAL_SCENE_BEACON_NET:
        beacon_network_scene_on_enter(ctx);
        break;
    case G5_PORTAL_SCENE_BEACON_CUSTOM:
        custom_beacon_scene_on_enter(ctx);
        break;
    case G5_PORTAL_SCENE_BEACON_INFO:
        beacon_info_scene_on_enter(ctx);
        break;
    case G5_PORTAL_SCENE_CHANNEL_MAP:
        channel_analyzer_scene_on_enter(ctx);
        break;
    default:
        break;
    }
}

static bool portal_plugin_on_scene_event(void* ctx, uint8_t local_scene, SceneManagerEvent event) {
    switch((G5PortalSceneId)local_scene) {
    case G5_PORTAL_SCENE_CONFIG_AP:
        return config_ap_scene_on_event(ctx, event);
    case G5_PORTAL_SCENE_PORTAL_FILE:
        return custom_portal_file_scene_on_event(ctx, event);
    case G5_PORTAL_SCENE_EVIL_CREDS:
        return evil_creds_scene_on_event(ctx, event);
    case G5_PORTAL_SCENE_CONFIG_ATTACK:
        return config_attack_scene_on_event(ctx, event);
    case G5_PORTAL_SCENE_CUSTOM_MAC:
        return custom_ap_mac_scene_on_event(ctx, event);
    case G5_PORTAL_SCENE_BEACON_NET:
        return beacon_network_scene_on_event(ctx, event);
    case G5_PORTAL_SCENE_BEACON_CUSTOM:
        return custom_beacon_scene_on_event(ctx, event);
    case G5_PORTAL_SCENE_BEACON_INFO:
        return beacon_info_scene_on_event(ctx, event);
    case G5_PORTAL_SCENE_CHANNEL_MAP:
        return channel_analyzer_scene_on_event(ctx, event);
    default:
        return false;
    }
}

static void portal_plugin_on_scene_exit(void* ctx, uint8_t local_scene) {
    switch((G5PortalSceneId)local_scene) {
    case G5_PORTAL_SCENE_CONFIG_AP:
        config_ap_scene_on_exit(ctx);
        break;
    case G5_PORTAL_SCENE_PORTAL_FILE:
        custom_portal_file_scene_on_exit(ctx);
        break;
    case G5_PORTAL_SCENE_EVIL_CREDS:
        evil_creds_scene_on_exit(ctx);
        break;
    case G5_PORTAL_SCENE_CONFIG_ATTACK:
        config_attack_scene_on_exit(ctx);
        break;
    case G5_PORTAL_SCENE_CUSTOM_MAC:
        custom_ap_mac_scene_on_exit(ctx);
        break;
    case G5_PORTAL_SCENE_BEACON_NET:
        beacon_network_scene_on_exit(ctx);
        break;
    case G5_PORTAL_SCENE_BEACON_CUSTOM:
        custom_beacon_scene_on_exit(ctx);
        break;
    case G5_PORTAL_SCENE_BEACON_INFO:
        beacon_info_scene_on_exit(ctx);
        break;
    case G5_PORTAL_SCENE_CHANNEL_MAP:
        channel_analyzer_scene_on_exit(ctx);
        break;
    default:
        break;
    }
}

static const G5PluginVtable kPortalPluginVtable = {
    .abi_version = G5_PLUGIN_API_VER,
    .kind = G5_PLUGIN_PORTAL,
    .create = portal_plugin_create,
    .destroy = portal_plugin_destroy,
    .on_scene_enter = portal_plugin_on_scene_enter,
    .on_scene_event = portal_plugin_on_scene_event,
    .on_scene_exit = portal_plugin_on_scene_exit,
    .on_uart_line = portal_plugin_on_uart_line,
};

static const FlipperAppPluginDescriptor kPortalPluginDescriptor = {
    .appid = G5_PLUGIN_APP_ID,
    .ep_api_version = G5_PLUGIN_API_VER,
    .entry_point = &kPortalPluginVtable,
};

const FlipperAppPluginDescriptor* g5_portal_plugin_ep(void) {
    return &kPortalPluginDescriptor;
}
