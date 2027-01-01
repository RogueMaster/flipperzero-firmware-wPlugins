#include <furi.h>
#include <furi_hal.h>
#include <furi_hal_i2c.h>
#include <furi_hal_random.h>
#include <furi_hal_rtc.h>
#include <furi_hal_serial.h>
#include <furi_hal_serial_control.h>

#include <bt/bt_service/bt.h>
#include <gui/gui.h>
#include <gui/view.h>
#include <gui/view_dispatcher.h>
#include <gui/modules/submenu.h>
#include <gui/modules/text_input.h>
#include <gui/modules/widget.h>
#include <notification/notification_messages.h>
#include <storage/storage.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bitchat_ble.h"
#include "bitchat_kbd.h"
#include "bitchat_proto.h"
#include "bitchat_utf8.h"
#include "crypto/noise_xx.h"
#include "plugins/bitchat_plugins.h"

#define TAG "BitchatStock"

#define BITCHAT_DATA_DIR     APP_DATA_PATH("")
#define BITCHAT_CONFIG_PATH  APP_DATA_PATH("config.txt")
#define BITCHAT_PRESETS_PATH APP_DATA_PATH("presets.txt")

#define MAX_CHAT_MSGS      32
#define MAX_MSG_TEXT       160
#define MAX_PEERS          16
#define MAX_NOISE_SESSIONS 6
#define UART_RING_SIZE     128

/* Incoming message alert sequences (Flipper Stock RECORD_NOTIFICATION) */
static const NotificationSequence k_seq_alert_all = {
    &message_blue_255,
    &message_green_255,
    &message_vibro_on,
    &message_note_c6,
    &message_delay_50,
    &message_sound_off,
    &message_vibro_off,
    &message_delay_50,
    NULL,
};

static const NotificationSequence k_seq_alert_vibe_led = {
    &message_blue_255,
    &message_green_255,
    &message_vibro_on,
    &message_delay_50,
    &message_vibro_off,
    &message_delay_50,
    NULL,
};

static const NotificationSequence k_seq_alert_led_only = {
    &message_blue_255,
    &message_green_255,
    &message_delay_100,
    NULL,
};

typedef enum {
    ViewChat = 0,
    ViewTextInput,
    ViewMenu,
    ViewPeers,
    ViewDmSelect,
} BitchatViewId;

typedef enum {
    MenuTarget = 0,
    MenuPeers,
    MenuAlerts,
    MenuNickname,
    MenuAnnounce,
    MenuClearChat,
} BitchatMenuId;

typedef enum {
    TextModeMessage = 0,
    TextModeNickname,
} BitchatTextMode;

typedef enum {
    NoiseSessNone = 0,
    NoiseSessHandshaking,
    NoiseSessEstablished,
} NoiseSessState;

typedef struct {
    char sender[BITCHAT_MAX_NICKNAME + 1];
    char text[MAX_MSG_TEXT + 1];
    bool is_self;
    bool is_system;
    bool is_dm;
} ChatEntry;

typedef struct {
    bool used;
    uint8_t peer_id[BITCHAT_PEER_ID_SIZE];
    uint8_t sign_pub[ED25519_PUBKEY_SIZE];
    uint8_t noise_pub[X25519_KEY_SIZE];
    char nickname[BITCHAT_MAX_NICKNAME + 1];
    uint64_t last_seen_ms;
} PeerEntry;

typedef struct {
    bool used;
    uint8_t peer_id[BITCHAT_PEER_ID_SIZE];
    NoiseSessState state;
    BcNoiseHandshake hs;
    BcNoiseCipher send_cipher;
    BcNoiseCipher recv_cipher;
    uint64_t last_activity_ms;
    bool has_pending_dm;
    char pending_dm[MAX_MSG_TEXT + 1];
} NoisePeerSession;

typedef struct {
    ChatEntry msgs[MAX_CHAT_MSGS];
    size_t msg_count;
    size_t scroll_offset; /* 0 = pinned to newest */
    size_t preset_idx;
    size_t preset_count;
    char active_preset[BITCHAT_MAX_PRESET_LEN + 1];
    char compose[BITCHAT_KBD_MAX_LEN + 1];
    BtStatus bt_status;
    bool bt_connected;
    bool ble_subscribed;
    bool clock_synced;
    size_t peer_count;
    char self_nick[BITCHAT_MAX_NICKNAME + 1];
    bool dm_active;
    char dm_nick[BITCHAT_MAX_NICKNAME + 1];
    NoiseSessState dm_sess_state;
} ChatViewModel;

typedef enum {
    WorkerEvBleRx = 1,
    WorkerEvBleSub,
    WorkerEvSendText,
    WorkerEvAnnounceNow,
    WorkerEvSaveConfig,
    WorkerEvSetNickname,
    WorkerEvSetTarget,
    WorkerEvStop,
} WorkerEventType;

typedef struct {
    WorkerEventType type;
    bool flag;
    size_t len;
    uint8_t data[BITCHAT_BLE_CHAR_MAX_LEN];
} WorkerEvent;

typedef struct {
    Gui* gui;
    Bt* bt;
    NotificationApp* notifications;
    FuriHalBleProfileBase* ble_profile;
    ViewDispatcher* view_dispatcher;
    View* chat_view;
    TextInput* text_input;
    Submenu* submenu;
    Submenu* dm_submenu;
    Widget* peers_widget;

    BitchatTextMode text_mode;
    char text_buf[MAX_MSG_TEXT + 1];
    char menu_target_label[40];
    char menu_alerts_label[28];

    /* Settings & custom presets (loaded at startup, alert_mode toggled in menu) */
    BitchatAlertMode alert_mode;
    BitchatPresets presets;

    /* Worker & protocol state (owned by worker thread) */
    FuriMessageQueue* evt_queue;
    FuriThread* worker_thread;
    BitchatIdentity identity;
    BitchatDedup dedup;
    BitchatFragTable frag_tbl;
    BitchatStreamAssembler rx_stream;
    uint64_t last_tx_ts_ms;
    PeerEntry peers[MAX_PEERS];
    NoisePeerSession* noise_sessions[MAX_NOISE_SESSIONS];
    bool dm_active;
    uint8_t dm_peer_id[BITCHAT_PEER_ID_SIZE];
    char dm_peer_nick[BITCHAT_MAX_NICKNAME + 1];
    int64_t clock_offset_ms;
    bool clock_synced;
    char kbd_submit[BITCHAT_KBD_MAX_LEN + 1];

    /* External keyboards */
    BitchatKbdState kbd_state;
    uint32_t uart_esc_tick;
    bool cardkb_present;
    uint32_t cardkb_next_probe_tick;
    FuriHalSerialHandle* serial;
    uint8_t uart_ring[UART_RING_SIZE];
    volatile uint8_t uart_head;
    volatile uint8_t uart_tail;
} BitchatApp;

/* =========================================================================
 * Alerts & Config / Presets Persistence
 * ========================================================================= */

static void app_trigger_alert(BitchatApp* app) {
    if(!app || !app->notifications) return;
    switch(app->alert_mode) {
    case BitchatAlertAll:
        notification_message(app->notifications, &k_seq_alert_all);
        break;
    case BitchatAlertVibeLed:
        notification_message(app->notifications, &k_seq_alert_vibe_led);
        break;
    case BitchatAlertLedOnly:
        notification_message(app->notifications, &k_seq_alert_led_only);
        break;
    case BitchatAlertOff:
    default:
        break;
    }
}

static void config_save(BitchatApp* app) {
    char* cfg_buf = malloc(1024);
    if(!cfg_buf) return;

    size_t n = 0;
    BitchatFalHandle fal;
    if(bitchat_fal_open(
           &fal,
           BITCHAT_CONFIG_PLUGIN_PATH,
           BITCHAT_CONFIG_PLUGIN_ID,
           BITCHAT_CONFIG_PLUGIN_API,
           sizeof(BitchatConfigApi))) {
        const BitchatConfigApi* cfg_api = (const BitchatConfigApi*)fal.api;
        n = cfg_api->config_format(
            &app->identity, app->clock_offset_ms, app->alert_mode, cfg_buf, 1024);
        bitchat_fal_close(&fal);
    }

    if(n > 0) {
        Storage* storage = furi_record_open(RECORD_STORAGE);
        storage_simply_mkdir(storage, BITCHAT_DATA_DIR);
        File* f = storage_file_alloc(storage);
        if(storage_file_open(f, BITCHAT_CONFIG_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
            storage_file_write(f, cfg_buf, n);
        }
        storage_file_close(f);
        storage_file_free(f);
        furi_record_close(RECORD_STORAGE);
    }
    free(cfg_buf);
}

static void config_load_or_init(BitchatApp* app) {
    BitchatConfig* tmp_cfg = calloc(1, sizeof(BitchatConfig));
    char* io_buf = malloc(1536);
    if(!tmp_cfg || !io_buf) {
        free(tmp_cfg);
        free(io_buf);
        return;
    }

    snprintf(tmp_cfg->nickname, sizeof(tmp_cfg->nickname), "flipper");
    tmp_cfg->alert_mode = BitchatAlertAll;

    bool loaded_presets_file = false;
    BitchatFalHandle fal;
    bool have_cfg_fal = bitchat_fal_open(
        &fal,
        BITCHAT_CONFIG_PLUGIN_PATH,
        BITCHAT_CONFIG_PLUGIN_ID,
        BITCHAT_CONFIG_PLUGIN_API,
        sizeof(BitchatConfigApi));
    const BitchatConfigApi* cfg_api = have_cfg_fal ? (const BitchatConfigApi*)fal.api : NULL;

    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* f = storage_file_alloc(storage);
    if(cfg_api && storage_file_open(f, BITCHAT_CONFIG_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
        size_t r = storage_file_read(f, io_buf, 1023);
        io_buf[r] = '\0';
        cfg_api->config_parse(io_buf, tmp_cfg);
    }
    storage_file_close(f);

    if(cfg_api && storage_file_open(f, BITCHAT_PRESETS_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
        size_t r = storage_file_read(f, io_buf, 1535);
        io_buf[r] = '\0';
        loaded_presets_file = cfg_api->presets_parse_buffer(&app->presets, io_buf, r);
    }
    storage_file_close(f);
    storage_file_free(f);
    furi_record_close(RECORD_STORAGE);

    if(!loaded_presets_file) {
        if(tmp_cfg->cfg_presets.count > 0) {
            app->presets = tmp_cfg->cfg_presets;
        } else if(cfg_api) {
            cfg_api->presets_init_defaults(&app->presets);
        }
    }

    if(have_cfg_fal) bitchat_fal_close(&fal);
    free(io_buf);

    app->alert_mode = tmp_cfg->alert_mode;
    if(tmp_cfg->has_clock_offset) {
        app->clock_offset_ms = tmp_cfg->clock_offset_ms;
    }
    if(!tmp_cfg->has_ed_seed) {
        furi_hal_random_fill_buf(tmp_cfg->ed_seed, sizeof(tmp_cfg->ed_seed));
    }
    if(!tmp_cfg->has_noise_priv) {
        furi_hal_random_fill_buf(tmp_cfg->noise_priv, sizeof(tmp_cfg->noise_priv));
    }

    bitchat_identity_init(
        &app->identity, tmp_cfg->ed_seed, tmp_cfg->noise_priv, tmp_cfg->nickname);
    bool need_save = !tmp_cfg->has_ed_seed || !tmp_cfg->has_noise_priv;
    free(tmp_cfg);
    if(need_save) {
        config_save(app);
    }
}

/* =========================================================================
 * Chat & Peer Helpers
 * ========================================================================= */

static uint64_t app_now_ms(const BitchatApp* app) {
    uint32_t rtc = furi_hal_rtc_get_timestamp();
    uint32_t tick_freq = furi_kernel_get_tick_frequency();
    uint64_t sub_ms = tick_freq ? (((uint64_t)furi_get_tick() * 1000ULL / tick_freq) % 1000ULL) :
                                  0ULL;
    return bitchat_clock_now_ms(rtc, app->clock_offset_ms) + sub_ms;
}

static uint64_t app_next_tx_ts_ms(BitchatApp* app) {
    uint64_t ts = app_now_ms(app);
    if(ts <= app->last_tx_ts_ms) ts = app->last_tx_ts_ms + 1ULL;
    app->last_tx_ts_ms = ts;
    return ts;
}

static void chat_push_msg_ex(
    BitchatApp* app,
    const char* sender,
    const char* text,
    bool is_self,
    bool is_system,
    bool is_dm) {
    with_view_model(
        app->chat_view,
        ChatViewModel * m,
        {
            if(m->msg_count == MAX_CHAT_MSGS) {
                memmove(&m->msgs[0], &m->msgs[1], sizeof(ChatEntry) * (MAX_CHAT_MSGS - 1));
                m->msg_count = MAX_CHAT_MSGS - 1;
            }
            ChatEntry* e = &m->msgs[m->msg_count++];
            memset(e, 0, sizeof(*e));
            snprintf(e->sender, sizeof(e->sender), "%s", sender ? sender : "?");
            snprintf(e->text, sizeof(e->text), "%s", text ? text : "");
            e->is_self = is_self;
            e->is_system = is_system;
            e->is_dm = is_dm;
            if(m->scroll_offset > 0) m->scroll_offset++;
        },
        true);
}

static void chat_push_msg(
    BitchatApp* app,
    const char* sender,
    const char* text,
    bool is_self,
    bool is_system) {
    chat_push_msg_ex(app, sender, text, is_self, is_system, false);
}

static size_t count_peers(const BitchatApp* app) {
    size_t c = 0;
    for(size_t i = 0; i < MAX_PEERS; i++) {
        if(app->peers[i].used) c++;
    }
    return c;
}

static PeerEntry* find_peer(BitchatApp* app, const uint8_t peer_id[BITCHAT_PEER_ID_SIZE]) {
    for(size_t i = 0; i < MAX_PEERS; i++) {
        if(app->peers[i].used &&
           memcmp(app->peers[i].peer_id, peer_id, BITCHAT_PEER_ID_SIZE) == 0) {
            return &app->peers[i];
        }
    }
    return NULL;
}

static PeerEntry* upsert_peer(
    BitchatApp* app,
    const uint8_t peer_id[BITCHAT_PEER_ID_SIZE],
    const BitchatAnnounce* ann,
    uint64_t now_ms) {
    PeerEntry* p = find_peer(app, peer_id);
    if(!p) {
        PeerEntry* oldest = &app->peers[0];
        for(size_t i = 0; i < MAX_PEERS; i++) {
            if(!app->peers[i].used) {
                p = &app->peers[i];
                break;
            }
            if(app->peers[i].last_seen_ms < oldest->last_seen_ms) {
                oldest = &app->peers[i];
            }
        }
        if(!p) p = oldest;
        memset(p, 0, sizeof(*p));
        p->used = true;
        memcpy(p->peer_id, peer_id, BITCHAT_PEER_ID_SIZE);
    }
    memcpy(p->sign_pub, ann->sign_pub, ED25519_PUBKEY_SIZE);
    memcpy(p->noise_pub, ann->noise_pub, X25519_KEY_SIZE);
    snprintf(p->nickname, sizeof(p->nickname), "%s", ann->nickname);
    p->last_seen_ms = now_ms;

    size_t pc = count_peers(app);
    with_view_model(app->chat_view, ChatViewModel * m, { m->peer_count = pc; }, true);
    return p;
}

static void remove_peer(BitchatApp* app, const uint8_t peer_id[BITCHAT_PEER_ID_SIZE]) {
    PeerEntry* p = find_peer(app, peer_id);
    if(p) {
        p->used = false;
        size_t pc = count_peers(app);
        with_view_model(app->chat_view, ChatViewModel * m, { m->peer_count = pc; }, true);
    }
}

/* =========================================================================
 * Protocol TX / RX (runs strictly on worker thread)
 * ========================================================================= */

static bool worker_post_event(
    BitchatApp* app,
    WorkerEventType type,
    bool flag,
    const void* data,
    size_t len,
    uint32_t timeout) {
    if(!app || !app->evt_queue) return false;
    WorkerEvent* ev = calloc(1, sizeof(WorkerEvent));
    if(!ev) return false;
    ev->type = type;
    ev->flag = flag;
    if(data && len > 0) {
        if(len > sizeof(ev->data)) len = sizeof(ev->data);
        memcpy(ev->data, data, len);
        ev->len = len;
    }
    if(furi_message_queue_put(app->evt_queue, &ev, timeout) != FuriStatusOk) {
        free(ev);
        return false;
    }
    return true;
}

static void worker_send_packet(BitchatApp* app, const BitchatPacket* pkt) {
    if(!app->ble_profile || !bitchat_ble_is_subscribed(app->ble_profile)) return;
    uint8_t* tx_wire = malloc(BITCHAT_MAX_PACKET_WIRE);
    if(!tx_wire) return;
    size_t wlen = bitchat_packet_encode(pkt, false, tx_wire, BITCHAT_MAX_PACKET_WIRE);
    if(wlen > 0) {
        bitchat_ble_send_packet(app->ble_profile, tx_wire, wlen);
    }
    free(tx_wire);
}

static void worker_send_announce(BitchatApp* app) {
    BitchatPacket* tx_pkt = malloc(sizeof(BitchatPacket));
    if(!tx_pkt) return;
    if(bitchat_build_announce(&app->identity, app_next_tx_ts_ms(app), tx_pkt)) {
        bitchat_dedup_check_and_add(&app->dedup, tx_pkt);
        worker_send_packet(app, tx_pkt);
    }
    free(tx_pkt);
}

static void worker_send_leave(BitchatApp* app) {
    BitchatPacket* tx_pkt = malloc(sizeof(BitchatPacket));
    if(!tx_pkt) return;
    if(bitchat_build_leave(&app->identity, app_next_tx_ts_ms(app), tx_pkt)) {
        worker_send_packet(app, tx_pkt);
    }
    free(tx_pkt);
}

static NoisePeerSession*
    noise_find_session(BitchatApp* app, const uint8_t peer_id[BITCHAT_PEER_ID_SIZE]) {
    for(size_t i = 0; i < MAX_NOISE_SESSIONS; i++) {
        NoisePeerSession* s = app->noise_sessions[i];
        if(s && s->used && memcmp(s->peer_id, peer_id, BITCHAT_PEER_ID_SIZE) == 0) {
            return s;
        }
    }
    return NULL;
}

static NoisePeerSession* noise_alloc_session(
    BitchatApp* app,
    const uint8_t peer_id[BITCHAT_PEER_ID_SIZE],
    uint64_t now_ms) {
    NoisePeerSession* s = noise_find_session(app, peer_id);
    if(s) {
        s->last_activity_ms = now_ms;
        return s;
    }

    size_t empty_idx = MAX_NOISE_SESSIONS;
    size_t oldest_idx = 0;
    for(size_t i = 0; i < MAX_NOISE_SESSIONS; i++) {
        if(!app->noise_sessions[i] || !app->noise_sessions[i]->used) {
            if(empty_idx == MAX_NOISE_SESSIONS) empty_idx = i;
        } else if(
            app->noise_sessions[oldest_idx] &&
            app->noise_sessions[i]->last_activity_ms <
                app->noise_sessions[oldest_idx]->last_activity_ms) {
            oldest_idx = i;
        }
    }

    size_t idx = (empty_idx < MAX_NOISE_SESSIONS) ? empty_idx : oldest_idx;
    if(!app->noise_sessions[idx]) {
        app->noise_sessions[idx] = calloc(1, sizeof(NoisePeerSession));
        if(!app->noise_sessions[idx]) return NULL;
    } else {
        memset(app->noise_sessions[idx], 0, sizeof(NoisePeerSession));
    }

    s = app->noise_sessions[idx];
    s->used = true;
    memcpy(s->peer_id, peer_id, BITCHAT_PEER_ID_SIZE);
    s->state = NoiseSessNone;
    s->last_activity_ms = now_ms;
    return s;
}

static void noise_free_all_sessions(BitchatApp* app) {
    for(size_t i = 0; i < MAX_NOISE_SESSIONS; i++) {
        if(app->noise_sessions[i]) {
            memset(app->noise_sessions[i], 0, sizeof(NoisePeerSession));
            free(app->noise_sessions[i]);
            app->noise_sessions[i] = NULL;
        }
    }
}

static NoiseSessState
    noise_get_peer_state(const BitchatApp* app, const uint8_t peer_id[BITCHAT_PEER_ID_SIZE]) {
    for(size_t i = 0; i < MAX_NOISE_SESSIONS; i++) {
        const NoisePeerSession* s = app->noise_sessions[i];
        if(s && s->used && memcmp(s->peer_id, peer_id, BITCHAT_PEER_ID_SIZE) == 0) {
            return s->state;
        }
    }
    return NoiseSessNone;
}

static void sync_dm_target_to_view(BitchatApp* app) {
    NoiseSessState st = app->dm_active ? noise_get_peer_state(app, app->dm_peer_id) :
                                         NoiseSessNone;
    with_view_model(
        app->chat_view,
        ChatViewModel * m,
        {
            m->dm_active = app->dm_active;
            snprintf(m->dm_nick, sizeof(m->dm_nick), "%s", app->dm_peer_nick);
            m->dm_sess_state = st;
        },
        true);
}

static void format_peer_name(
    BitchatApp* app,
    const uint8_t peer_id[BITCHAT_PEER_ID_SIZE],
    char* out,
    size_t out_cap) {
    PeerEntry* p = find_peer(app, peer_id);
    if(p && p->nickname[0] != '\0') {
        snprintf(out, out_cap, "%s", p->nickname);
    } else {
        snprintf(out, out_cap, "%02x%02x", peer_id[0], peer_id[1]);
    }
}

static void
    worker_send_encrypted_dm_now(BitchatApp* app, NoisePeerSession* sess, const char* text) {
    if(!sess || sess->state != NoiseSessEstablished || !text || text[0] == '\0') return;

    uint8_t* pt_buf = malloc(BITCHAT_MAX_PAYLOAD);
    uint8_t* ct_buf = malloc(BITCHAT_MAX_PAYLOAD);
    BitchatPacket* tx_pkt = malloc(sizeof(BitchatPacket));
    if(!pt_buf || !ct_buf || !tx_pkt) {
        free(pt_buf);
        free(ct_buf);
        free(tx_pkt);
        return;
    }

    uint8_t rnd[4];
    furi_hal_random_fill_buf(rnd, sizeof(rnd));
    char msg_id[16];
    snprintf(msg_id, sizeof(msg_id), "%02x%02x%02x%02x", rnd[0], rnd[1], rnd[2], rnd[3]);

    size_t pt_len = bitchat_private_msg_encode(msg_id, text, pt_buf, BITCHAT_MAX_PAYLOAD);
    size_t ct_len = 0;
    bool enc_ok = false;
    if(pt_len > 0) {
        BitchatFalHandle fal;
        if(bitchat_fal_open(
               &fal,
               BITCHAT_CRYPTO_PLUGIN_PATH,
               BITCHAT_CRYPTO_PLUGIN_ID,
               BITCHAT_CRYPTO_PLUGIN_API,
               sizeof(BitchatCryptoApi))) {
            const BitchatCryptoApi* crypto = (const BitchatCryptoApi*)fal.api;
            enc_ok = crypto->noise_cipher_encrypt(
                &sess->send_cipher, NULL, 0, pt_buf, pt_len, ct_buf, BITCHAT_MAX_PAYLOAD, &ct_len);
            bitchat_fal_close(&fal);
        }
    }

    if(enc_ok &&
       bitchat_build_noise_encrypted(
           &app->identity, sess->peer_id, app_next_tx_ts_ms(app), ct_buf, ct_len, tx_pkt)) {
        bitchat_dedup_check_and_add(&app->dedup, tx_pkt);
        worker_send_packet(app, tx_pkt);
        chat_push_msg_ex(app, app->identity.nickname, text, true, false, true);
    }

    free(pt_buf);
    free(ct_buf);
    free(tx_pkt);
}

static void worker_send_message(BitchatApp* app, const char* text) {
    if(!text || text[0] == '\0') return;

    if(!app->dm_active) {
        BitchatPacket* tx_pkt = malloc(sizeof(BitchatPacket));
        if(!tx_pkt) return;
        if(bitchat_build_message(&app->identity, app_next_tx_ts_ms(app), text, tx_pkt)) {
            bitchat_dedup_check_and_add(&app->dedup, tx_pkt);
            worker_send_packet(app, tx_pkt);
            chat_push_msg(app, app->identity.nickname, text, true, false);
        }
        free(tx_pkt);
        return;
    }

    uint64_t now_ms = app_now_ms(app);
    NoisePeerSession* sess = noise_alloc_session(app, app->dm_peer_id, now_ms);
    if(!sess) return;
    if(sess->state == NoiseSessEstablished) {
        worker_send_encrypted_dm_now(app, sess, text);
        return;
    }

    /* Queue DM and initiate Noise XX handshake if not already in progress */
    size_t tlen = strlen(text);
    if(tlen > MAX_MSG_TEXT) tlen = MAX_MSG_TEXT;
    memcpy(sess->pending_dm, text, tlen);
    sess->pending_dm[tlen] = '\0';
    sess->has_pending_dm = true;

    if(sess->state == NoiseSessNone) {
        uint8_t hs_buf[160];
        uint8_t e_rng[X25519_KEY_SIZE];
        furi_hal_random_fill_buf(e_rng, sizeof(e_rng));

        size_t m1_len = 0;
        bool ok = false;
        BitchatFalHandle fal;
        if(bitchat_fal_open(
               &fal,
               BITCHAT_CRYPTO_PLUGIN_PATH,
               BITCHAT_CRYPTO_PLUGIN_ID,
               BITCHAT_CRYPTO_PLUGIN_API,
               sizeof(BitchatCryptoApi))) {
            const BitchatCryptoApi* crypto = (const BitchatCryptoApi*)fal.api;
            crypto->noise_hs_init(
                &sess->hs, BcNoiseRoleInitiator, app->identity.noise_priv, app->identity.noise_pub);
            ok = crypto->noise_hs_write_msg(
                &sess->hs, e_rng, NULL, 0, hs_buf, sizeof(hs_buf), &m1_len);
            bitchat_fal_close(&fal);
        }
        memset(e_rng, 0, sizeof(e_rng));

        if(ok) {
            BitchatPacket* tx_pkt = malloc(sizeof(BitchatPacket));
            if(tx_pkt) {
                if(bitchat_build_noise_handshake(
                       &app->identity,
                       sess->peer_id,
                       app_next_tx_ts_ms(app),
                       hs_buf,
                       m1_len,
                       tx_pkt)) {
                    sess->state = NoiseSessHandshaking;
                    bitchat_dedup_check_and_add(&app->dedup, tx_pkt);
                    worker_send_packet(app, tx_pkt);
                    sync_dm_target_to_view(app);
                    char sys[48];
                    snprintf(sys, sizeof(sys), "Handshaking @%.20s...", app->dm_peer_nick);
                    chat_push_msg(app, "*", sys, false, true);
                }
                free(tx_pkt);
            }
        }
    }
}

static void worker_handle_noise_handshake(BitchatApp* app, const BitchatPacket* pkt) {
    if(!pkt->has_recipient ||
       memcmp(pkt->recipient_id, app->identity.peer_id, BITCHAT_PEER_ID_SIZE) != 0) {
        return;
    }

    uint64_t now_ms = app_now_ms(app);
    NoisePeerSession* sess = noise_alloc_session(app, pkt->sender_id, now_ms);
    if(!sess) return;

    uint8_t* pt_buf = malloc(BITCHAT_MAX_PAYLOAD);
    if(!pt_buf) return;

    BitchatFalHandle fal;
    if(!bitchat_fal_open(
           &fal,
           BITCHAT_CRYPTO_PLUGIN_PATH,
           BITCHAT_CRYPTO_PLUGIN_ID,
           BITCHAT_CRYPTO_PLUGIN_API,
           sizeof(BitchatCryptoApi))) {
        free(pt_buf);
        return;
    }
    const BitchatCryptoApi* crypto = (const BitchatCryptoApi*)fal.api;

    uint8_t hs_buf[160];
    size_t dummy_plen = 0;
    bool send_pending = false;

    /* A fresh 32-byte Msg 1 (-> e) from a peer starts/restarts a responder handshake */
    if(pkt->payload_len == X25519_KEY_SIZE &&
       (sess->state != NoiseSessHandshaking || sess->hs.step == 0 ||
        (sess->hs.role == BcNoiseRoleInitiator &&
         memcmp(pkt->sender_id, app->identity.peer_id, BITCHAT_PEER_ID_SIZE) < 0))) {
        memset(&sess->hs, 0, sizeof(sess->hs));
        memset(&sess->send_cipher, 0, sizeof(sess->send_cipher));
        memset(&sess->recv_cipher, 0, sizeof(sess->recv_cipher));
        crypto->noise_hs_init(
            &sess->hs, BcNoiseRoleResponder, app->identity.noise_priv, app->identity.noise_pub);
        sess->state = NoiseSessHandshaking;

        if(!crypto->noise_hs_read_msg(
               &sess->hs,
               pkt->payload,
               pkt->payload_len,
               pt_buf,
               BITCHAT_MAX_PAYLOAD,
               &dummy_plen)) {
            memset(&sess->hs, 0, sizeof(sess->hs));
            sess->state = NoiseSessNone;
            bitchat_fal_close(&fal);
            free(pt_buf);
            sync_dm_target_to_view(app);
            return;
        }

        uint8_t e_rng[X25519_KEY_SIZE];
        furi_hal_random_fill_buf(e_rng, sizeof(e_rng));
        size_t m2_len = 0;
        bool ok =
            crypto->noise_hs_write_msg(&sess->hs, e_rng, NULL, 0, hs_buf, sizeof(hs_buf), &m2_len);
        memset(e_rng, 0, sizeof(e_rng));
        bitchat_fal_close(&fal);
        free(pt_buf);
        if(ok) {
            BitchatPacket* tx_pkt = malloc(sizeof(BitchatPacket));
            if(tx_pkt) {
                if(bitchat_build_noise_handshake(
                       &app->identity,
                       sess->peer_id,
                       app_next_tx_ts_ms(app),
                       hs_buf,
                       m2_len,
                       tx_pkt)) {
                    bitchat_dedup_check_and_add(&app->dedup, tx_pkt);
                    worker_send_packet(app, tx_pkt);
                }
                free(tx_pkt);
            }
        }
        sync_dm_target_to_view(app);
        return;
    }

    if(sess->state != NoiseSessHandshaking) {
        bitchat_fal_close(&fal);
        free(pt_buf);
        return;
    }

    if(sess->hs.role == BcNoiseRoleInitiator && sess->hs.step == 1) {
        /* Read Msg 2 (<- e, ee, s, es), write Msg 3 (-> s, se), split transport ciphers */
        if(!crypto->noise_hs_read_msg(
               &sess->hs,
               pkt->payload,
               pkt->payload_len,
               pt_buf,
               BITCHAT_MAX_PAYLOAD,
               &dummy_plen)) {
            memset(&sess->hs, 0, sizeof(sess->hs));
            sess->state = NoiseSessNone;
            bitchat_fal_close(&fal);
            free(pt_buf);
            sync_dm_target_to_view(app);
            return;
        }
        size_t m3_len = 0;
        if(!crypto->noise_hs_write_msg(&sess->hs, NULL, NULL, 0, hs_buf, sizeof(hs_buf), &m3_len)) {
            memset(&sess->hs, 0, sizeof(sess->hs));
            sess->state = NoiseSessNone;
            bitchat_fal_close(&fal);
            free(pt_buf);
            sync_dm_target_to_view(app);
            return;
        }
        bool split_ok =
            crypto->noise_hs_split(&sess->hs, &sess->send_cipher, &sess->recv_cipher, true);
        bitchat_fal_close(&fal);
        free(pt_buf);

        BitchatPacket* tx_pkt = malloc(sizeof(BitchatPacket));
        if(tx_pkt) {
            if(bitchat_build_noise_handshake(
                   &app->identity, sess->peer_id, app_next_tx_ts_ms(app), hs_buf, m3_len, tx_pkt)) {
                bitchat_dedup_check_and_add(&app->dedup, tx_pkt);
                worker_send_packet(app, tx_pkt);
            }
            free(tx_pkt);
        }
        if(split_ok) {
            sess->state = NoiseSessEstablished;
            sync_dm_target_to_view(app);
            send_pending = sess->has_pending_dm;
        }
    } else if(sess->hs.role == BcNoiseRoleResponder && sess->hs.step == 2) {
        /* Read Msg 3 (-> s, se), split transport ciphers */
        if(!crypto->noise_hs_read_msg(
               &sess->hs,
               pkt->payload,
               pkt->payload_len,
               pt_buf,
               BITCHAT_MAX_PAYLOAD,
               &dummy_plen)) {
            memset(&sess->hs, 0, sizeof(sess->hs));
            sess->state = NoiseSessNone;
            bitchat_fal_close(&fal);
            free(pt_buf);
            sync_dm_target_to_view(app);
            return;
        }
        bool split_ok =
            crypto->noise_hs_split(&sess->hs, &sess->send_cipher, &sess->recv_cipher, true);
        bitchat_fal_close(&fal);
        free(pt_buf);
        if(split_ok) {
            sess->state = NoiseSessEstablished;
            sync_dm_target_to_view(app);
            send_pending = sess->has_pending_dm;
        }
    } else {
        bitchat_fal_close(&fal);
        free(pt_buf);
    }

    if(send_pending) {
        sess->has_pending_dm = false;
        worker_send_encrypted_dm_now(app, sess, sess->pending_dm);
        sess->pending_dm[0] = '\0';
    }
}

static void worker_handle_noise_encrypted(BitchatApp* app, const BitchatPacket* pkt) {
    if(!pkt->has_recipient ||
       memcmp(pkt->recipient_id, app->identity.peer_id, BITCHAT_PEER_ID_SIZE) != 0) {
        return;
    }

    NoisePeerSession* sess = noise_find_session(app, pkt->sender_id);
    if(!sess || sess->state != NoiseSessEstablished) return;

    uint8_t* pt_buf = malloc(BITCHAT_MAX_PAYLOAD);
    if(!pt_buf) return;

    BitchatFalHandle fal;
    if(!bitchat_fal_open(
           &fal,
           BITCHAT_CRYPTO_PLUGIN_PATH,
           BITCHAT_CRYPTO_PLUGIN_ID,
           BITCHAT_CRYPTO_PLUGIN_API,
           sizeof(BitchatCryptoApi))) {
        free(pt_buf);
        return;
    }
    const BitchatCryptoApi* crypto = (const BitchatCryptoApi*)fal.api;

    size_t pt_len = 0;
    if(!crypto->noise_cipher_decrypt(
           &sess->recv_cipher,
           NULL,
           0,
           pkt->payload,
           pkt->payload_len,
           pt_buf,
           BITCHAT_MAX_PAYLOAD,
           &pt_len)) {
        bitchat_fal_close(&fal);
        free(pt_buf);
        return;
    }
    sess->last_activity_ms = app_now_ms(app);

    bool send_ack = false;
    uint8_t* ct_buf = NULL;
    size_t ack_ct_len = 0;

    if(pt_len >= 2 && pt_buf[0] == BITCHAT_NOISE_PAYLOAD_PRIVATE_MSG) {
        char msg_id[48];
        char content[MAX_MSG_TEXT + 1];
        if(bitchat_private_msg_decode(
               pt_buf, pt_len, msg_id, sizeof(msg_id), content, sizeof(content))) {
            bitchat_utf8_sanitize_inplace(content);
            char sender_name[BITCHAT_MAX_NICKNAME + 1];
            format_peer_name(app, pkt->sender_id, sender_name, sizeof(sender_name));
            chat_push_msg_ex(app, sender_name, content, false, false, true);
            app_trigger_alert(app);

            /* Send encrypted delivery ACK (NoisePayloadType.delivered = 0x03) */
            size_t ack_pt_len =
                bitchat_delivered_receipt_encode(msg_id, pt_buf, BITCHAT_MAX_PAYLOAD);
            ct_buf = malloc(BITCHAT_MAX_PAYLOAD);
            if(ack_pt_len > 0 && ct_buf &&
               crypto->noise_cipher_encrypt(
                   &sess->send_cipher,
                   NULL,
                   0,
                   pt_buf,
                   ack_pt_len,
                   ct_buf,
                   BITCHAT_MAX_PAYLOAD,
                   &ack_ct_len)) {
                send_ack = true;
            }
        }
    }

    bitchat_fal_close(&fal);
    free(pt_buf);

    if(send_ack && ct_buf) {
        BitchatPacket* tx_pkt = malloc(sizeof(BitchatPacket));
        if(tx_pkt) {
            if(bitchat_build_noise_encrypted(
                   &app->identity,
                   sess->peer_id,
                   app_next_tx_ts_ms(app),
                   ct_buf,
                   ack_ct_len,
                   tx_pkt)) {
                bitchat_dedup_check_and_add(&app->dedup, tx_pkt);
                worker_send_packet(app, tx_pkt);
            }
            free(tx_pkt);
        }
    }
    free(ct_buf);
}

static void worker_handle_nonfrag_packet(BitchatApp* app, const BitchatPacket* pkt) {
    /* Ignore own echoed packets */
    if(memcmp(pkt->sender_id, app->identity.peer_id, BITCHAT_PEER_ID_SIZE) == 0) return;

    /* Observe peer clock for RTC drift compensation (Flipper RTC is local time, e.g. UTC+1) */
    bool need_reannounce = false;
    uint32_t rtc = furi_hal_rtc_get_timestamp();
    if(bitchat_clock_observe_peer_ts(rtc, pkt->timestamp_ms, &app->clock_offset_ms)) {
        app->clock_synced = true;
        app->last_tx_ts_ms = 0;
        config_save(app);
        with_view_model(app->chat_view, ChatViewModel * m, { m->clock_synced = true; }, true);
        need_reannounce = true;
    }

    if(!bitchat_dedup_check_and_add(&app->dedup, pkt)) return;

    if(pkt->type == BITCHAT_TYPE_ANNOUNCE) {
        BitchatAnnounce ann;
        if(bitchat_announce_decode(pkt->payload, pkt->payload_len, &ann)) {
            bool sig_ok = !pkt->has_signature || bitchat_packet_verify(pkt, ann.sign_pub);
            if(sig_ok) {
                bool is_new = (find_peer(app, pkt->sender_id) == NULL);
                upsert_peer(app, pkt->sender_id, &ann, app_now_ms(app));
                if(is_new) {
                    char sys[48];
                    snprintf(sys, sizeof(sys), "%s joined", ann.nickname);
                    chat_push_msg(app, "*", sys, false, true);
                    need_reannounce = true;
                }
            }
        }
    } else if(pkt->type == BITCHAT_TYPE_MESSAGE) {
        /* Only show public broadcast messages (no specific recipient, or broadcast 0xFF..) */
        bool is_broadcast = !pkt->has_recipient;
        if(pkt->has_recipient) {
            is_broadcast = true;
            for(int i = 0; i < BITCHAT_PEER_ID_SIZE; i++) {
                if(pkt->recipient_id[i] != 0xFF) {
                    is_broadcast = false;
                    break;
                }
            }
        }
        if(!is_broadcast || pkt->is_compressed || pkt->payload_len == 0) return;

        PeerEntry* p = find_peer(app, pkt->sender_id);
        if(p && pkt->has_signature && !bitchat_packet_verify(pkt, p->sign_pub)) {
            FURI_LOG_W(TAG, "Dropped MESSAGE with invalid signature");
            return;
        }

        char sender_name[BITCHAT_MAX_NICKNAME + 1];
        if(p) {
            snprintf(sender_name, sizeof(sender_name), "%s", p->nickname);
        } else {
            snprintf(
                sender_name, sizeof(sender_name), "%02x%02x", pkt->sender_id[0], pkt->sender_id[1]);
        }

        char text[MAX_MSG_TEXT + 1];
        size_t raw_copy = (pkt->payload_len < MAX_MSG_TEXT) ? pkt->payload_len : MAX_MSG_TEXT;
        /* Avoid splitting a multi-byte UTF-8 sequence if payload_len > MAX_MSG_TEXT */
        if(pkt->payload_len > MAX_MSG_TEXT) {
            while(raw_copy > 0 && ((pkt->payload[raw_copy] & 0xC0u) == 0x80u)) {
                raw_copy--;
            }
        }
        memcpy(text, pkt->payload, raw_copy);
        text[raw_copy] = '\0';
        bitchat_utf8_sanitize_inplace(text);

        chat_push_msg(app, sender_name, text, false, false);
        app_trigger_alert(app);
    } else if(pkt->type == BITCHAT_TYPE_NOISE_HANDSHAKE) {
        worker_handle_noise_handshake(app, pkt);
    } else if(pkt->type == BITCHAT_TYPE_NOISE_ENCRYPTED) {
        worker_handle_noise_encrypted(app, pkt);
    } else if(pkt->type == BITCHAT_TYPE_LEAVE) {
        PeerEntry* p = find_peer(app, pkt->sender_id);
        if(p) {
            char sys[48];
            snprintf(sys, sizeof(sys), "%s left", p->nickname);
            remove_peer(app, pkt->sender_id);
            chat_push_msg(app, "*", sys, false, true);
        }
    }

    if(need_reannounce) {
        worker_send_announce(app);
    }
}

static void worker_handle_decoded_packet(BitchatApp* app, const BitchatPacket* pkt) {
    if(memcmp(pkt->sender_id, app->identity.peer_id, BITCHAT_PEER_ID_SIZE) == 0) return;

    if(pkt->type == BITCHAT_TYPE_FRAGMENT) {
        uint8_t* reassembled = malloc(BITCHAT_FRAG_MAX_BUF);
        if(!reassembled) return;
        size_t rlen = 0;
        if(bitchat_frag_feed(
               &app->frag_tbl, pkt, app_now_ms(app), reassembled, BITCHAT_FRAG_MAX_BUF, &rlen)) {
            BitchatPacket* inner = malloc(sizeof(BitchatPacket));
            if(inner) {
                if(bitchat_packet_decode(reassembled, rlen, inner) &&
                   inner->type != BITCHAT_TYPE_FRAGMENT) {
                    worker_handle_nonfrag_packet(app, inner);
                }
                free(inner);
            }
        }
        free(reassembled);
        return;
    }

    worker_handle_nonfrag_packet(app, pkt);
}

/* =========================================================================
 * External Keyboard Hardware (I2C CardKB 0x5F + GPIO UART 115200 8N1)
 * ========================================================================= */

static void
    uart_rx_isr_cb(FuriHalSerialHandle* handle, FuriHalSerialRxEvent event, void* context) {
    BitchatApp* app = (BitchatApp*)context;
    if(event == FuriHalSerialRxEventData) {
        while(furi_hal_serial_async_rx_available(handle)) {
            uint8_t b = furi_hal_serial_async_rx(handle);
            uint8_t next = (uint8_t)((app->uart_head + 1) % UART_RING_SIZE);
            if(next != app->uart_tail) {
                app->uart_ring[app->uart_head] = b;
                app->uart_head = next;
            }
        }
    }
}

static void ext_kbd_init(BitchatApp* app) {
    bitchat_kbd_init(&app->kbd_state);
    app->cardkb_present = false;
    app->cardkb_next_probe_tick = 0;
    app->uart_head = 0;
    app->uart_tail = 0;
    app->serial = NULL;

    /* Acquire GPIO UART (pins 13/14, FuriHalSerialIdUsart) if free */
    if(!furi_hal_serial_control_is_busy(FuriHalSerialIdUsart)) {
        app->serial = furi_hal_serial_control_acquire(FuriHalSerialIdUsart);
        if(app->serial) {
            furi_hal_serial_init(app->serial, 115200);
            furi_hal_serial_async_rx_start(app->serial, uart_rx_isr_cb, app, false);
            FURI_LOG_I(TAG, "GPIO UART keyboard listener active (115200 8N1)");
        }
    }
}

static void ext_kbd_deinit(BitchatApp* app) {
    if(app->serial) {
        furi_hal_serial_async_rx_stop(app->serial);
        furi_hal_serial_deinit(app->serial);
        furi_hal_serial_control_release(app->serial);
        app->serial = NULL;
    }
}

static void handle_kbd_event(BitchatApp* app, BitchatKbdEvent ev, const char* submitted) {
    if(ev == BitchatKbdEventNone) return;

    if(ev == BitchatKbdEventChanged || ev == BitchatKbdEventCleared) {
        with_view_model(
            app->chat_view,
            ChatViewModel * m,
            { memcpy(m->compose, app->kbd_state.buf, sizeof(m->compose)); },
            true);
    } else if(ev == BitchatKbdEventSubmit) {
        with_view_model(
            app->chat_view,
            ChatViewModel * m,
            {
                m->compose[0] = '\0';
                m->scroll_offset = 0;
            },
            true);
        worker_send_message(app, submitted);
    } else if(ev == BitchatKbdEventScrollUp) {
        with_view_model(
            app->chat_view,
            ChatViewModel * m,
            {
                if(m->msg_count > 1 && m->scroll_offset + 1 < m->msg_count) m->scroll_offset++;
            },
            true);
    } else if(ev == BitchatKbdEventScrollDown) {
        with_view_model(
            app->chat_view,
            ChatViewModel * m,
            {
                if(m->scroll_offset > 0) m->scroll_offset--;
            },
            true);
    } else if(ev == BitchatKbdEventPresetPrev) {
        with_view_model(
            app->chat_view,
            ChatViewModel * m,
            {
                if(m->preset_count > 0) {
                    m->preset_idx = (m->preset_idx == 0) ? (m->preset_count - 1) :
                                                           (m->preset_idx - 1);
                    snprintf(
                        m->active_preset,
                        sizeof(m->active_preset),
                        "%s",
                        app->presets.items[m->preset_idx]);
                }
            },
            true);
    } else if(ev == BitchatKbdEventPresetNext) {
        with_view_model(
            app->chat_view,
            ChatViewModel * m,
            {
                if(m->preset_count > 0) {
                    m->preset_idx = (m->preset_idx + 1) % m->preset_count;
                    snprintf(
                        m->active_preset,
                        sizeof(m->active_preset),
                        "%s",
                        app->presets.items[m->preset_idx]);
                }
            },
            true);
    }
}

static void ext_kbd_poll(BitchatApp* app) {
    uint32_t now = furi_get_tick();

    /* 1. Poll I2C CardKB (0x5F on external I2C, C0/C1) with 2 s backoff when absent */
    if(app->cardkb_present || now >= app->cardkb_next_probe_tick) {
        furi_hal_i2c_acquire(&furi_hal_i2c_handle_external);
        if(!app->cardkb_present) {
            app->cardkb_present = furi_hal_i2c_is_device_ready(
                &furi_hal_i2c_handle_external, BITCHAT_CARDKB_I2C_ADDR_8BIT, 5);
            if(!app->cardkb_present) {
                app->cardkb_next_probe_tick = now + furi_ms_to_ticks(2000);
            }
        }
        if(app->cardkb_present) {
            uint8_t key = 0;
            if(furi_hal_i2c_rx(
                   &furi_hal_i2c_handle_external, BITCHAT_CARDKB_I2C_ADDR_8BIT, &key, 1, 5)) {
                if(key != 0) {
                    BitchatKbdEvent ev = bitchat_kbd_feed_cardkb(
                        &app->kbd_state, key, app->kbd_submit, sizeof(app->kbd_submit));
                    furi_hal_i2c_release(&furi_hal_i2c_handle_external);
                    handle_kbd_event(app, ev, app->kbd_submit);
                    goto poll_uart;
                }
            } else {
                app->cardkb_present = false;
                app->cardkb_next_probe_tick = now + furi_ms_to_ticks(2000);
            }
        }
        furi_hal_i2c_release(&furi_hal_i2c_handle_external);
    }

poll_uart:
    /* 2. Drain GPIO UART RX ring buffer */
    while(app->uart_tail != app->uart_head) {
        uint8_t b = app->uart_ring[app->uart_tail];
        app->uart_tail = (uint8_t)((app->uart_tail + 1) % UART_RING_SIZE);
        if(b == 0x1B) app->uart_esc_tick = now;
        BitchatKbdEvent ev =
            bitchat_kbd_feed_uart(&app->kbd_state, b, app->kbd_submit, sizeof(app->kbd_submit));
        handle_kbd_event(app, ev, app->kbd_submit);
    }
    if(app->kbd_state.esc_state == BitchatEscSeen &&
       (now - app->uart_esc_tick) > furi_ms_to_ticks(80)) {
        BitchatKbdEvent ev = bitchat_kbd_uart_esc_timeout(&app->kbd_state);
        handle_kbd_event(app, ev, app->kbd_submit);
    }
}

/* =========================================================================
 * Worker Thread
 * ========================================================================= */

static void worker_on_stream_frame(const uint8_t* frame, size_t frame_len, void* ctx) {
    BitchatApp* app = (BitchatApp*)ctx;
    BitchatPacket* rx_pkt = malloc(sizeof(BitchatPacket));
    if(!rx_pkt) return;
    if(bitchat_packet_decode(frame, frame_len, rx_pkt)) {
        worker_handle_decoded_packet(app, rx_pkt);
    }
    free(rx_pkt);
}

static int32_t bitchat_worker_thread(void* context) {
    BitchatApp* app = (BitchatApp*)context;
    uint32_t last_announce_tick = 0;
    bitchat_stream_init(&app->rx_stream);

    while(true) {
        WorkerEvent* ev = NULL;
        FuriStatus st = furi_message_queue_get(app->evt_queue, &ev, furi_ms_to_ticks(40));
        if(st == FuriStatusOk && ev) {
            bool stop = false;
            if(ev->type == WorkerEvStop) {
                worker_send_leave(app);
                stop = true;
            } else if(ev->type == WorkerEvBleRx) {
                bitchat_stream_feed(
                    &app->rx_stream,
                    ev->data,
                    ev->len,
                    app_now_ms(app),
                    worker_on_stream_frame,
                    app);
            } else if(ev->type == WorkerEvBleSub) {
                bitchat_stream_reset(&app->rx_stream);
                with_view_model(
                    app->chat_view, ChatViewModel * m, { m->ble_subscribed = ev->flag; }, true);
                if(ev->flag) {
                    worker_send_announce(app);
                    last_announce_tick = furi_get_tick();
                }
            } else if(ev->type == WorkerEvSendText) {
                ev->data[sizeof(ev->data) - 1] = '\0';
                bitchat_kbd_clear(&app->kbd_state);
                worker_send_message(app, (const char*)ev->data);
            } else if(ev->type == WorkerEvAnnounceNow) {
                worker_send_announce(app);
                last_announce_tick = furi_get_tick();
            } else if(ev->type == WorkerEvSaveConfig) {
                config_save(app);
                worker_send_announce(app);
                last_announce_tick = furi_get_tick();
            } else if(ev->type == WorkerEvSetTarget) {
                if(ev->flag && ev->len >= BITCHAT_PEER_ID_SIZE) {
                    app->dm_active = true;
                    memcpy(app->dm_peer_id, ev->data, BITCHAT_PEER_ID_SIZE);
                    format_peer_name(
                        app, app->dm_peer_id, app->dm_peer_nick, sizeof(app->dm_peer_nick));
                } else {
                    app->dm_active = false;
                    app->dm_peer_nick[0] = '\0';
                }
                sync_dm_target_to_view(app);
            } else if(ev->type == WorkerEvSetNickname) {
                ev->data[sizeof(ev->data) - 1] = '\0';
                size_t l = strlen((const char*)ev->data);
                if(l > BITCHAT_MAX_NICKNAME) l = BITCHAT_MAX_NICKNAME;
                if(l > 0) {
                    memcpy(app->identity.nickname, ev->data, l);
                    app->identity.nickname[l] = '\0';
                    with_view_model(
                        app->chat_view,
                        ChatViewModel * m,
                        {
                            snprintf(
                                m->self_nick, sizeof(m->self_nick), "%s", app->identity.nickname);
                        },
                        true);
                    config_save(app);
                    worker_send_announce(app);
                    last_announce_tick = furi_get_tick();
                }
            }
            free(ev);
            if(stop) break;
        }

        ext_kbd_poll(app);

        uint32_t now = furi_get_tick();
        if(app->ble_profile && bitchat_ble_is_subscribed(app->ble_profile) &&
           (now - last_announce_tick) >= furi_ms_to_ticks(15000)) {
            worker_send_announce(app);
            last_announce_tick = now;
        }
    }

    return 0;
}

/* =========================================================================
 * BLE Callbacks (called from BLE HCI / BT service threads)
 * ========================================================================= */

static void on_ble_rx(const uint8_t* data, size_t len, void* context) {
    BitchatApp* app = (BitchatApp*)context;
    if(!data || len == 0 || len > BITCHAT_BLE_CHAR_MAX_LEN) return;
    worker_post_event(app, WorkerEvBleRx, false, data, len, 0);
}

static void on_ble_subscribe(bool subscribed, void* context) {
    BitchatApp* app = (BitchatApp*)context;
    worker_post_event(app, WorkerEvBleSub, subscribed, NULL, 0, 0);
}

static void on_bt_status_changed(BtStatus status, void* context) {
    BitchatApp* app = (BitchatApp*)context;
    bool conn = (status == BtStatusConnected);
    with_view_model(
        app->chat_view,
        ChatViewModel * m,
        {
            m->bt_status = status;
            m->bt_connected = conn;
            if(!conn) m->ble_subscribed = false;
        },
        true);
}

/* =========================================================================
 * 128x64 GUI Drawing & Input
 * ========================================================================= */

/* =========================================================================
 * UTF-8 Diacritic Rendering for Flipper Stock FontSecondary
 *
 * Flipper's FontSecondary (u8g2_font_haxrcorp4089_tr) is restricted to
 * ASCII 0x20..0x7E. We draw ASCII glyphs natively with canvas_draw_glyph()
 * and overlay crisp 1-2 px diacritics (ring, umlaut, acute, slash, etc.)
 * above/across the base letter so Swedish/Nordic/Latin-1 text renders
 * cleanly on the 128x64 monochrome LCD.
 * ========================================================================= */

static inline void draw_dot_clipped(Canvas* canvas, int32_t x, int32_t y, int32_t min_y) {
    if(x >= 0 && x < 128 && y >= min_y && y < 64) {
        canvas_draw_dot(canvas, x, y);
    }
}

static void bitchat_draw_diacritic(
    Canvas* canvas,
    int32_t x,
    int32_t y,
    int32_t w,
    BitchatDiacritic d,
    bool is_upper,
    int32_t min_y) {
    if(d == BitchatDiacriticNone) return;

    /* FontSecondary ink height: uppercase ~7px (y-6..y), lowercase ~5px (y-4..y). */
    int32_t top_y = is_upper ? (y - 6) : (y - 4);
    int32_t cx = x + ((w > 1) ? ((w - 1) / 2) : 0);

    switch(d) {
    case BitchatDiacriticUmlaut: {
        int32_t dy = top_y - 2;
        if(w >= 5) {
            draw_dot_clipped(canvas, cx - 1, dy, min_y);
            draw_dot_clipped(canvas, cx + 1, dy, min_y);
        } else {
            draw_dot_clipped(canvas, x, dy, min_y);
            draw_dot_clipped(canvas, x + 2, dy, min_y);
        }
        break;
    }
    case BitchatDiacriticRing: {
        if(!is_upper) {
            /* Crisp 3x3 diamond ring above lowercase 'a' (y-8..y-6, 1px gap at y-5) */
            draw_dot_clipped(canvas, cx, top_y - 4, min_y);
            draw_dot_clipped(canvas, cx - 1, top_y - 3, min_y);
            draw_dot_clipped(canvas, cx + 1, top_y - 3, min_y);
            draw_dot_clipped(canvas, cx, top_y - 2, min_y);
        } else {
            /* Compact 3x2 ring above uppercase 'A' (y-9..y-8, 1px gap at y-7) */
            draw_dot_clipped(canvas, cx, top_y - 3, min_y);
            draw_dot_clipped(canvas, cx - 1, top_y - 2, min_y);
            draw_dot_clipped(canvas, cx + 1, top_y - 2, min_y);
            if(top_y - 3 < min_y) {
                /* Tight vertical space (e.g. compose bar): ensure ring center is visible */
                draw_dot_clipped(canvas, cx, top_y - 2, min_y);
            }
        }
        break;
    }
    case BitchatDiacriticAcute:
        draw_dot_clipped(canvas, cx, top_y - 2, min_y);
        draw_dot_clipped(canvas, cx + 1, top_y - 3, min_y);
        break;
    case BitchatDiacriticGrave:
        draw_dot_clipped(canvas, cx, top_y - 2, min_y);
        draw_dot_clipped(canvas, cx - 1, top_y - 3, min_y);
        break;
    case BitchatDiacriticCircumflex:
        draw_dot_clipped(canvas, cx - 1, top_y - 2, min_y);
        draw_dot_clipped(canvas, cx, top_y - 3, min_y);
        draw_dot_clipped(canvas, cx + 1, top_y - 2, min_y);
        break;
    case BitchatDiacriticTilde:
        draw_dot_clipped(canvas, cx - 1, top_y - 2, min_y);
        draw_dot_clipped(canvas, cx, top_y - 3, min_y);
        draw_dot_clipped(canvas, cx + 1, top_y - 2, min_y);
        draw_dot_clipped(canvas, cx + 2, top_y - 3, min_y);
        break;
    case BitchatDiacriticSlash: {
        int32_t x1 = x + ((w >= 2) ? (w - 2) : 0);
        if(top_y >= min_y) {
            canvas_draw_line(canvas, x, y, x1, top_y);
        }
        break;
    }
    case BitchatDiacriticCedilla:
        draw_dot_clipped(canvas, cx, y + 1, min_y);
        draw_dot_clipped(canvas, cx - 1, y + 2, min_y);
        break;
    default:
        break;
    }
}

static int32_t bitchat_utf8_cp_width(Canvas* canvas, uint32_t cp) {
    BitchatGlyphDecomp d;
    if(bitchat_utf8_decompose(cp, &d)) {
        if(d.multi) {
            int32_t sum = 0;
            for(const char* p = d.multi; *p; p++) {
                sum += (int32_t)canvas_glyph_width(canvas, (uint16_t)(uint8_t)*p);
            }
            return sum;
        }
        return (int32_t)canvas_glyph_width(canvas, (uint16_t)(uint8_t)d.base);
    }
    return (int32_t)canvas_glyph_width(canvas, (uint16_t)'?');
}

static int32_t
    bitchat_draw_utf8_cp(Canvas* canvas, int32_t x, int32_t y, int32_t min_y, uint32_t cp) {
    BitchatGlyphDecomp d;
    if(bitchat_utf8_decompose(cp, &d)) {
        if(d.multi) {
            int32_t adv = 0;
            for(const char* p = d.multi; *p; p++) {
                uint16_t ch = (uint16_t)(uint8_t)*p;
                canvas_draw_glyph(canvas, x + adv, y, ch);
                adv += (int32_t)canvas_glyph_width(canvas, ch);
            }
            return adv;
        }
        uint16_t ch = (uint16_t)(uint8_t)d.base;
        int32_t w = (int32_t)canvas_glyph_width(canvas, ch);
        canvas_draw_glyph(canvas, x, y, ch);
        if(d.diacritic != BitchatDiacriticNone) {
            bitchat_draw_diacritic(canvas, x, y, w, d.diacritic, d.is_upper, min_y);
        }
        return w;
    }
    int32_t w = (int32_t)canvas_glyph_width(canvas, (uint16_t)'?');
    canvas_draw_glyph(canvas, x, y, (uint16_t)'?');
    return w;
}

static int32_t bitchat_utf8_str_width(Canvas* canvas, const char* s) {
    int32_t total = 0;
    size_t pos = 0;
    while(s && s[pos] != '\0') {
        uint32_t cp = 0;
        size_t clen = bitchat_utf8_decode(s + pos, &cp);
        if(clen == 0) break;
        total += bitchat_utf8_cp_width(canvas, cp);
        pos += clen;
    }
    return total;
}

/* Draw UTF-8 string clipped to max_w pixels, appending '.' if truncated (never splitting UTF-8). */
static void bitchat_draw_utf8_str_clipped(
    Canvas* canvas,
    int32_t x,
    int32_t y,
    int32_t max_w,
    int32_t min_y,
    const char* s) {
    if(!s) return;
    int32_t total_w = bitchat_utf8_str_width(canvas, s);
    int32_t dot_w = (int32_t)canvas_glyph_width(canvas, (uint16_t)'.');
    bool need_clip = (total_w > max_w);
    int32_t limit_w = need_clip ? (max_w - dot_w) : max_w;

    int32_t cur_x = x;
    size_t pos = 0;
    while(s[pos] != '\0') {
        uint32_t cp = 0;
        size_t clen = bitchat_utf8_decode(s + pos, &cp);
        if(clen == 0) break;
        int32_t cw = bitchat_utf8_cp_width(canvas, cp);
        if((cur_x - x) + cw > limit_w) {
            if(need_clip) {
                canvas_draw_glyph(canvas, cur_x, y, (uint16_t)'.');
            }
            return;
        }
        cur_x += bitchat_draw_utf8_cp(canvas, cur_x, y, min_y, cp);
        pos += clen;
    }
}

/* Draw ">{tail}_" showing the longest UTF-8 suffix of compose that fits in max_w pixels. */
static void bitchat_draw_utf8_compose(
    Canvas* canvas,
    int32_t x,
    int32_t y,
    int32_t max_w,
    int32_t min_y,
    const char* compose) {
    int32_t w_gt = (int32_t)canvas_glyph_width(canvas, (uint16_t)'>');
    int32_t w_cur = (int32_t)canvas_glyph_width(canvas, (uint16_t)'_');
    int32_t avail = max_w - w_gt - w_cur;
    if(avail < 0) avail = 0;

    const char* vis = compose;
    while(*vis != '\0' && bitchat_utf8_str_width(canvas, vis) > avail) {
        uint32_t cp = 0;
        size_t clen = bitchat_utf8_decode(vis, &cp);
        if(clen == 0) break;
        vis += clen;
    }

    int32_t cur_x = x;
    canvas_draw_glyph(canvas, cur_x, y, (uint16_t)'>');
    cur_x += w_gt;
    size_t pos = 0;
    while(vis[pos] != '\0') {
        uint32_t cp = 0;
        size_t clen = bitchat_utf8_decode(vis + pos, &cp);
        if(clen == 0) break;
        cur_x += bitchat_draw_utf8_cp(canvas, cur_x, y, min_y, cp);
        pos += clen;
    }
    canvas_draw_glyph(canvas, cur_x, y, (uint16_t)'_');
}

static void chat_draw_cb(Canvas* canvas, void* model) {
    const ChatViewModel* m = (const ChatViewModel*)model;
    canvas_clear(canvas);

    /* Top status bar (y=0..10, inverted) */
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_box(canvas, 0, 0, 128, 11);
    canvas_set_color(canvas, ColorWhite);
    canvas_set_font(canvas, FontSecondary);

    const char* link_str = "OFF";
    if(m->ble_subscribed) {
        link_str = "SUB";
    } else if(m->bt_connected || m->bt_status == BtStatusConnected) {
        link_str = "LINK";
    } else if(m->bt_status == BtStatusAdvertising) {
        link_str = "ADV";
    } else if(m->bt_status == BtStatusUnavailable) {
        link_str = "ERR";
    }
    char hdr[48];
    if(m->dm_active) {
        const char* lock_mark = (m->dm_sess_state == NoiseSessEstablished) ? "*" :
                                (m->dm_sess_state == NoiseSessHandshaking) ? "?" :
                                                                             "";
        snprintf(
            hdr,
            sizeof(hdr),
            "@%.10s%s %s %s",
            m->dm_nick,
            lock_mark,
            link_str,
            m->clock_synced ? "CLK" : "RTC");
    } else {
        snprintf(
            hdr,
            sizeof(hdr),
            "#mesh %s p:%u %s",
            link_str,
            (unsigned)m->peer_count,
            m->clock_synced ? "CLK" : "RTC");
    }
    bitchat_draw_utf8_str_clipped(canvas, 2, 9, 124, 0, hdr);

    /* Message area (y=11..52) */
    canvas_set_color(canvas, ColorBlack);
    if(m->msg_count == 0) {
        if(m->bt_status == BtStatusOff) {
            canvas_draw_str(canvas, 2, 24, "Bluetooth is OFF.");
            canvas_draw_str(canvas, 2, 35, "Enable BT in Flipper Settings.");
            canvas_draw_str(canvas, 2, 46, "Hold OK: menu");
        } else {
            canvas_draw_str(canvas, 2, 24, "Waiting for Bitchat peer...");
            canvas_draw_str(canvas, 2, 35, "Open Bitchat on phone.");
            canvas_draw_str(canvas, 2, 46, "OK: send  Hold OK: menu");
        }
    } else {
        /* Render newest-at-bottom up to 4 lines (each 10 px, baseline y=50,40,30,20) */
        size_t end_idx = (m->msg_count > m->scroll_offset) ? (m->msg_count - m->scroll_offset) : 0;
        int y = 50;
        for(size_t k = 0; k < 4 && end_idx > 0 && y >= 19; k++) {
            const ChatEntry* e = &m->msgs[end_idx - 1];
            char line[96];
            if(e->is_system) {
                snprintf(line, sizeof(line), "* %s", e->text);
            } else if(e->is_dm) {
                snprintf(line, sizeof(line), "[DM] %s: %s", e->sender, e->text);
            } else {
                snprintf(line, sizeof(line), "%s: %s", e->sender, e->text);
            }
            bitchat_draw_utf8_str_clipped(canvas, 1, y, 126, 11, line);
            y -= 10;
            end_idx--;
        }
    }

    /* Bottom compose / preset bar (y=53..63) */
    canvas_draw_line(canvas, 0, 53, 127, 53);
    if(m->compose[0] != '\0') {
        bitchat_draw_utf8_compose(canvas, 1, 62, 126, 54, m->compose);
    } else {
        char bar[BITCHAT_MAX_PRESET_LEN + 4];
        snprintf(bar, sizeof(bar), "<%s>", m->active_preset);
        bitchat_draw_utf8_str_clipped(canvas, 1, 62, 126, 54, bar);
    }
}

static void
    open_text_input(BitchatApp* app, BitchatTextMode mode, const char* header, const char* prefill);
static void rebuild_main_menu(BitchatApp* app);

static bool chat_input_cb(InputEvent* event, void* context) {
    BitchatApp* app = (BitchatApp*)context;
    if(event->type == InputTypeShort || event->type == InputTypeRepeat) {
        if(event->key == InputKeyUp) {
            with_view_model(
                app->chat_view,
                ChatViewModel * m,
                {
                    if(m->msg_count > 1 && m->scroll_offset + 1 < m->msg_count) m->scroll_offset++;
                },
                true);
            return true;
        } else if(event->key == InputKeyDown) {
            with_view_model(
                app->chat_view,
                ChatViewModel * m,
                {
                    if(m->scroll_offset > 0) m->scroll_offset--;
                },
                true);
            return true;
        } else if(event->key == InputKeyLeft) {
            with_view_model(
                app->chat_view,
                ChatViewModel * m,
                {
                    if(m->preset_count > 0) {
                        m->preset_idx = (m->preset_idx == 0) ? (m->preset_count - 1) :
                                                               (m->preset_idx - 1);
                        snprintf(
                            m->active_preset,
                            sizeof(m->active_preset),
                            "%s",
                            app->presets.items[m->preset_idx]);
                    }
                },
                true);
            return true;
        } else if(event->key == InputKeyRight) {
            with_view_model(
                app->chat_view,
                ChatViewModel * m,
                {
                    if(m->preset_count > 0) {
                        m->preset_idx = (m->preset_idx + 1) % m->preset_count;
                        snprintf(
                            m->active_preset,
                            sizeof(m->active_preset),
                            "%s",
                            app->presets.items[m->preset_idx]);
                    }
                },
                true);
            return true;
        }
    }

    if(event->type == InputTypeShort && event->key == InputKeyOk) {
        bool is_dm = false;
        char dm_hdr[40];
        with_view_model(
            app->chat_view,
            ChatViewModel * m,
            {
                if(m->compose[0] != '\0') {
                    snprintf(app->text_buf, sizeof(app->text_buf), "%s", m->compose);
                } else {
                    snprintf(app->text_buf, sizeof(app->text_buf), "%s", m->active_preset);
                }
                is_dm = m->dm_active;
                if(is_dm) {
                    snprintf(dm_hdr, sizeof(dm_hdr), "DM @%.20s:", m->dm_nick);
                }
            },
            false);
        open_text_input(app, TextModeMessage, is_dm ? dm_hdr : "Send to #mesh:", NULL);
        return true;
    }

    if(event->type == InputTypeLong && event->key == InputKeyOk) {
        rebuild_main_menu(app);
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewMenu);
        return true;
    }

    return false;
}

static void text_input_done_cb(void* context) {
    BitchatApp* app = (BitchatApp*)context;
    if(app->text_mode == TextModeMessage) {
        if(app->text_buf[0] != '\0') {
            size_t len = strlen(app->text_buf);
            if(len > MAX_MSG_TEXT) len = MAX_MSG_TEXT;
            worker_post_event(app, WorkerEvSendText, false, app->text_buf, len + 1, 0);
            with_view_model(
                app->chat_view,
                ChatViewModel * m,
                {
                    m->compose[0] = '\0';
                    m->scroll_offset = 0;
                },
                true);
        }
    } else if(app->text_mode == TextModeNickname) {
        if(app->text_buf[0] != '\0') {
            size_t len = strlen(app->text_buf);
            if(len > BITCHAT_MAX_NICKNAME) len = BITCHAT_MAX_NICKNAME;
            worker_post_event(app, WorkerEvSetNickname, false, app->text_buf, len + 1, 0);
        }
    }
    view_dispatcher_switch_to_view(app->view_dispatcher, ViewChat);
}

static void open_text_input(
    BitchatApp* app,
    BitchatTextMode mode,
    const char* header,
    const char* prefill) {
    app->text_mode = mode;
    if(prefill) {
        snprintf(app->text_buf, sizeof(app->text_buf), "%s", prefill);
    }
    size_t max_len = (mode == TextModeNickname) ? BITCHAT_MAX_NICKNAME : MAX_MSG_TEXT;
    text_input_reset(app->text_input);
    text_input_set_header_text(app->text_input, header);
    text_input_set_result_callback(
        app->text_input, text_input_done_cb, app, app->text_buf, max_len + 1, false);
    view_dispatcher_switch_to_view(app->view_dispatcher, ViewTextInput);
}

static void dm_select_cb(void* context, uint32_t index) {
    BitchatApp* app = (BitchatApp*)context;
    if(index == 0) {
        worker_post_event(app, WorkerEvSetTarget, false, NULL, 0, 0);
    } else {
        size_t pi = (size_t)(index - 1);
        if(pi < MAX_PEERS && app->peers[pi].used) {
            worker_post_event(
                app, WorkerEvSetTarget, true, app->peers[pi].peer_id, BITCHAT_PEER_ID_SIZE, 0);
        }
    }
    view_dispatcher_switch_to_view(app->view_dispatcher, ViewChat);
}

static void open_dm_select_menu(BitchatApp* app) {
    submenu_reset(app->dm_submenu);
    submenu_set_header(app->dm_submenu, "Chat Target");
    submenu_add_item(app->dm_submenu, "#mesh (Public)", 0, dm_select_cb, app);
    for(size_t i = 0; i < MAX_PEERS; i++) {
        if(app->peers[i].used) {
            NoiseSessState st = noise_get_peer_state(app, app->peers[i].peer_id);
            const char* tag = (st == NoiseSessEstablished) ? " [LOCK]" :
                              (st == NoiseSessHandshaking) ? " [...]" :
                                                             "";
            char label[48];
            snprintf(
                label,
                sizeof(label),
                "@%.16s (%02x%02x)%s",
                app->peers[i].nickname,
                app->peers[i].peer_id[0],
                app->peers[i].peer_id[1],
                tag);
            submenu_add_item(app->dm_submenu, label, (uint32_t)(i + 1), dm_select_cb, app);
        }
    }
    view_dispatcher_switch_to_view(app->view_dispatcher, ViewDmSelect);
}

static void submenu_cb(void* context, uint32_t index) {
    BitchatApp* app = (BitchatApp*)context;
    if(index == MenuTarget) {
        open_dm_select_menu(app);
    } else if(index == MenuPeers) {
        widget_reset(app->peers_widget);
        FuriString* s = furi_string_alloc();
        furi_string_printf(
            s,
            "Self: %s\nID: %02x%02x%02x%02x\nMTU: %u\nAlerts: %s\nPeers:\n",
            app->identity.nickname,
            app->identity.peer_id[0],
            app->identity.peer_id[1],
            app->identity.peer_id[2],
            app->identity.peer_id[3],
            (unsigned)bitchat_ble_get_mtu(app->ble_profile),
            bitchat_alert_mode_name(app->alert_mode));
        size_t found = 0;
        for(size_t i = 0; i < MAX_PEERS; i++) {
            if(app->peers[i].used) {
                NoiseSessState st = noise_get_peer_state(app, app->peers[i].peer_id);
                const char* nst = (st == NoiseSessEstablished) ? " [DM*]" :
                                  (st == NoiseSessHandshaking) ? " [DM?]" :
                                                                 "";
                furi_string_cat_printf(
                    s,
                    "- %s (%02x%02x)%s\n",
                    app->peers[i].nickname,
                    app->peers[i].peer_id[0],
                    app->peers[i].peer_id[1],
                    nst);
                found++;
            }
        }
        if(found == 0) furi_string_cat_str(s, "(none yet)\n");
        widget_add_text_scroll_element(app->peers_widget, 0, 0, 128, 64, furi_string_get_cstr(s));
        furi_string_free(s);
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewPeers);
    } else if(index == MenuAlerts) {
        app->alert_mode = (BitchatAlertMode)((app->alert_mode + 1) % BitchatAlertModeCount);
        worker_post_event(app, WorkerEvSaveConfig, false, NULL, 0, 0);
        rebuild_main_menu(app);
        submenu_set_selected_item(app->submenu, MenuAlerts);
    } else if(index == MenuNickname) {
        open_text_input(app, TextModeNickname, "Nickname:", app->identity.nickname);
    } else if(index == MenuAnnounce) {
        worker_post_event(app, WorkerEvAnnounceNow, false, NULL, 0, 0);
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewChat);
    } else if(index == MenuClearChat) {
        with_view_model(
            app->chat_view,
            ChatViewModel * m,
            {
                m->msg_count = 0;
                m->scroll_offset = 0;
            },
            true);
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewChat);
    }
}

static void rebuild_main_menu(BitchatApp* app) {
    submenu_reset(app->submenu);
    submenu_set_header(app->submenu, "Bitchat Menu");
    if(app->dm_active) {
        snprintf(
            app->menu_target_label,
            sizeof(app->menu_target_label),
            "Target: @%.18s",
            app->dm_peer_nick);
    } else {
        snprintf(app->menu_target_label, sizeof(app->menu_target_label), "Target: #mesh");
    }
    snprintf(
        app->menu_alerts_label,
        sizeof(app->menu_alerts_label),
        "Alerts: %s",
        bitchat_alert_mode_name(app->alert_mode));

    submenu_add_item(app->submenu, app->menu_target_label, MenuTarget, submenu_cb, app);
    submenu_add_item(app->submenu, "Peers & Info", MenuPeers, submenu_cb, app);
    submenu_add_item(app->submenu, app->menu_alerts_label, MenuAlerts, submenu_cb, app);
    submenu_add_item(app->submenu, "Change Nickname", MenuNickname, submenu_cb, app);
    submenu_add_item(app->submenu, "Send Announce", MenuAnnounce, submenu_cb, app);
    submenu_add_item(app->submenu, "Clear Chat", MenuClearChat, submenu_cb, app);
}

static uint32_t nav_exit_cb(void* context) {
    UNUSED(context);
    return VIEW_NONE;
}

static uint32_t nav_back_to_chat_cb(void* context) {
    UNUSED(context);
    return ViewChat;
}

/* =========================================================================
 * Entry Point
 * ========================================================================= */

int32_t bitchat_stock_app(void* p) {
    UNUSED(p);

    BitchatApp* app = calloc(1, sizeof(BitchatApp));
    if(!app) {
        FURI_LOG_E(TAG, "Out of memory allocating app state");
        return -1;
    }
    bitchat_dedup_init(&app->dedup);
    bitchat_frag_init(&app->frag_tbl);

    app->gui = furi_record_open(RECORD_GUI);
    app->bt = furi_record_open(RECORD_BT);
    app->notifications = furi_record_open(RECORD_NOTIFICATION);

    app->view_dispatcher = view_dispatcher_alloc();
    view_dispatcher_attach_to_gui(app->view_dispatcher, app->gui, ViewDispatcherTypeFullscreen);

    app->chat_view = view_alloc();
    view_allocate_model(app->chat_view, ViewModelTypeLocking, sizeof(ChatViewModel));
    view_set_context(app->chat_view, app);
    view_set_draw_callback(app->chat_view, chat_draw_cb);
    view_set_input_callback(app->chat_view, chat_input_cb);
    view_set_previous_callback(app->chat_view, nav_exit_cb);
    view_dispatcher_add_view(app->view_dispatcher, ViewChat, app->chat_view);
    view_dispatcher_switch_to_view(app->view_dispatcher, ViewChat);

    config_load_or_init(app);

    with_view_model(
        app->chat_view,
        ChatViewModel * m,
        {
            memset(m, 0, sizeof(*m));
            m->bt_status = BtStatusOff;
            m->preset_idx = 0;
            m->preset_count = app->presets.count;
            if(app->presets.count > 0) {
                snprintf(m->active_preset, sizeof(m->active_preset), "%s", app->presets.items[0]);
            }
            snprintf(m->self_nick, sizeof(m->self_nick), "%s", app->identity.nickname);
        },
        true);

    app->text_input = text_input_alloc();
    view_set_previous_callback(text_input_get_view(app->text_input), nav_back_to_chat_cb);
    view_dispatcher_add_view(
        app->view_dispatcher, ViewTextInput, text_input_get_view(app->text_input));

    app->submenu = submenu_alloc();
    rebuild_main_menu(app);
    view_set_previous_callback(submenu_get_view(app->submenu), nav_back_to_chat_cb);
    view_dispatcher_add_view(app->view_dispatcher, ViewMenu, submenu_get_view(app->submenu));

    app->dm_submenu = submenu_alloc();
    view_set_previous_callback(submenu_get_view(app->dm_submenu), nav_back_to_chat_cb);
    view_dispatcher_add_view(
        app->view_dispatcher, ViewDmSelect, submenu_get_view(app->dm_submenu));

    app->peers_widget = widget_alloc();
    view_set_previous_callback(widget_get_view(app->peers_widget), nav_back_to_chat_cb);
    view_dispatcher_add_view(app->view_dispatcher, ViewPeers, widget_get_view(app->peers_widget));

    /* Start worker thread & external keyboard listeners */
    app->evt_queue = furi_message_queue_alloc(16, sizeof(WorkerEvent*));
    ext_kbd_init(app);
    app->worker_thread =
        furi_thread_alloc_ex("BitchatWorker", 6 * 1024, bitchat_worker_thread, app);
    furi_thread_start(app->worker_thread);

    /* Start Bitchat BLE peripheral profile on stock firmware */
    bt_disconnect(app->bt);
    furi_delay_ms(150);
    bt_set_status_changed_callback(app->bt, on_bt_status_changed, app);

    BitchatBleCallbacks cbs = {
        .on_rx = on_ble_rx,
        .on_subscribe = on_ble_subscribe,
        .context = app,
    };
    app->ble_profile = bt_profile_start(app->bt, bitchat_ble_profile, &cbs);
    if(!app->ble_profile) {
        chat_push_msg(app, "!", "BLE start failed", false, true);
    }

    view_dispatcher_switch_to_view(app->view_dispatcher, ViewChat);
    view_dispatcher_run(app->view_dispatcher);

    /* Clean teardown: send LEAVE, stop worker, release UART, restore default Flipper BT */
    worker_post_event(app, WorkerEvStop, false, NULL, 0, FuriWaitForever);
    furi_thread_join(app->worker_thread);
    furi_thread_free(app->worker_thread);
    WorkerEvent* leftover = NULL;
    while(furi_message_queue_get(app->evt_queue, &leftover, 0) == FuriStatusOk) {
        free(leftover);
    }
    furi_message_queue_free(app->evt_queue);
    ext_kbd_deinit(app);
    noise_free_all_sessions(app);
    bitchat_frag_deinit(&app->frag_tbl);

    bt_set_status_changed_callback(app->bt, NULL, NULL);
    bt_disconnect(app->bt);
    furi_delay_ms(150);
    bt_profile_restore_default(app->bt);

    view_dispatcher_remove_view(app->view_dispatcher, ViewDmSelect);
    view_dispatcher_remove_view(app->view_dispatcher, ViewPeers);
    view_dispatcher_remove_view(app->view_dispatcher, ViewMenu);
    view_dispatcher_remove_view(app->view_dispatcher, ViewTextInput);
    view_dispatcher_remove_view(app->view_dispatcher, ViewChat);
    widget_free(app->peers_widget);
    submenu_free(app->dm_submenu);
    submenu_free(app->submenu);
    text_input_free(app->text_input);
    view_free(app->chat_view);
    view_dispatcher_free(app->view_dispatcher);

    furi_record_close(RECORD_NOTIFICATION);
    furi_record_close(RECORD_BT);
    furi_record_close(RECORD_GUI);
    free(app);

    return 0;
}
