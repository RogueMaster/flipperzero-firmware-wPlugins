#include "mesh_proto.h"
#include <furi.h>
#include <furi_hal.h>
#include <gui/elements.h>
#include <gui/gui.h>
#include <gui/modules/text_input.h>
#include <gui/modules/popup.h>
#include <gui/view_dispatcher.h>

#include "history.h"
#include "meshcore.h"
#include "quick.h"
#include <notification/notification_messages.h>
#include <power/power_service/power.h>
#include <storage/storage.h>

typedef enum {
    Chat,
    ClearPrompt,
    ClearResult,
    QuickList,
    QuickManage,
    QuickDelete,
    Chats,
    Settings,
    RadioMode,
    RadioInfo,
    RfEdit,
    RfRegions,
    RfPower,
    McDevice,
    RfClock,
    RfFrequency,
    RfConfirm,
    RfResult,
    MtProfile,
    MtDevice,
    MtReview,
    MtReset,
    MtResult,
    SendAdvert,
    Permissions,
    MeshAlerts,
    Pairing,
    Alerts,
    Actions,
    Details,
    DeletePrompt,
    Updating
} Page;
typedef enum {
    ModeAuto,
    ModeMT,
    ModeMC
} Protocol;
typedef struct {
    const char* label;
    Page mt, mc;
} Setting;
static const Setting settings[] = {
    {"Radio mode", RadioMode, RadioMode},
    {"LoRa settings", MtProfile, RfEdit},
    {"Device", MtDevice, McDevice},
    {"Radio info", RadioInfo, RadioInfo},
    {"Flipper alerts", Alerts, Alerts},
    {"Radio alerts", MeshAlerts, MeshAlerts},
    {"TX power", Settings, RfPower},
    {"Send advert", Settings, SendAdvert},
    {"Permissions", Settings, Permissions},
};
static unsigned setting_count(Protocol mode) {
    return COUNT_OF(settings) - (mode == ModeMC ? 0 : 3);
}
static const Setting* setting_at(Protocol mode, unsigned index) {
    if(index >= setting_count(mode)) {
        index = 0;
    }
    return &settings[index];
}
static const char* const mode_names[] = {"Auto detect", "Meshtastic", "MeshCore"};
typedef enum {
    Idle,
    Applying,
    Verifying,
    Saved,
    Unconfirmed
} SaveState;
typedef struct {
    uint32_t freq, bw;
    uint8_t sf, cr;
} RfValues;
typedef struct {
    Radio r;
    MC mc;
    Protocol mode, active, preferred;
    uint32_t probe_started, draft_owner;
    bool linked, mode_error, advert_pending;
    unsigned heartbeat_misses;
    unsigned clear_count;
    uint8_t deleted_key[32];
    unsigned mc_region, region_cursor;
    int8_t power_draft, power_before;
    bool power_edit, deleted_contact;
    History history;
    uint8_t selected_channel;
    const char* clear_result;
    Phrases phrases;
    unsigned phrase, phrase_offset;
    uint32_t phrase_owner;
    char phrase_text[DRAFT_MAX + 1];
    const char* phrase_error;
    Page page;
    uint32_t selected, owner, started;
    NodeAction action;
    struct {
        uint8_t value, location, row, original, identity[32];
        bool personal;
        SaveState state;
    } permissions;
    bool checking, remove_yes, failed;
    unsigned menu, node, scroll;
    bool reading;
    uint32_t target, last, activity;
    uint8_t channel, alerts;
    uint8_t channel_tone, dm_tone, overrides[MC_CHANNEL_CAP + 8];
    uint32_t tone_ids[2][NODE_CAP];
    uint8_t tone_values[2][NODE_CAP];
    bool tone_full;
    unsigned section;
    uint8_t draft_flags, requested;
    uint8_t draft_tone;
    enum {
        AlertIdle,
        AlertRead,
        AlertWrite,
        ToneDelay,
        ToneVerify
    } alert_op;
    struct {
        enum {
            BtList,
            BtRead,
            BtEdit,
            BtReview,
            BtWrite,
            BtRestart,
            BtCheck,
            BtResult
        } step;
        PairConfig draft, before;
        uint8_t identity[32], row, digit;
        uint32_t started, edit, shown;
        bool reveal, yes;
        const char* status;
    } bt;
    uint32_t alert_at;
    SaveState save;
    RfValues rf, original;
    uint32_t digits;
    unsigned cursor;
    bool was_preset, restore_preset;
    const char* rf_error;
    Page mt_action;
    unsigned region_index, preset_index;
    char mt_long[40], mt_short[8], mt_input[40];
    bool name_edit;
    uint8_t clock_zone, zone_draft;
    uint8_t name_owner[32];
    char name_before[32], name_draft[32];
    bool reset_seen;
    uint8_t mt_mac[6];
    bool first_region;
    uint32_t applied;
    uint8_t detail, sensor_row;
    bool query_busy;
    bool dirty;
    bool busy, editing, save_error, unsent;
    char draft[DRAFT_MAX + 1];
} Model;
enum {
    RxCapacity = 4096,
    RxChunkSize = 128
};

typedef struct {
    NotificationApp* notify;
    Power* power;
    Protocol battery_protocol;
    uint32_t battery_at;
    ViewDispatcher* vd;
    View* view;
    TextInput* keyboard;
    Popup* popup;
    bool advert_visible;
    uint32_t popup_at;
    FuriHalSerialHandle* uart;
    FuriStreamBuffer* rx;
    uint32_t drops; // Atomic counter shared by the UART ISR and the view thread.
} App;
// Nine by seven pixels, drawn only on the last line of an outgoing message.
static void draw_status(Canvas* c, Status state, int y) {
    const int base = 113; // Status x=114..122, scrollbar x=125..127.
    switch(state) {
    case Submitted:
        for(int x = 1; x <= 7; x += 3) {
            canvas_draw_box(c, base + x, y - 4, 2, 2);
        }
        break;
    case Accepted:
        canvas_draw_line(c, base + 1, y - 4, base + 4, y - 1);
        canvas_draw_line(c, base + 4, y - 1, base + 9, y - 6);
        break;
    case Relayed:
        for(int x = 1; x <= 5; x += 4) {
            canvas_draw_line(c, base + x, y - 7, base + x + 3, y - 4);
            canvas_draw_line(c, base + x + 3, y - 4, base + x, y - 1);
        }
        break;
    case Ack:
        for(int x = 1; x <= 4; x += 3) {
            canvas_draw_line(c, base + x, y - 4, base + x + 2, y - 2);
            canvas_draw_line(c, base + x + 2, y - 2, base + x + 5, y - 5);
        }
        break;
    case Rejected:
        canvas_draw_line(c, base + 2, y - 7, base + 8, y - 1);
        canvas_draw_line(c, base + 2, y - 1, base + 8, y - 7);
        break;
    case NoAck:
        canvas_draw_circle(c, base + 5, y - 4, 3);
        canvas_draw_line(c, base + 5, y - 6, base + 5, y - 4);
        canvas_draw_line(c, base + 5, y - 4, base + 6, y - 3);
        break;
    case Unknown:
        canvas_draw_str(c, base + 3, y, "?");
        break;
    case Incoming:
        break;
    }
}
static const NotificationSequence chime = {
    &message_note_g5,
    &message_delay_50,
    &message_note_c6,
    &message_delay_50,
    &message_sound_off,
    NULL};
static const NotificationSequence ping =
    {&message_note_c6, &message_delay_100, &message_sound_off, NULL};
static const NotificationSequence double_beep = {
    &message_note_a5,
    &message_delay_50,
    &message_sound_off,
    &message_delay_50,
    &message_note_a5,
    &message_delay_50,
    &message_sound_off,
    NULL};
static const NotificationSequence rise = {
    &message_note_c5,
    &message_delay_50,
    &message_note_e5,
    &message_delay_50,
    &message_note_g5,
    &message_delay_100,
    &message_sound_off,
    NULL};
static const NotificationSequence drop = {
    &message_note_c6,
    &message_delay_50,
    &message_note_g5,
    &message_delay_100,
    &message_sound_off,
    NULL};
static const struct {
    const char* name;
    const NotificationSequence* sequence;
} sounds[] = {
    {"Silent", NULL},
    {"Chime", &chime},
    {"Ping", &ping},
    {"Double", &double_beep},
    {"Rise", &rise},
    {"Drop", &drop}};
static void play_tone(App* a, unsigned tone) {
    if(tone && tone < COUNT_OF(sounds)) {
        notification_message(a->notify, sounds[tone].sequence);
    }
}
// Zero inherits the channel default. Other values encode the tone index plus one.
static uint8_t* channel_override(Model* m, unsigned channel) {
    if(m->active == ModeMC) {
        return channel < MC_CHANNEL_CAP ? &m->overrides[channel] : NULL;
    }
    return channel < 8 ? &m->overrides[MC_CHANNEL_CAP + channel] : NULL;
}
static unsigned channel_sound(Model* m, unsigned channel) {
    uint8_t* value = channel_override(m, channel);
    return value && *value ? *value - 1 : m->channel_tone;
}
static uint8_t* peer_override(Model* m, uint32_t peer, bool create) {
    unsigned mode = m->active == ModeMC, slot = NODE_CAP;
    for(unsigned i = 0; i < NODE_CAP; i++) {
        if(m->tone_values[mode][i] && m->tone_ids[mode][i] == peer) {
            return &m->tone_values[mode][i];
        }
        if(!m->tone_values[mode][i] && slot == NODE_CAP) {
            slot = i;
        }
    }
    if(!create || slot == NODE_CAP) {
        return NULL;
    }
    m->tone_ids[mode][slot] = peer;
    return &m->tone_values[mode][slot];
}
static unsigned peer_sound(Model* m, uint32_t peer) {
    uint8_t* value = peer_override(m, peer, false);
    return value ? *value - 1 : m->dm_tone;
}
static unsigned selected_sound(Model* m) {
    return m->selected == BROADCAST ? channel_sound(m, m->selected_channel) :
                                      peer_sound(m, m->selected);
}
static void incoming_sound(App* a, Model* m, unsigned previous) {
    if(!(m->alerts & 2)) {
        return;
    }
    unsigned count = (m->r.newest + MSG_CAP - previous) % MSG_CAP;
    unsigned tone = 0;
    for(unsigned i = 0; i < count; i++) {
        Message* msg = recent(&m->r, i);
        if(msg->status != Incoming) {
            continue;
        }
        if(msg->direct) {
            unsigned dm = peer_sound(m, msg->peer);
            if(dm) {
                tone = dm;
                break;
            }
        } else if(!tone) {
            tone = channel_sound(m, msg->channel);
        }
    }
    play_tone(a, tone);
}
static bool option_byte(uint8_t* bits, bool save, const char* path) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    if(save) {
        storage_common_mkdir(storage, APP_DATA_PATH(""));
    }
    bool ok = storage_file_open(
        file, path, save ? FSAM_WRITE : FSAM_READ, save ? FSOM_CREATE_ALWAYS : FSOM_OPEN_EXISTING);
    if(ok) {
        ok = save ? storage_file_write(file, bits, 1) == 1 : storage_file_read(file, bits, 1) == 1;
        if(save && ok) {
            ok = storage_file_sync(file);
        }
        ok = storage_file_close(file) && ok;
    }
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
    return ok && *bits <= (strcmp(path, APP_DATA_PATH("zone.bin")) == 0 ? 105 : 7);
}
static bool preferences(Model* m, bool save) {
    const char *path = APP_DATA_PATH("alerts.bin"), *tmp = APP_DATA_PATH("alerts.tmp");
    uint8_t data[3 + sizeof(m->overrides)] = {m->alerts, m->channel_tone, m->dm_tone};
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    if(save) {
        storage_common_mkdir(storage, APP_DATA_PATH(""));
    }
    bool ok = storage_file_open(
        file,
        save ? tmp : path,
        save ? FSAM_WRITE : FSAM_READ,
        save ? FSOM_CREATE_ALWAYS : FSOM_OPEN_EXISTING);
    if(ok) {
        if(save) {
            memcpy(data + 3, m->overrides, sizeof(m->overrides));
            ok = storage_file_write(file, data, sizeof(data)) == sizeof(data) &&
                 storage_file_write(file, m->tone_ids, sizeof(m->tone_ids)) ==
                     sizeof(m->tone_ids) &&
                 storage_file_write(file, m->tone_values, sizeof(m->tone_values)) ==
                     sizeof(m->tone_values) &&
                 storage_file_sync(file);
        } else {
            size_t n = storage_file_size(file);
            bool extended = n == sizeof(data) + sizeof(m->tone_ids) + sizeof(m->tone_values);
            size_t base = n == 1 ? 1 : sizeof(data);
            ok = (n == base || extended) && storage_file_read(file, data, base) == base;
            memset(m->tone_values, 0, sizeof(m->tone_values));
            if(ok && extended) {
                ok = storage_file_read(file, m->tone_ids, sizeof(m->tone_ids)) ==
                         sizeof(m->tone_ids) &&
                     storage_file_read(file, m->tone_values, sizeof(m->tone_values)) ==
                         sizeof(m->tone_values);
                for(unsigned mode = 0; mode < 2; mode++) {
                    for(unsigned i = 0; i < NODE_CAP; i++) {
                        if(!ok || m->tone_values[mode][i] > COUNT_OF(sounds)) {
                            m->tone_values[mode][i] = 0;
                        }
                    }
                }
            }
        }
        ok = storage_file_close(file) && ok;
        if(save && ok) {
            ok = storage_common_rename(storage, tmp, path) == FSE_OK;
        }
    }
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
    if(!save && ok) {
        if(data[0] > 7 || data[1] >= COUNT_OF(sounds) || data[2] >= COUNT_OF(sounds)) {
            return false;
        }
        for(unsigned i = 3; i < sizeof(data); i++) {
            if(data[i] > COUNT_OF(sounds)) {
                return false;
            }
        }
        m->alerts = data[0];
        m->channel_tone = data[1];
        m->dm_tone = data[2];
        memcpy(m->overrides, data + 3, sizeof(m->overrides));
    }
    return ok;
}
static void radio_preferences(Model* m, bool save) {
    if(!save &&
       (!option_byte(&m->clock_zone, false, APP_DATA_PATH("zone.bin")) || m->clock_zone > 105))
        m->clock_zone = 0;
    uint8_t bits = m->mode | (m->preferred == ModeMC ? 4 : 0);
    bool ok = option_byte(&bits, save, APP_DATA_PATH("radio.bin"));
    if(save) {
        m->mode_error = !ok;
    } else {
        m->mode = ok && (bits & 3) <= ModeMC ? (Protocol)(bits & 3) : ModeAuto;
        m->preferred = ok && (bits & 4) ? ModeMC : ModeMT;
    }
}
static void label(Radio* r, uint32_t id, char* out, size_t n) {
    Contact* c = contact(r, id);
    if(id == BROADCAST) {
        snprintf(out, n, "Primary channel");
    } else if(c && c->name[0]) {
        snprintf(out, n, "%.13s %04lX", c->name, (unsigned long)(id & 65535));
    } else {
        snprintf(out, n, "!%08lX", (unsigned long)id);
    }
}
static void row_text(Canvas* c, int y, const char* s, bool selected, bool compact) {
    if(selected) {
        canvas_draw_rbox(c, 0, y - (compact ? 9 : 10), 128, compact ? 11 : 13, 2);
        canvas_set_color(c, ColorWhite);
    }
    char buf[40];
    snprintf(buf, sizeof(buf), "%s", s);
    size_t n = strlen(buf);
    while(n && canvas_string_width(c, buf) > 121) {
        buf[--n] = 0;
    }
    canvas_draw_str(c, 3, y, buf);
    canvas_set_color(c, ColorBlack);
}
static void line(Canvas* c, int y, const char* s, bool selected) {
    row_text(c, y, s, selected, false);
}
static void compact_row(Canvas* c, unsigned index, const char* s, bool selected) {
    row_text(c, 22 + 11 * index, s, selected, true);
}
static bool belongs(const Message* msg, uint32_t target, uint8_t channel) {
    return msg->direct ? msg->peer == target : target == BROADCAST && msg->channel == channel;
}
static bool matches_chat(Model* m, const Message* msg, uint32_t target, uint8_t channel) {
    if(!belongs(msg, target, channel)) {
        return false;
    }
    if(!msg->direct || !m->r.mc_identity) {
        return true;
    }
    if(m->deleted_contact && (m->page == Updating || m->page == ClearResult) &&
       target == m->selected) {
        return !memcmp(m->deleted_key, msg->peer_key, 32);
    }
    Contact* c = contact(&m->r, target);
    return c && !memcmp(m->mc.keys[c - m->r.nodes], msg->peer_key, 32);
}
static void mark_read(Model* m) {
    for(unsigned i = 0; i < m->r.total; i++) {
        Message* msg = recent(&m->r, i);
        if(msg->unseen && matches_chat(m, msg, m->target, m->channel)) {
            msg->unseen = false;
            m->r.history_dirty = true;
        }
    }
}
// Conversations stay in a stable order while the radio adds new nodes.
static unsigned channels(Radio* r, uint8_t* list) {
    unsigned n = 0;
    if(!r->mc_identity) {
        list[n++] = 0;
    }
    for(unsigned ch = n; ch < (r->mc_identity ? MC_CHANNEL_CAP : 8); ch++) {
        if((r->configured_channels | r->retained_channels) & (1u << ch)) {
            list[n++] = ch;
            continue;
        }
        for(unsigned i = 0; i < r->total; i++) {
            if(belongs(recent(r, i), BROADCAST, ch)) {
                list[n++] = ch;
                break;
            }
        }
    }
    return n;
}
static uint8_t home_channel(const Radio* r) {
    if(r->mc_identity) {
        for(unsigned i = 0; i < MC_CHANNEL_CAP; i++) {
            if(r->configured_channels & (UINT32_C(1) << i)) {
                return i;
            }
        }
    }
    return 0;
}
static bool needs_region(const Model* m) {
    return m->active == ModeMT && m->r.ready && m->r.lora_valid && !m->r.region;
}
static bool mt_tx_off(const Model* m) {
    const Radio* r = &m->r;
    return m->active == ModeMT && r->ready && r->lora_valid && r->region &&
           !field((Slice){r->lora, r->lora_len}, 72).num;
}
static bool writable_channel(Model* m) {
    if(m->active == ModeMT && (needs_region(m) || mt_tx_off(m))) {
        return false;
    }
    if(m->target != BROADCAST) {
        return true;
    }
    if(m->active != ModeMC && !m->r.lora_valid) {
        return true;
    }
    uint32_t mask = m->active == ModeMC ? m->mc.channels : m->r.configured_channels;
    return m->channel < 32 && (mask & (UINT32_C(1) << m->channel));
}
static unsigned selected_count(Model* m) {
    unsigned count = 0;
    for(unsigned i = 0; i < m->r.total; i++) {
        count += matches_chat(m, recent(&m->r, i), m->selected, m->selected_channel);
    }
    return count;
}
static const char* clear_selected(Model* m) {
    Radio* r = &m->r;
    if(!r->self || r->self != m->owner || r->self != m->history.owner || m->history.blocked) {
        return "Cannot clear history";
    }
    if(!selected_count(m)) {
        return "No messages";
    }
    // Filter the first snapshot before touching the ring. Avoid a second 7 KB allocation.
    unsigned total = r->total, kept = 0;
    uint8_t mask = r->retained_channels;
    bool dirty = r->history_dirty;
    if(!r->mc_identity && m->selected == BROADCAST && m->selected_channel) {
        r->retained_channels |= 1u << m->selected_channel;
    }
    for(unsigned i = 0; i < total; i++) {
        if(matches_chat(m, recent(r, i), m->selected, m->selected_channel)) {
            m->history.omit |= UINT32_C(1) << i;
        }
    }
    r->history_dirty = true;
    history_io(&m->history, r, true);
    m->history.omit = 0;
    if(r->history_dirty) {
        r->retained_channels = mask;
        r->history_dirty = dirty;
        return "SD error: not cleared";
    }
    r->unread = 0;
    for(unsigned i = 0; i < total; i++) {
        Message* msg = recent(r, i);
        if(matches_chat(m, msg, m->selected, m->selected_channel)) {
            continue;
        }
        r->unread += msg->unseen;
        if(kept != i) {
            *recent(r, kept) = *msg;
        }
        kept++;
    }
    for(unsigned i = kept; i < total; i++) {
        memset(recent(r, i), 0, sizeof(Message));
    }
    r->total = kept;
    if(m->target == m->selected && (m->target != BROADCAST || m->channel == m->selected_channel)) {
        m->scroll = 0;
    }
    r->history_dirty = true;
    history_io(&m->history, r, true);
    return r->history_dirty ? "Backup pending (SD)" : "Messages cleared";
}
static void header(Canvas* c, const char* name, const char* status) {
    canvas_draw_box(c, 0, 0, 128, 12);
    canvas_set_color(c, ColorWhite);
    canvas_set_font(c, FontSecondary);
    int x = 125 - canvas_string_width(c, status);
    canvas_draw_str(c, x, 9, status);
    char title[32];
    snprintf(title, sizeof(title), "%.30s", name);
    canvas_set_font(c, FontPrimary);
    while(*title && canvas_string_width(c, title) + 6 > x) {
        title[strlen(title) - 1] = 0;
    }
    canvas_draw_str(c, 2, 10, title);
    canvas_set_color(c, ColorBlack);
    canvas_set_font(c, FontSecondary);
}
// Host UI tests start here, independent of formatter line breaks.
static void
    scroll_track_at(Canvas* c, unsigned total, unsigned rows, unsigned position, unsigned range) {
    if(total <= rows) {
        return;
    }
    const unsigned height = rows <= 3 ? 31 : 49;
    unsigned thumb = height * rows / total;
    if(thumb < 4) {
        thumb = 4;
    }
    unsigned y = 14 + ((height - thumb) * MIN(position, range) + range / 2) / range;
    for(unsigned i = 0; i < height; i += 2) {
        canvas_draw_dot(c, 126, 14 + i);
    }
    canvas_draw_box(c, 125, y, 3, thumb);
}
static void scroll_track(Canvas* c, unsigned total, unsigned rows, unsigned first) {
    if(total > rows) {
        scroll_track_at(c, total, rows, first, total - rows);
    }
}
static unsigned list_start(unsigned selected, unsigned total, unsigned rows) {
    if(total <= rows || selected <= rows / 2) {
        return 0;
    }
    return MIN(selected - rows / 2, total - rows);
}
static void list_columns(
    Canvas* c,
    unsigned index,
    unsigned rows,
    const char* s,
    const char* right,
    bool selected) {
    unsigned step = rows == 5 ? 10 : rows == 4 ? 13 : 11;
    unsigned top = 13 + index * step;
    if(selected) {
        canvas_draw_rbox(c, 0, top, 123, MIN(step, 64 - top), 2);
        canvas_set_color(c, ColorWhite);
    }
    char buf[40];
    snprintf(buf, sizeof(buf), "%.39s", s);
    size_t n = strlen(buf);
    int y = top + (rows == 4 ? 10 : rows == 5 ? 8 : 9);
    int limit = 118;
    if(right) {
        int x = 121 - canvas_string_width(c, right);
        canvas_draw_str(c, x, y, right);
        limit = x - 9;
    }
    while(n && canvas_string_width(c, buf) > limit) {
        buf[--n] = 0;
    }
    canvas_draw_str(c, 3, y, buf);
    canvas_set_color(c, ColorBlack);
}
static void list_row(Canvas* c, unsigned index, unsigned rows, const char* s, bool selected) {
    list_columns(c, index, rows, s, NULL, selected);
}
static void contact_row(Canvas* c, unsigned index, const Contact* p, bool fresh, bool selected) {
    char left[32], code[5];
    snprintf(
        left,
        sizeof(left),
        "%s%s%s",
        fresh ? "* " : "",
        p->favorite ? "+ " : "",
        *p->name ? p->name : "Unknown");
    snprintf(code, sizeof(code), "%04lX", (unsigned long)(p->id & 0xffff));
    const char* right = *p->short_name ? p->short_name : code;
    list_columns(c, index, 4, left, right, selected);
}
static void quick_rows(Canvas* c, Model* m) {
    unsigned count = m->phrases.count, total = count + (count < QUICK_CAP);
    unsigned start = list_start(m->phrase, total, 5);
    for(unsigned i = start; i < total && i < start + 5; i++) {
        unsigned offset = i == m->phrase ? m->phrase_offset : 0;
        const char* text = i == count ? "+ Add message" : m->phrases.items[i] + offset;
        char s[40];
        snprintf(s, sizeof(s), "%s%.36s", offset ? "<" : "", text);
        if(strlen(text) > 36 || canvas_string_width(c, s) > 118) {
            size_t n = strlen(s);
            while(n && canvas_string_width(c, s) + canvas_glyph_width(c, '>') > 118) {
                s[--n] = 0;
            }
            s[n] = '>';
            s[n + 1] = 0;
        }
        list_row(c, i - start, 5, s, i == m->phrase);
    }
    scroll_track(c, total, 5, start);
}
#include "radio_ui.h"
#include "device_ui.h"
#include "permissions_ui.h"
static void timeline(Canvas* c, Model* m) {
    Radio* r = &m->r;
    const unsigned rows = m->reading ? 5 : 3;
    unsigned row = 0, total = 0;
    char visible[5][64];
    Status states[5];
    bool first[5], last[5];
    for(unsigned i = 0; i < r->total; i++) {
        Message* msg = recent(r, i);
        if(!matches_chat(m, msg, m->target, m->channel)) {
            continue;
        }
        bool mine = msg->status != Incoming;
        char text[280], who[32];
        if(mine) {
            snprintf(who, sizeof(who), "Me");
        } else {
            Contact* p = contact(r, msg->peer);
            if(p && *p->name) {
                snprintf(who, sizeof(who), "%.10s", p->name);
            } else {
                snprintf(who, sizeof(who), "%04lX", (unsigned long)(msg->peer & 65535));
            }
        }
        if(!mine && !msg->direct && r->mc_identity) {
            snprintf(text, sizeof(text), "%s", msg->text);
        } else {
            snprintf(text, sizeof(text), "%s: %s", who, msg->text);
        }
        size_t end = strlen(text);
        while(end && text[end - 1] == ' ') {
            text[--end] = 0;
        }
        char* lines[40];
        unsigned n = 0;
        char* p = text;
        while(*p && n < COUNT_OF(lines)) {
            lines[n++] = p;
            char *space = NULL, *q = p;
            unsigned w = 0;
            while(*q && q - p < 63 && w + canvas_glyph_width(c, *q) <= 115) {
                if(*q == ' ') {
                    space = q;
                }
                w += canvas_glyph_width(c, *q++);
            }
            if(!*q && (!mine || w <= 104)) {
                break;
            }
            // When only the icon overflows, move a word or glyphs with it.
            if(!*q && (!space || space <= p + 6)) {
                do {
                    w -= canvas_glyph_width(c, *--q);
                } while(w > 104 && q > p + 1);
            }
            if(space && space > p + 6) {
                q = space;
            }
            p = q;
            while(*p == ' ') {
                p++;
            }
        }
        total += n;
        for(unsigned k = n; k && row < m->scroll + rows; k--, row++) {
            if(k < n) {
                char* stop = lines[k];
                while(stop > lines[k - 1] && stop[-1] == ' ') {
                    stop--;
                }
                *stop = 0;
            }
            snprintf(visible[row % 5], 64, "%.63s", lines[k - 1]);
            states[row % 5] = msg->status;
            first[row % 5] = k == 1;
            last[row % 5] = k == n;
        }
    }
    if(row < m->scroll + rows && m->scroll) {
        m->scroll = row > rows ? row - rows : 0;
    }
    for(unsigned i = m->scroll; i < row; i++) {
        int y = (m->reading ? 62 : 44) - 10 * (i - m->scroll);
        bool outgoing = states[i % 5] != Incoming;
        const char* body = visible[i % 5];
        canvas_draw_str(c, 7, y, body);
        if(outgoing && last[i % 5]) {
            draw_status(c, states[i % 5], y);
        }
        if(!outgoing && first[i % 5]) {
            canvas_draw_disc(c, 2, y - 4, 1);
        }
    }
    if(total > rows) {
        scroll_track(c, total, rows, total - rows - m->scroll);
    }
    bool compose = r->ready && writable_channel(m);
    if(!row) {
        m->reading = false;
        canvas_draw_rframe(c, 54, 17, 20, 12, 3);
        canvas_draw_line(c, 57, 28, 57, 32);
        canvas_draw_line(c, 57, 32, 61, 28);
        for(int x = 59; x < 70; x += 5) {
            canvas_draw_disc(c, x, 23, 1);
        }
        canvas_draw_str_aligned(
            c,
            64,
            40,
            AlignCenter,
            AlignCenter,
            m->busy      ? "Close USB-UART Bridge" :
            m->mc.paused ? "Phone connected" :
            !r->ready ? (m->mode == ModeAuto ? "Detecting radio..." : "Connecting to radio...") :
            needs_region(m) ? "Choose a LoRa preset" :
            mt_tx_off(m)    ? "Transmit disabled" :
                              "No messages yet");
    }
    if(!m->reading) {
        elements_button_left(c, "Chats");
        if(compose) {
            elements_button_center(c, "Type");
        } else if(needs_region(m)) {
            elements_button_center(c, "Preset");
        }
        elements_button_right(c, "Setup");
    }
}
static void chat_label(Model* m, uint32_t peer, uint8_t ch, char* out, size_t size) {
    if(peer != BROADCAST) {
        label(&m->r, peer, out, size);
    } else if(m->active == ModeMC && ch < MC_CHANNEL_CAP && m->mc.names[ch][0]) {
        snprintf(out, size, "%s", m->mc.names[ch]);
    } else if(m->active != ModeMC && ch < 8 && m->r.mt_names[ch][0]) {
        snprintf(out, size, "%s", m->r.mt_names[ch]);
    } else if(ch || m->active == ModeMC) {
        snprintf(out, size, "Channel %u", ch);
    } else {
        snprintf(out, size, "Primary");
    }
}
#include "pair_draw.h"
#include "node_draw.h"
static void draw(Canvas* c, void* ctx) {
    Model* m = ctx;
    Radio* r = &m->r;
    char title[32], status[24], s[48];
    canvas_clear(c);
    canvas_set_font(c, FontSecondary);
    unsigned unread = 0;
    for(unsigned i = 0; i < r->total; i++) {
        unread += recent(r, i)->unseen;
    }
    if(m->page == Chat) {
        chat_label(m, m->target, m->channel, title, sizeof(title));
        if(!r->ready && !r->self) {
            snprintf(title, sizeof(title), "MeshTalk");
        }
        if(needs_region(m)) {
            snprintf(status, sizeof(status), "Set preset");
        } else if(mt_tx_off(m)) {
            snprintf(status, sizeof(status), "TX off");
        } else if(m->unsent) {
            snprintf(status, sizeof(status), "Draft");
        } else if(m->mc.paused) {
            snprintf(status, sizeof(status), "BLE");
        } else if(!r->ready) {
            snprintf(
                status,
                sizeof(status),
                m->busy     ? "Busy" :
                r->rebooted ? "Reboot" :
                              "Linking");
        } else if(m->history.error) {
            snprintf(status, sizeof(status), "SD error");
        } else if(!writable_channel(m)) {
            snprintf(status, sizeof(status), "Read only");
        } else if(unread) {
            snprintf(status, sizeof(status), "%u new", unread);
        } else {
            snprintf(status, sizeof(status), "%s", m->target != BROADCAST ? "DM" : "");
        }
        if(!m->busy) {
            snprintf(
                s,
                sizeof(s),
                "%s%s%s",
                status,
                *status ? " " : "",
                m->active == ModeMC ? "MC" : "MT");
            snprintf(status, sizeof(status), "%.23s", s);
        }
        header(c, title, status);
        timeline(c, m);
    } else if(m->page == QuickList) {
        chat_label(m, m->target, m->channel, title, sizeof(title));
        while(*title && canvas_string_width(c, title) > 85) {
            title[strlen(title) - 1] = 0;
        }
        header(
            c,
            "Quick",
            m->phrase_error      ? m->phrase_error :
            !r->ready            ? "Offline" :
            !writable_channel(m) ? "Read only" :
                                   title);
        quick_rows(c, m);
    } else if(m->page == QuickManage || m->page == QuickDelete) {
        bool del = m->page == QuickDelete;
        header(c, del ? "Delete message?" : "Quick message", "");
        compact_row(c, 0, m->phrases.items[m->phrase], false);
        compact_row(c, 1, del ? "Cancel" : "Edit", !m->remove_yes);
        compact_row(c, 2, "Delete", m->remove_yes);
        elements_button_center(
            c,
            m->remove_yes ? (del ? "Delete" : "Next") :
            del           ? "Cancel" :
                            "Edit");
    } else if(m->page == Permissions) {
        permissions_draw(c, m);
    } else if(m->page == Settings) {
        header(c, "Settings", m->mode_error ? "SD error" : mode_names[m->mode]);
        unsigned total = setting_count(m->active);
        const unsigned rows = 5;
        unsigned first = list_start(m->section, total, rows);
        for(unsigned i = 0; i < rows && first + i < total; i++) {
            list_row(c, i, rows, setting_at(m->active, first + i)->label, m->section == first + i);
        }
        scroll_track(c, total, rows, first);
    } else if(m->page == Pairing) {
        pair_draw(c, m);
    } else if(m->page >= MtProfile && m->page <= MtResult) {
        mt_draw(c, m);
    } else if(m->page >= RfEdit && m->page <= RfResult) {
        rf_draw(c, m);
    } else if(m->page == RadioMode) {
        header(c, "Radio mode", m->mode_error ? "SD error" : "APP only");
        for(unsigned i = 0; i < 3; i++) {
            snprintf(s, sizeof(s), "%s%s", i == m->mode ? "* " : "  ", mode_names[i]);
            compact_row(c, i, s, m->menu == i);
        }
        elements_button_center(c, "Save & reconnect");
    } else if(m->page == RadioInfo) {
        header(
            c,
            "Radio info",
            needs_region(m) ? "Set region" :
            mt_tx_off(m)    ? "TX off" :
            r->ready        ? "Linked" :
            m->busy         ? "Busy" :
            m->mc.paused    ? "BLE" :
                              "Offline");
        if(m->active == ModeMC && r->ready && m->mc.frequency_khz) {
            MC* mc = &m->mc;
            snprintf(
                s,
                sizeof(s),
                "MC v%u   %lu.%03lu MHz",
                mc->version,
                (unsigned long)(mc->frequency_khz / 1000),
                (unsigned long)(mc->frequency_khz % 1000));
            compact_row(c, 0, s, false);
            snprintf(
                s,
                sizeof(s),
                "BW %lu.%03lu  SF%u  4/%u",
                (unsigned long)(mc->bandwidth_hz / 1000),
                (unsigned long)(mc->bandwidth_hz % 1000),
                mc->sf,
                mc->cr);
            compact_row(c, 1, s, false);
            snprintf(
                s,
                sizeof(s),
                "TX %d / %d dBm  Err %lu",
                mc->power,
                mc->max_power,
                (unsigned long)r->errors);
        } else if(m->active == ModeMT && r->ready && r->lora_valid) {
            const char *reg = r->region ? "Other" : "Unset", *preset = "Custom";
            for(unsigned i = 0; i < COUNT_OF(mt_regions); i++) {
                if(mt_regions[i].id == r->region) {
                    reg = mt_regions[i].name;
                }
            }
            if(r->preset) {
                for(unsigned i = 0; i < COUNT_OF(mt_presets); i++) {
                    if(mt_presets[i].id == mt_preset_id(r)) {
                        preset = mt_presets[i].name;
                    }
                }
            }
            snprintf(s, sizeof(s), "MT %s / %s", reg, preset);
            compact_row(c, 0, s, false);
            snprintf(
                s,
                sizeof(s),
                "Primary %s   Nodes %u",
                r->configured_channels & 1 ? "on" : "off",
                r->count);
            compact_row(c, 1, s, false);
            snprintf(s, sizeof(s), "UART 115200  Err %lu", (unsigned long)r->errors);
        } else {
            compact_row(
                c,
                0,
                m->active == ModeMT && r->ready ? "Missing LoRa config" : mode_names[m->active],
                false);
            snprintf(s, sizeof(s), "UART 115200  Err %lu", (unsigned long)r->errors);
            compact_row(c, 1, s, false);
            snprintf(s, sizeof(s), "Contacts: %u%s", r->count, r->full ? " (full)" : "");
        }
        compact_row(c, 2, s, false);
        elements_button_center(c, "Reconnect");
    } else if(m->page == MeshAlerts) {
        bool pending = m->alert_op || m->save == Applying || m->save == Verifying;
        bool valid = r->ready && r->ext_valid && !pending && m->owner == r->self;
        header(
            c,
            "Radio alerts",
            m->alert_op == AlertRead ? "Reading" :
            pending                  ? "Saving" :
            m->save == Unconfirmed   ? "Check" :
            m->dirty                 ? "Edited" :
            m->save == Saved         ? "Saved" :
            m->active == ModeMC      ? "MC" :
                                       "MT");
        if(!valid) {
            line(
                c,
                34,
                pending  ? "Waiting for radio..." :
                r->ready ? "Unavailable. OK: retry" :
                           "Connecting...",
                false);
        } else {
            uint8_t flags = m->dirty ? m->draft_flags : r->ext_flags;
            const char* items[] = {"Notifications", "Message LED", "Msg buzzer"};
            const char* tones[] = {"Short", "Double", "Chime", "Custom", "--"};
            for(unsigned i = 0; i < 3; i++) {
                list_columns(c, i, 5, items[i], flags & (1u << i) ? "On" : "Off", m->menu == i);
            }
            list_columns(
                c,
                3,
                5,
                "Buzzer tone",
                tones[m->dirty ? m->draft_tone : r->ext_tone],
                m->menu == 3);
            list_row(
                c,
                4,
                5,
                m->dirty               ? "Apply to radio" :
                m->save == Unconfirmed ? "Not confirmed" :
                (flags & 1)            ? "Radio settings" :
                                         "All alerts disabled",
                m->menu == 4);
        }
    } else if(m->page == Alerts) {
        header(
            c,
            "Flipper alerts",
            m->save_error                    ? "SD error" :
            m->menu >= 3 && !(m->alerts & 2) ? "Buzzer off" :
                                               "");
        const char* options[] = {"Blue LED", "Buzzer", "Vibration", "Channels", "Direct msg"};
        for(unsigned i = 0; i < COUNT_OF(options); i++) {
            if(i < 3) {
                snprintf(s, sizeof(s), "%s", (m->alerts & (1u << i)) ? "On" : "Off");
            } else {
                snprintf(
                    s, sizeof(s), "< %s >", sounds[i == 3 ? m->channel_tone : m->dm_tone].name);
            }
            list_columns(c, i, 5, options[i], s, m->menu == i);
        }
    } else if(m->page == Updating) {
        header(c, "Contacts", "");
        line(c, 32, m->failed ? "Change not confirmed" : "Updating contacts...", false);
        label(r, m->selected, s, sizeof(s));
        line(c, 48, s, false);
    } else if(m->page == ClearPrompt || m->page == ClearResult || m->page == Actions) {
        chat_label(m, m->selected, m->selected_channel, title, sizeof(title));
        bool channel = m->selected == BROADCAST;
        Contact* p = channel ? NULL : contact(r, m->selected);
        if(channel && strncmp(title, "Channel ", 8)) {
            snprintf(s, sizeof(s), "#%u %.24s", m->selected_channel, title);
            snprintf(title, sizeof(title), "%.30s", s);
        }
        unsigned count = selected_count(m);
        if(m->page == ClearPrompt) {
            header(c, "Clear history?", channel ? "Channel" : "DM");
            if(p) {
                snprintf(s, sizeof(s), "%04lX", (unsigned long)(p->id & 0xffff));
                list_columns(c, 0, 5, *p->name ? p->name : "Unknown", s, false);
            } else {
                list_row(c, 0, 5, title, false);
            }
            snprintf(s, sizeof(s), "%u message%s on Flipper", count, count == 1 ? "" : "s");
            list_row(c, 1, 5, s, false);
            list_row(c, 2, 5, "Cannot be undone", false);
            list_row(c, 3, 5, "Cancel", !m->remove_yes);
            list_row(c, 4, 5, "Clear local history", m->remove_yes);
        } else if(m->page == ClearResult) {
            header(
                c,
                m->deleted_contact ? "Contact deleted" : "Local history",
                channel ? "Channel" : "DM");
            list_row(c, 0, 4, title, false);
            list_row(c, 1, 4, m->clear_result, false);
            snprintf(s, sizeof(s), "%u", count);
            list_columns(c, 2, 4, "Remaining", s, false);
            list_row(c, 3, 4, "Back to Chats", true);
        } else if((!channel && !p) || m->owner != r->self) {
            header(c, "Chats", "");
            line(c, 35, "Chat unavailable", false);
        } else {
            uint8_t* value = channel ? channel_override(m, m->selected_channel) :
                                       peer_override(m, m->selected, false);
            bool inherit = !value || !*value;
            const char* tone = sounds[selected_sound(m)].name;
            const char* hint = channel ? "Channel" : "DM";
            if(m->menu == 1) {
                hint = !(m->alerts & 2) ? "Buzzer off" : tone;
            } else if(m->menu == 2) {
                hint = "Local only";
            } else if(m->menu == 5) {
                hint = "On radio";
            }
            header(c, title, m->tone_full ? "Tone list full" : m->save_error ? "SD error" : hint);
            const char* items[] = {
                "Open chat",
                "Tone",
                "Clear history",
                "Node details",
                p && p->favorite ? "Remove favorite" : "Add favorite",
                "Delete contact",
                "Permissions"};
            unsigned total = channel ? 3 : COUNT_OF(items) - (m->active != ModeMC);
            unsigned rows = channel ? 4 : 5;
            unsigned first = list_start(m->menu, total, rows);
            for(unsigned i = first; i < total && i < first + rows; i++) {
                if(i == 1) {
                    snprintf(s, sizeof(s), "< %s >", inherit ? "Default" : tone);
                } else if(i == 2) {
                    snprintf(s, sizeof(s), count ? "(%u) >" : "Empty", count);
                } else if(i == 0 || i == 3 || i >= 5) {
                    snprintf(s, sizeof(s), ">");
                } else {
                    s[0] = 0;
                }
                list_columns(c, i - first, rows, items[i], *s ? s : NULL, m->menu == i);
            }
            scroll_track(c, total, rows, first);
        }
    } else if(m->page == Details || m->page == DeletePrompt) {
        Contact* p = contact(r, m->selected);
        label(r, m->selected, title, sizeof(title));
        snprintf(s, sizeof(s), "!%08lX", (unsigned long)m->selected);
        if(p && m->active == ModeMC) {
            const uint8_t* key = m->mc.keys[p - r->nodes];
            snprintf(
                s,
                sizeof(s),
                "Key %02X%02X%02X%02X%02X%02X",
                key[0],
                key[1],
                key[2],
                key[3],
                key[4],
                key[5]);
        }
        if(!p || r->self != m->owner) {
            header(c, "Contacts", "");
            line(c, 35, "Contact unavailable", false);
        } else if(m->page == Details) {
            node_draw(c, m, p, s);
        } else {
            header(c, "Delete contact?", "Radio");
            list_row(c, 0, 5, title, false);
            list_row(c, 1, 5, s, false);
            list_row(c, 2, 5, "Also erases local DMs", false);
            list_row(c, 3, 5, "Cancel", !m->remove_yes);
            list_row(c, 4, 5, "Delete contact + DMs", m->remove_yes);
        }
    } else {
        uint8_t list[MC_CHANNEL_CAP];
        unsigned nc = channels(r, list), count = nc + r->count;
        if(!count) {
            header(c, "Chats", "");
            line(c, 35, r->ready ? "No chats configured" : "Syncing...", false);
            return;
        }
        unsigned sel = MIN(m->node, count - 1);
        snprintf(status, sizeof(status), "%u/%u", (uint8_t)(sel + 1), (uint8_t)count);
        header(c, "Chats", status);
        unsigned first = list_start(sel, count, 4);
        for(unsigned i = first; i < count && i < first + 4; i++) {
            uint32_t peer = i < nc ? BROADCAST : r->nodes[i - nc].id;
            uint8_t ch = i < nc ? list[i] : 0;
            bool fresh = false;
            for(unsigned j = 0; j < r->total; j++) {
                Message* msg = recent(r, j);
                if(msg->unseen && matches_chat(m, msg, peer, ch)) {
                    fresh = true;
                }
            }
            if(i >= nc) {
                contact_row(c, i - first, &r->nodes[i - nc], fresh, sel == i);
                continue;
            }
            chat_label(m, peer, ch, title, sizeof(title));
            snprintf(s, sizeof(s), "%s%s", fresh ? "* " : "", title);
            snprintf(status, sizeof(status), "#%u", ch);
            list_columns(c, i - first, 4, s, status, sel == i);
        }
        if(count > 4) {
            scroll_track_at(c, count, 4, sel, count - 1);
        }
    }
}
static void receive(FuriHalSerialHandle* h, FuriHalSerialRxEvent e, void* ctx) {
    App* a = ctx;
    if(e & FuriHalSerialRxEventData) {
        uint8_t b = furi_hal_serial_async_rx(h);
        if(!furi_stream_buffer_send(a->rx, &b, 1, 0)) {
            __atomic_fetch_add(&a->drops, 1, __ATOMIC_RELAXED);
        }
    }
}
static void sync_radio(App* a, Model* m) {
    if(!a->uart || m->active == ModeMC) {
        return;
    }
    m->heartbeat_misses = 0;
    static const uint8_t req[] = {0x94, 0xc3, 0, 2, 0x18, 1};
    m->r.ready = false;
    m->r.rebooted = false;
    m->r.ble = (PairConfig){0};
    m->r.ext_valid = false;
    m->r.lora_valid = false;
    m->r.owner_valid = false;
    m->r.state = 0;
    m->activity = m->last = furi_get_tick();
    furi_hal_serial_tx(a->uart, req, sizeof(req));
}
// Only one parser owns Radio.buf at a time. Neither probe sends a mesh packet.
static bool connect_protocol(App* a, Model* m, Protocol next) {
    if(!a->uart || m->editing) {
        return false;
    }
    Radio* r = &m->r;
    if(r->self && r->history_dirty) {
        history_io(&m->history, r, true);
        if(r->history_dirty) {
            m->mode_error = true;
            return false;
        }
    }
    m->history = (History){0};
    m->active = next;
    if(m->page == Pairing) {
        memset(&m->bt, 0, sizeof(m->bt));
    }
    m->alert_op = AlertIdle;
    if(m->section >= setting_count(next)) {
        m->section = 0;
    }
    m->linked = false;
    m->advert_pending = false;
    m->save = Idle;
    m->dirty = false;
    m->target = BROADCAST;
    m->channel = m->node = m->scroll = 0;
    m->reading = false;
    m->unsent = false;
    m->selected = m->owner = m->draft_owner = m->phrase_owner = 0;
    if(m->page != RadioMode && m->page != Settings && m->page != RadioInfo && m->page != Alerts &&
       m->page != QuickList && m->page != QuickManage && m->page != QuickDelete) {
        m->page = Chat;
    }
    m->probe_started = m->activity = m->last = furi_get_tick();
    furi_stream_buffer_reset(a->rx);
    if(next == ModeMC) {
        uint8_t frame[MC_TX_CAP];
        size_t n = mc_start(&m->mc, r, frame, m->last);
        m->mc.zone = m->clock_zone;
        if(n) {
            furi_hal_serial_tx(a->uart, frame, n);
        }
    } else {
        memset(r, 0, sizeof(*r));
        memset(&m->mc, 0, sizeof(m->mc));
        sync_radio(a, m);
    }
    return true;
}
static bool receive_pending(App* a, Model* m, unsigned* newest) {
    Radio* r = &m->r;
    uint8_t chunk[RxChunkSize];
    bool changed = false;
    for(unsigned i = 0; i < RxCapacity / RxChunkSize; i++) {
        size_t n = furi_stream_buffer_receive(a->rx, chunk, sizeof(chunk), 0);
        if(!n) {
            break;
        }
        changed = true;
        m->activity = furi_get_tick();
        r->wall_clock = furi_hal_rtc_get_timestamp();
        for(size_t j = 0; j < n; j++) {
            if(m->active == ModeMC) {
                mc_feed(&m->mc, r, chunk[j], m->activity);
                if(r->self) {
                    r->mc_identity = m->mc.self;
                }
                r->configured_channels = m->mc.channels;
            } else if(feed(r, chunk[j])) {
                m->heartbeat_misses = 0;
            }
            if(r->self && m->history.owner != r->self) {
                m->target = BROADCAST;
                m->scroll = m->node = m->channel = 0;
                m->reading = false;
                m->unsent = false;
                history_io(&m->history, r, false);
                *newest = r->newest;
                if(m->active != ModeMC && m->page == Chat) {
                    mark_read(m);
                }
            }
        }
    }
    // An interrupt between a separate read and reset would lose drops.
    r->errors += __atomic_exchange_n(&a->drops, 0, __ATOMIC_RELAXED);
    return changed;
}
static void finish_session(App* a, Model* m) {
    if(a->uart) {
        // End the local PhoneAPI session before the receiver goes away. Otherwise
        // the radio can dequeue incoming messages to an unattended UART.
        if(m->active == ModeMT) {
            static const uint8_t disconnect[] = {0x94, 0xc3, 0, 2, 0x20, 1};
            furi_hal_serial_tx(a->uart, disconnect, sizeof(disconnect));
            furi_hal_serial_tx_wait_complete(a->uart);
        }
        // Accept in-flight frames without polling another message from MeshCore.
        unsigned newest = m->r.newest;
        for(unsigned i = 0; i < 5; i++) {
            furi_delay_ms(25);
            if(!receive_pending(a, m, &newest) && i && !m->r.state) {
                break;
            }
        }
        furi_hal_serial_async_rx_stop(a->uart);
        receive_pending(a, m, &newest);
    }
    history_io(&m->history, &m->r, true);
}
static void alert_request(App* a, Model* m, bool write) {
    Radio* r = &m->r;
    uint8_t frame[132];
    size_t n = 0;
    m->alert_at = furi_get_tick();
    m->save = Idle;
    if(!write) {
        m->owner = r->self;
        m->dirty = false;
        m->menu = 0;
        if(m->active == ModeMC) {
            r->ext_valid = false;
        } else {
            r->ext_tone = 4;
        }
    }
    if(!a->uart || !r->ready || m->owner != r->self) {
        m->save = Unconfirmed;
        return;
    }
    if(m->active == ModeMC) {
        n = mc_alerts(&m->mc, r, frame, m->alert_at, write, m->draft_flags, m->draft_tone);
        if(n) {
            m->alert_op = write ? AlertWrite : AlertRead;
        }
    } else if(!write || m->draft_tone != r->ext_tone) {
        n = mt_ringtone(r, frame, furi_hal_random_get() | 1, write ? m->draft_tone : 3);
        if(n) {
            m->alert_op = write ? ToneDelay : AlertRead;
        }
    } else if(m->draft_flags == r->ext_flags) {
        m->save = Saved;
        m->dirty = false;
        m->menu = 0;
        return;
    } else {
        n = write_external(r, frame, furi_hal_random_get() | 1, m->draft_flags);
        if(n) {
            m->requested = m->draft_flags;
            m->save = Applying;
            m->activity = m->applied = m->alert_at;
            m->dirty = false;
            m->menu = 0;
            r->ready = false;
        }
    }
    if(n) {
        furi_hal_serial_tx(a->uart, frame, n);
    } else {
        m->save = Unconfirmed;
    }
}
static bool alert_tick(App* a, Model* m, uint32_t now) {
    Radio* r = &m->r;
    if(!m->alert_op) {
        return false;
    }
    uint32_t age = now - m->alert_at;
    bool valid = a->uart && r->ready && m->owner == r->self;
    if(valid && age < furi_ms_to_ticks(5000)) {
        if(m->active == ModeMC) {
            if(!m->mc.result) {
                return false;
            }
            valid = m->mc.result == 1 && r->ext_valid;
        } else if(m->alert_op == ToneDelay) {
            if(age < furi_ms_to_ticks(450)) {
                return false;
            }
            uint8_t frame[80];
            size_t n = mt_ringtone(r, frame, furi_hal_random_get() | 1, 3);
            if(n) {
                furi_hal_serial_tx(a->uart, frame, n);
                m->alert_op = ToneVerify;
                return false;
            }
            valid = false;
        } else if(r->tone_query) {
            return false;
        }
    } else {
        valid = false;
    }
    r->tone_query = 0;
    bool write = m->alert_op != AlertRead;
    m->alert_op = AlertIdle;
    if(write && valid && m->draft_tone == r->ext_tone && m->active == ModeMT) {
        alert_request(a, m, true);
        return true;
    }
    if(write) {
        valid = valid && r->ext_flags == m->draft_flags && r->ext_tone == m->draft_tone;
        m->dirty = false;
        m->menu = 0;
    }
    m->save = valid ? (write ? Saved : Idle) : Unconfirmed;
    return true;
}
static void radio_popup(App* a, const char* status, const char* title) {
    popup_set_header(a->popup, status, 64, 23, AlignCenter, AlignCenter);
    popup_set_text(a->popup, title, 64, 42, AlignCenter, AlignCenter);
    if(!a->advert_visible) {
        a->advert_visible = true;
        view_dispatcher_switch_to_view(a->vd, 2);
    }
    a->popup_at = furi_get_tick();
}
#include "pair_ui.h"
// Local UART only. Neither extension requests a reply or takes over the phone session.
static void meshtalk_report_battery(App* app, Protocol protocol, uint32_t now) {
    if(!app->uart || !app->power || protocol == ModeAuto) {
        app->battery_protocol = ModeAuto;
        return;
    }
    if(protocol == app->battery_protocol && now - app->battery_at < furi_ms_to_ticks(30000)) {
        return;
    }
    app->battery_at = now;
    app->battery_protocol = protocol;
    PowerInfo info = {0};
    power_get_info(app->power, &info);
    if(!info.gauge_is_ok || info.charge > 100) {
        return;
    }
    if(protocol == ModeMC) {
        const uint8_t frame[] = {'<', 4, 0, 0xf4, 0x41, 1, info.charge};
        furi_hal_serial_tx(app->uart, frame, sizeof(frame));
    } else {
        // ToRadio field 2047, length-delimited: 'B', version, charge percentage.
        const uint8_t frame[] = {0x94, 0xc3, 0, 6, 0xfa, 0x7f, 3, 0x42, 1, info.charge};
        furi_hal_serial_tx(app->uart, frame, sizeof(frame));
    }
}

static void tick(void* ctx) {
    App* a = ctx;
    Model* m = view_get_model(a->view);
    Radio* r = &m->r;
    unsigned newest = r->newest;
    bool was_ready = r->ready;
    bool changed = receive_pending(a, m, &newest);
    if(newest != r->newest) {
        if(m->alerts & 1) {
            notification_message(a->notify, &sequence_blink_blue_100);
        }
        incoming_sound(a, m, newest);
        if(m->alerts & 4) {
            notification_message(a->notify, &sequence_single_vibro);
        }
        if(!m->editing && m->page == Chat && !m->scroll) {
            mark_read(m);
        }
    }
    if(r->ready && !m->linked) {
        m->linked = true;
        if(m->active == ModeMC && m->target == BROADCAST) {
            m->channel = home_channel(r);
            if(m->page == Chat && !m->scroll) {
                mark_read(m);
            }
        }
        if(m->preferred != m->active) {
            m->preferred = m->active;
            radio_preferences(m, true);
        }
    }
    if(!was_ready && r->ready && m->active != ModeMC) {
        unsigned first = 0;
        for(unsigned i = 0; i < r->count; i++) {
            if(r->nodes[i].favorite) {
                Contact favorite = r->nodes[i];
                memmove(r->nodes + first + 1, r->nodes + first, (i - first) * sizeof(Contact));
                r->nodes[first++] = favorite;
            }
        }
    }
    if(m->page == Updating && !m->failed) {
        uint32_t wait = furi_get_tick() - m->started;
        bool core = m->active == ModeMC;
        if(!core && !m->checking && wait > furi_ms_to_ticks(900)) {
            m->checking = true;
            r->refresh = true;
            sync_radio(a, m);
        } else if(
            (core ? m->mc.result != 0 : (m->checking && r->ready)) ||
            wait > furi_ms_to_ticks(25000)) {
            Contact* p = contact(r, m->selected);
            bool ok =
                (!core || m->mc.result > 0) && r->ready && !r->refresh && r->self == m->owner &&
                (m->action == RemoveNode ? (!p && (core || !r->full)) :
                                           (p && p->favorite == (m->action == FavoriteNode)));
            m->failed = !ok;
            if(ok) {
                uint8_t list[MC_CHANNEL_CAP];
                if(p) {
                    m->node = channels(r, list) + (p - r->nodes);
                } else {
                    if(m->target == m->selected) {
                        m->target = BROADCAST;
                        m->channel = home_channel(r);
                        m->scroll = 0;
                        m->unsent = false;
                    }
                    m->deleted_contact = true;
                    if(selected_count(m) || m->history.blocked) {
                        m->clear_result = clear_selected(m);
                        if(selected_count(m) || r->history_dirty || m->history.blocked) {
                            m->page = ClearResult;
                        }
                    }
                }
                if(m->page == Updating) {
                    m->deleted_contact = false;
                    m->page = Chats;
                }
            }
            changed = true;
        }
    }
    uint32_t now = furi_get_tick();
    if(m->active != ModeMC) {
        changed |= expire_messages(r, now, furi_ms_to_ticks(8000), furi_ms_to_ticks(90000));
    }
    uint32_t age = now - m->last;
    uint32_t elapsed = furi_get_tick() - m->applied;
    if(m->page == Pairing && m->active == ModeMC && m->bt.step == BtWrite) {
        // The module reboots after a verified write. Do not poll the old session.
    } else if(m->active == ModeMC && a->uart) {
        uint8_t frame[MC_TX_CAP];
        TelemState before = m->mc.telemetry.state;
        size_t n = mc_poll(&m->mc, r, frame, now);
        changed |= before != m->mc.telemetry.state;
        if(m->page == Permissions && m->permissions.state == Verifying &&
           (m->mc.result || !r->ready || now - m->started > furi_ms_to_ticks(12000))) {
            m->permissions.state =
                m->mc.result == 1 && r->ready && r->self == m->owner ? Saved : Unconfirmed;
            changed = true;
        }
        if(m->page == RfResult && m->save == Verifying &&
           (m->mc.result || elapsed > furi_ms_to_ticks(12000))) {
            m->save = m->mc.result == 1 && r->ready && r->self == m->owner ? Saved : Unconfirmed;
            changed = true;
        }
        if(n) {
            furi_hal_serial_tx(a->uart, frame, n);
        }
        changed |= n != 0 || was_ready != r->ready || r->history_dirty;
    } else if(
        r->rebooted && a->uart &&
        (now - m->activity >= furi_ms_to_ticks(350) || now - m->last > furi_ms_to_ticks(3000))) {
        if(m->page == MtResult) {
            m->reset_seen = true;
        }
        sync_radio(a, m);
        if(m->save == Applying) {
            m->save = Verifying;
        }
        changed = true;
    } else if(m->save == Applying && elapsed > furi_ms_to_ticks(6500)) {
        sync_radio(a, m);
        m->save = Verifying;
        changed = true;
    } else if(m->save == Verifying && (r->ready || elapsed > furi_ms_to_ticks(25000))) {
        bool matched = m->page == Pairing ?
                           r->self == m->owner && pair_equal(r->ble, m->bt.draft) :
                       m->page == MtResult ? mt_verified(m) :
                       m->page == RfResult ? rf_verified(m) :
                                             r->self == m->owner && r->ext_valid &&
                                                 r->ext_flags == m->requested;
        m->save = r->ready && matched ? Saved : Unconfirmed;
        if(m->page == MtResult && m->mt_action == MtReset && needs_region(m)) {
            m->target = BROADCAST;
            m->channel = m->scroll = m->node = 0;
            m->reading = false;
            m->unsent = false;
        }
        changed = true;
    } else if(
        !r->ready && a->uart && m->save != Applying &&
        (now - m->activity > furi_ms_to_ticks(8000) || age > furi_ms_to_ticks(25000))) {
        sync_radio(a, m);
        changed = true;
    } else if(a->uart && r->ready && age > furi_ms_to_ticks(m->heartbeat_misses ? 5000 : 30000)) {
        const uint8_t heartbeat[] = {0x94, 0xc3, 0, 2, 0x3a, 0};
        if(++m->heartbeat_misses <= 2) {
            furi_hal_serial_tx(a->uart, heartbeat, sizeof(heartbeat));
        }
        m->last = furi_get_tick();
    }
    if(m->page == ClearPrompt && (newest != r->newest || m->clear_count != selected_count(m))) {
        m->clear_count = selected_count(m);
        m->remove_yes = false;
        changed = true;
    }
    bool refresh = m->mc.resume || (m->mc.paused && now - m->mc.since > furi_ms_to_ticks(30000));
    bool lost =
        m->active == ModeMC ?
            refresh || m->mc.failed ||
                (!m->mc.paused && !m->mc.detected &&
                 now - m->probe_started > furi_ms_to_ticks(2200)) :
            m->heartbeat_misses > 2 ||
                (!r->self && now - m->probe_started > furi_ms_to_ticks(2200)) ||
                (!m->linked && !r->ready && now - m->probe_started > furi_ms_to_ticks(30000));
    if(lost) {
        r->ready = false;
    }
    if(a->uart && lost && !m->editing &&
       ((m->mc.resume && !m->history.error) || now - m->probe_started >= furi_ms_to_ticks(1500))) {
        Protocol next = refresh             ? ModeMC :
                        m->mode == ModeAuto ? (m->active == ModeMC ? ModeMT : ModeMC) :
                                              m->mode;
        if(!connect_protocol(a, m, next)) {
            m->probe_started = now;
        }
        changed = true;
    }
    if(r->self && r->history_dirty && !m->history.blocked &&
       now - m->history.last >= furi_ms_to_ticks(m->history.error ? 5000 : 500)) {
        m->history.last = now;
        history_io(&m->history, r, true);
        changed = true;
    }
    changed |= alert_tick(a, m, now);
    if(m->page == Pairing) {
        changed |= pair_tick(a, m, now);
    }
    bool pending = m->advert_pending;
    bool accepted = pending && m->mc.result > 0;
    bool finished = pending &&
                    (m->mc.result || !r->ready || now - m->started >= furi_ms_to_ticks(10000));
    if(finished) {
        m->advert_pending = false;
    }
    bool can_report = r->ready || (m->active == ModeMC && m->mc.paused);
    Protocol battery_protocol = can_report ? m->active : ModeAuto;
    view_commit_model(a->view, changed);
    meshtalk_report_battery(a, battery_protocol, now);
    if(finished) {
        radio_popup(a, accepted ? "Accepted" : "Not confirmed", "MeshCore advert");
    } else if(
        a->advert_visible && !pending && furi_get_tick() - a->popup_at >= furi_ms_to_ticks(1000)) {
        a->advert_visible = false;
        view_dispatcher_switch_to_view(a->vd, 0);
    }
}
static bool send_text(App* a, Model* m, const char* text) {
    if(*text && m->r.ready && a->uart && writable_channel(m)) {
        uint8_t frame[MC_TX_CAP];
        uint32_t id = furi_hal_random_get() | 1;
        if(m->active == ModeMC) {
            size_t n = mc_send(
                &m->mc,
                &m->r,
                frame,
                furi_get_tick(),
                furi_hal_rtc_get_timestamp(),
                id,
                m->target,
                m->channel,
                text);
            if(!n) {
                return false;
            }
            furi_hal_serial_tx(a->uart, frame, n);
            m->scroll = 0;
            return true;
        }
        size_t n = encode(frame, m->target, id, m->channel, text);
        if(n) {
            furi_hal_serial_tx(a->uart, frame, n);
            record_msg(
                &m->r,
                m->target,
                id,
                m->target != BROADCAST,
                Submitted,
                (Slice){(const uint8_t*)text, strlen(text)});
            recent(&m->r, 0)->channel = m->channel;
            recent(&m->r, 0)->sent_at = furi_get_tick();
            m->scroll = 0;
            return true;
        }
    }
    return false;
}
static void typed(void* ctx) {
    App* a = ctx;
    Model* m = view_get_model(a->view);
    m->editing = false;
    m->unsent = *m->draft && (m->draft_owner != m->r.self || !send_text(a, m, m->draft));
    mark_read(m);
    view_commit_model(a->view, true);
    view_dispatcher_switch_to_view(a->vd, 0);
}
static void phrase_saved(void* ctx) {
    App* a = ctx;
    Model* m = view_get_model(a->view);
    m->editing = false;
    m->page = QuickList;
    if(!phrase_valid(m->phrase_text)) {
        m->phrase_error = "Empty message";
    } else if(!phrases_change(&m->phrases, m->phrase, m->phrase_text)) {
        m->phrase_error = "SD error: not saved";
    } else {
        m->phrase_error = NULL;
    }
    view_commit_model(a->view, true);
    view_dispatcher_switch_to_view(a->vd, 0);
}
static void phrase_edit(App* a, Model* m) {
    bool add = m->phrase == m->phrases.count;
    strcpy(m->phrase_text, add ? "" : m->phrases.items[m->phrase]);
    m->editing = true;
    text_input_reset(a->keyboard);
    text_input_set_header_text(a->keyboard, add ? "Add quick message" : "Edit quick message");
    text_input_set_result_callback(
        a->keyboard, phrase_saved, a, m->phrase_text, sizeof(m->phrase_text), false);
}
static void change_node(App* a, Model* m, NodeAction action) {
    uint8_t frame[MC_TX_CAP];
    size_t n = 0;
    if(a->uart && m->owner == m->r.self && m->r.ready) {
        n = m->active == ModeMC ?
                mc_manage(&m->mc, &m->r, frame, furi_get_tick(), m->selected, action) :
                manage_node(&m->r, frame, furi_hal_random_get() | 1, m->selected, action);
    }
    m->page = Updating;
    m->failed = !n || !a->uart || m->owner != m->r.self;
    if(m->failed) {
        return;
    }
    m->action = action;
    if(action == RemoveNode && m->active == ModeMC) {
        memcpy(m->deleted_key, frame + 4, sizeof(m->deleted_key));
    }
    m->checking = false;
    m->started = furi_get_tick();
    furi_hal_serial_tx(a->uart, frame, n);
}
static bool input(InputEvent* e, void* ctx) {
    if(e->key == InputKeyBack) {
        return false;
    }
    bool down = e->key == InputKeyDown, vertical = down || e->key == InputKeyUp;
    bool hold = e->type == InputTypeLong && e->key == InputKeyOk;
    if(!hold && e->type != InputTypeShort && !(vertical && e->type == InputTypeRepeat)) {
        return true;
    }
    App* a = ctx;
    if(a->advert_visible) {
        return true;
    }
    const char* notice = NULL;
    Model* m = view_get_model(a->view);
    Radio* r = &m->r;
    if(hold) {
        if(m->page == MtProfile && m->active == ModeMT && m->r.ready && m->r.region &&
           m->owner == r->self) {
            m->page = RfEdit;
            m->menu = 0;
            m->dirty = false;
            rf_begin(m);
        } else if(m->page == Alerts) {
            if(m->menu >= 3) {
                play_tone(a, m->menu == 3 ? m->channel_tone : m->dm_tone);
            } else if(m->menu == 1) {
                play_tone(a, 1);
            } else if(m->menu == 2) {
                notification_message(a->notify, &sequence_single_vibro);
            } else {
                notification_message(a->notify, &sequence_blink_blue_100);
            }
        } else if(m->page == Actions && m->menu == 1) {
            play_tone(a, selected_sound(m));
        } else if(m->page == MtReset && m->remove_yes) {
            mt_apply(a, m);
        } else if(m->page == Chat) {
            m->page = QuickList;
            m->phrase = 0;
            m->phrase_offset = 0;
            m->phrase_owner = r->self;
        } else if(m->page == QuickList && m->phrase < m->phrases.count) {
            m->phrase_offset = 0;
            m->page = QuickManage;
            m->remove_yes = false;
        } else if(m->page == Chats) {
            uint8_t list[MC_CHANNEL_CAP];
            unsigned nc = channels(r, list);
            if(m->node < nc + r->count) {
                m->selected = m->node < nc ? BROADCAST : r->nodes[m->node - nc].id;
                m->selected_channel = m->node < nc ? list[m->node] : 0;
                m->owner = r->self;
                m->tone_full = false;
                m->menu = 0;
                m->page = Actions;
            }
        }
    } else if(m->page == QuickList) {
        unsigned count = m->phrases.count;
        unsigned rows = count + (count < QUICK_CAP);
        m->phrase_error = NULL;
        if(vertical) {
            m->phrase_offset = 0;
            m->phrase = (m->phrase + (down ? 1 : rows - 1)) % rows;
        } else if(
            e->key == InputKeyRight && m->phrase < count &&
            m->phrase_offset + 10 < strlen(m->phrases.items[m->phrase])) {
            m->phrase_offset += 10;
        } else if(e->key == InputKeyLeft && m->phrase_offset) {
            m->phrase_offset -= 10;
        } else if(e->key == InputKeyOk) {
            if(m->phrase == count) {
                phrase_edit(a, m);
            } else if(!r->ready || !a->uart) {
                m->phrase_error = "Offline: not sent";
            } else if(m->phrase_owner != r->self) {
                m->phrase_error = "Reopen quick list";
            } else if(send_text(a, m, m->phrases.items[m->phrase])) {
                m->page = Chat;
            } else {
                m->phrase_error = "Not sent";
            }
        }
    } else if(m->page == QuickManage || m->page == QuickDelete) {
        if(vertical && e->type == InputTypeShort) {
            m->remove_yes = !m->remove_yes;
        } else if(e->key == InputKeyOk) {
            if(m->page == QuickDelete) {
                if(m->remove_yes && !phrases_change(&m->phrases, m->phrase, NULL)) {
                    m->phrase_error = "SD error: not deleted";
                }
                m->page = QuickList;
            } else if(m->remove_yes) {
                m->remove_yes = false;
                m->page = QuickDelete;
            } else {
                phrase_edit(a, m);
            }
        }
    } else if(m->page == Updating) {
        if(m->failed && e->key == InputKeyOk) {
            m->page = Chats;
        }
    } else if(m->page == ClearResult) {
        if(e->key == InputKeyOk) {
            m->deleted_contact = false;
            m->page = Chats;
        }
    } else if(m->page == ClearPrompt) {
        if(vertical && e->type == InputTypeShort && m->clear_count) {
            m->remove_yes = !m->remove_yes;
        } else if(e->key == InputKeyOk) {
            if(m->remove_yes) {
                m->clear_result = clear_selected(m);
                m->page = ClearResult;
            } else {
                m->page = Actions;
            }
        }
    } else if(m->page == Actions) {
        bool channel = m->selected == BROADCAST;
        Contact* p = channel ? NULL : contact(r, m->selected);
        m->tone_full = false;
        if(m->owner != r->self || (!channel && !p)) {
            m->page = Chats;
        } else if(vertical) {
            m->menu = rf_cycle(m->menu, 0, channel ? 2 : m->active == ModeMC ? 6 : 5, down);
        } else if(
            m->menu == 1 &&
            (e->key == InputKeyLeft || e->key == InputKeyRight || e->key == InputKeyOk)) {
            uint8_t* value = channel ? channel_override(m, m->selected_channel) :
                                       peer_override(m, m->selected, true);
            if(value) {
                *value = rf_cycle(*value, 0, COUNT_OF(sounds), e->key != InputKeyLeft);
                m->save_error = !preferences(m, true);
                play_tone(a, selected_sound(m));
            } else {
                m->tone_full = true;
            }
        } else if(e->key == InputKeyOk) {
            if(!m->menu) {
                m->target = m->selected;
                m->channel = channel ? m->selected_channel : p->channel;
                m->scroll = 0;
                m->reading = false;
                m->unsent = false;
                m->page = Chat;
            } else if(m->menu == 2) {
                m->remove_yes = false;
                m->clear_count = selected_count(m);
                if(m->clear_count) {
                    m->page = ClearPrompt;
                } else {
                    m->clear_result = "No messages to clear";
                    m->page = ClearResult;
                }
            } else if(p && m->menu == 3) {
                m->detail = m->sensor_row = 0;
                m->query_busy = false;
                m->page = Details;
            } else if(p && m->menu == 4) {
                change_node(a, m, p->favorite ? UnfavoriteNode : FavoriteNode);
            } else if(p && m->menu == 5) {
                m->remove_yes = false;
                m->page = DeletePrompt;
            } else if(p && m->menu == 6 && m->active == ModeMC) {
                permissions_open(m, p);
            }
        }
    } else if(m->page == DeletePrompt || m->page == Details) {
        Contact* p = contact(r, m->selected);
        if(!p || m->owner != r->self) {
            m->page = Chats;
        } else if(m->page == DeletePrompt) {
            if(vertical && e->type == InputTypeShort) {
                m->remove_yes = !m->remove_yes;
            } else if(e->key == InputKeyOk) {
                if(m->remove_yes) {
                    change_node(a, m, RemoveNode);
                } else {
                    m->page = Actions;
                }
            }
        } else if(m->page == Details) {
            Telemetry* t = &m->mc.telemetry;
            if(e->key == InputKeyOk && m->active == ModeMC) {
                bool same = !memcmp(t->key, m->mc.keys[p - r->nodes], 32);
                uint8_t frame[MC_TX_CAP];
                size_t n = 0;
                if(a->uart && !(same && t->state == TelemReady && m->detail != 2)) {
                    n = mc_telemetry(&m->mc, r, frame, furi_get_tick(), p);
                }
                if(n) {
                    furi_hal_serial_tx(a->uart, frame, n);
                }
                m->query_busy = !n &&
                                !(same && (t->state == TelemSending || t->state == TelemWaiting ||
                                           (t->state == TelemReady && m->detail != 2)));
                m->detail = 2;
                m->sensor_row = 0;
            } else if(e->key == InputKeyOk) {
                m->page = Actions;
            } else if(vertical && m->detail == 2) {
                if(down && m->sensor_row + 3 < t->count) {
                    m->sensor_row++;
                }
                if(!down && m->sensor_row) {
                    m->sensor_row--;
                }
            } else if(vertical || e->key == InputKeyRight || e->key == InputKeyLeft) {
                m->detail = m->detail == 0 ? 1 : 0;
            }
        }
    } else if(m->page == Chat) {
        if(e->key == InputKeyLeft) {
            uint8_t list[MC_CHANNEL_CAP];
            unsigned nc = channels(r, list);
            for(unsigned i = 0; i < nc; i++) {
                if(m->target == BROADCAST && list[i] == m->channel) {
                    m->node = i;
                }
            }
            Contact* peer = contact(r, m->target);
            if(peer) {
                m->node = nc + (peer - r->nodes);
            }
            m->page = Chats;
        } else if(e->key == InputKeyRight) {
            m->page = Settings;
        } else if(vertical) {
            if(!m->reading) {
                for(unsigned i = 0; i < r->total; i++) {
                    if(matches_chat(m, recent(r, i), m->target, m->channel)) {
                        m->reading = true;
                        break;
                    }
                }
            } else if(!down) {
                m->scroll++;
            } else if(m->scroll) {
                m->scroll--;
            }
        } else if(e->key == InputKeyOk && needs_region(m)) {
            mt_open_region(m);
        } else if(e->key == InputKeyOk && r->ready && writable_channel(m)) {
            m->editing = true;
            m->draft_owner = r->self;
            if(!m->unsent) {
                m->draft[0] = 0;
            }
            text_input_reset(a->keyboard);
            text_input_set_header_text(
                a->keyboard,
                m->target != BROADCAST            ? "Send direct message" :
                m->channel || m->active == ModeMC ? "Send to channel" :
                                                    "Send to primary");
            text_input_set_result_callback(
                a->keyboard, typed, a, m->draft, sizeof(m->draft), false);
        }
    } else if(m->page == Settings) {
        if(vertical) {
            m->section = rf_cycle(m->section, 0, setting_count(m->active) - 1, down);
        } else if(e->key == InputKeyOk || e->key == InputKeyRight) {
            const Setting* item = setting_at(m->active, m->section);
            m->page = m->active == ModeMC ? item->mc : item->mt;
            if(m->page == SendAdvert) {
                m->page = Settings;
                if(e->key == InputKeyOk) {
                    uint8_t frame[MC_TX_CAP];
                    m->started = furi_get_tick();
                    size_t n = a->uart && r->ready ? mc_advert(&m->mc, r, frame, m->started) : 0;
                    m->advert_pending = n != 0;
                    if(n) {
                        furi_hal_serial_tx(a->uart, frame, n);
                    }
                    notice = n ? "Sending..." : "Not sent";
                }
            }
            m->menu = m->page == RadioMode ? m->mode : 0;
            m->remove_yes = false;
            m->owner = r->self;
            m->dirty = false;
            if(m->page == Permissions) {
                permissions_open(m, NULL);
            }
            if(m->page == MeshAlerts) {
                alert_request(a, m, false);
            }
            if(m->page == RfEdit || m->page == RfPower || m->page == McDevice) {
                rf_begin(m);
            }
            if(m->page == MtDevice || m->page == MtProfile) {
                mt_begin(m);
            }
        } else {
            m->page = Chat;
        }
    } else if(m->page == Permissions) {
        notice = permissions_input(a, m, e);
    } else if(m->page == Pairing) {
        pair_input(a, m, e);
    } else if(
        e->key == InputKeyOk &&
        ((m->page == MtDevice && m->menu == 3) || (m->page == McDevice && m->menu == 2))) {
        pair_open(a, m);
    } else if(m->page >= MtProfile && m->page <= MtResult) {
        mt_input(a, m, e);
    } else if(m->page >= RfEdit && m->page <= RfResult) {
        rf_input(a, m, e);
    } else if(m->page == RadioMode || m->page == RadioInfo) {
        if(m->page == RadioMode && vertical) {
            m->menu = (m->menu + (down ? 1 : 2)) % 3;
        } else if(e->key == InputKeyLeft) {
            m->page = Settings;
        } else if(e->key == InputKeyOk && m->save != Applying && m->save != Verifying) {
            Protocol mode = m->page == RadioMode ? (Protocol)m->menu : m->mode;
            if(!a->uart || connect_protocol(a, m, mode == ModeAuto ? m->preferred : mode)) {
                m->mode = mode;
                radio_preferences(m, true);
                if(!m->mode_error) {
                    m->page = Chat;
                }
            }
        }
    } else if(m->page == MeshAlerts) {
        if(m->alert_op || m->save == Applying || m->save == Verifying) {
            // One radio operation at a time.
        } else if(e->key == InputKeyLeft) {
            m->page = Settings;
        } else if(r->ready && r->ext_valid && m->owner == r->self) {
            unsigned rows = m->dirty ? 5 : 4;
            if(vertical) {
                m->menu = (m->menu + (down ? 1 : rows - 1)) % rows;
            } else if(e->key == InputKeyOk && m->menu < 4) {
                if(!m->dirty) {
                    m->draft_flags = r->ext_flags;
                    m->draft_tone = r->ext_tone;
                }
                if(m->menu == 3) {
                    m->draft_tone = m->draft_tone >= 2 ? 0 : m->draft_tone + 1;
                } else {
                    m->draft_flags ^= 1u << m->menu;
                }
                m->dirty = m->draft_flags != r->ext_flags || m->draft_tone != r->ext_tone;
                m->save = Idle;
            } else if(e->key == InputKeyOk && m->dirty) {
                alert_request(a, m, true);
            }
        } else if(e->key == InputKeyOk) {
            alert_request(a, m, false);
        }
    } else if(m->page == Alerts) {
        if(vertical) {
            m->menu = rf_cycle(m->menu, 0, 4, down);
        } else if(e->key == InputKeyOk || e->key == InputKeyLeft || e->key == InputKeyRight) {
            if(m->menu < 3) {
                uint8_t bit = 1u << m->menu;
                if(e->key == InputKeyOk) {
                    m->alerts ^= bit;
                } else if(e->key == InputKeyRight) {
                    m->alerts |= bit;
                } else {
                    m->alerts &= ~bit;
                }
            } else {
                uint8_t* tone = m->menu == 3 ? &m->channel_tone : &m->dm_tone;
                *tone = rf_cycle(*tone, 0, COUNT_OF(sounds) - 1, e->key != InputKeyLeft);
                play_tone(a, *tone);
            }
            m->save_error = !preferences(m, true);
        }
    } else {
        uint8_t list[MC_CHANNEL_CAP];
        unsigned nc = channels(r, list), count = nc + r->count;
        if(!count) {
            m->page = Chat;
            view_commit_model(a->view, true);
            return true;
        }
        m->node = MIN(m->node, count - 1);
        if(vertical) {
            m->node = (m->node + (down ? 1 : count - 1)) % count;
        } else if(e->key == InputKeyOk) {
            bool group = m->node < nc;
            m->target = group ? BROADCAST : r->nodes[m->node - nc].id;
            m->channel = group ? list[m->node] : r->nodes[m->node - nc].channel;
            m->scroll = 0;
            m->reading = false;
            m->unsent = false;
            m->page = Chat;
        } else {
            m->page = Chat;
        }
    }
    if(m->page == Chat && !m->scroll) {
        mark_read(m);
    }
    bool edit = m->editing;
    bool permissions = m->page == Permissions;
    view_commit_model(a->view, true);
    if(notice) {
        radio_popup(a, notice, permissions ? "Permissions" : "MeshCore advert");
    }
    if(edit) {
        view_dispatcher_switch_to_view(a->vd, 1);
    }
    return true;
}
static bool back(void* ctx) {
    App* a = ctx;
    if(a->advert_visible) {
        return true;
    }
    Model* m = view_get_model(a->view);
    bool edit = m->editing;
    bool stay = edit || m->page != Chat || m->target != BROADCAST ||
                m->channel != home_channel(&m->r) || m->scroll;
    if(edit) {
        m->editing = false;
    } else if(m->page == Permissions) {
        if(m->permissions.state != Verifying) {
            m->page = m->permissions.personal ? Actions : Settings;
        }
    } else if(m->page == Pairing) {
        pair_back(m);
    } else if(m->page >= MtProfile && m->page <= MtResult) {
        mt_back(m);
    } else if(m->page == RfClock) {
        m->page = McDevice;
        m->menu = 3;
        m->rf_error = NULL;
    } else if(m->page == RfFrequency || m->page == RfConfirm || m->page == RfRegions) {
        m->page = m->name_edit ? McDevice : m->power_edit ? RfPower : RfEdit;
        m->rf_error = NULL;
    } else if(m->page == RfEdit || m->page == RfPower || m->page == McDevice || m->page == RfResult) {
        if(m->save != Applying && m->save != Verifying) {
            m->page = Settings;
            m->save = Idle;
        }
    } else if(m->page == QuickManage || m->page == QuickDelete) {
        m->page = QuickList;
    } else if(m->page == Actions || m->page == ClearResult || (m->page == Updating && m->failed)) {
        m->deleted_contact = false;
        m->page = Chats;
    } else if(m->page == Details && m->detail == 2) {
        m->detail = 0;
    } else if(m->page == DeletePrompt || m->page == Details || m->page == ClearPrompt) {
        m->page = Actions;
    } else if(m->page == Updating) { /* Wait for the radio snapshot. */
    } else if(m->page == MeshAlerts && (m->alert_op || m->save == Applying || m->save == Verifying)) {
        // Wait for readback.
    } else if(
        m->page == MeshAlerts || m->page == Alerts || m->page == RadioMode ||
        m->page == RadioInfo) {
        m->page = Settings;
    } else if(m->page != Chat) {
        m->page = Chat;
    } else if(m->scroll) {
        m->scroll = 0;
    } else {
        m->reading = false;
        m->target = BROADCAST;
        m->channel = home_channel(&m->r);
        m->node = 0;
        m->unsent = false;
    }
    if(m->page == Chat && !m->scroll) {
        mark_read(m);
    }
    view_commit_model(a->view, true);
    if(edit) {
        view_dispatcher_switch_to_view(a->vd, 0);
    }
    return stay;
}
int32_t gat_mesh_main(void* arg) {
    UNUSED(arg);
    App a = {0};
    Gui* gui = furi_record_open(RECORD_GUI);
    a.notify = furi_record_open(RECORD_NOTIFICATION);
    a.power = furi_record_open(RECORD_POWER);
    a.vd = view_dispatcher_alloc();
    a.view = view_alloc();
    a.keyboard = text_input_alloc();
    a.popup = popup_alloc();
    view_allocate_model(a.view, ViewModelTypeLocking, sizeof(Model));
    view_set_context(a.view, &a);
    view_set_draw_callback(a.view, draw);
    view_set_input_callback(a.view, input);
    a.rx = furi_stream_buffer_alloc(RxCapacity, 1);
    a.uart = furi_hal_serial_control_acquire(FuriHalSerialIdUsart);
    Model* m = view_get_model(a.view);
    memset(m, 0, sizeof(*m));
    if(!phrases_io(&m->phrases, false)) {
        m->phrase_error = "SD read error";
    }
    m->target = BROADCAST;
    m->alerts = 1;
    m->channel_tone = 1;
    m->dm_tone = 3;
    preferences(m, false);
    m->busy = !a.uart;
    radio_preferences(m, false);
    if(a.uart) {
        furi_hal_serial_init(a.uart, 115200);
        furi_hal_serial_async_rx_start(a.uart, receive, &a, false);
        connect_protocol(&a, m, m->mode == ModeAuto ? m->preferred : m->mode);
    }
    view_commit_model(a.view, false);
    view_dispatcher_set_event_callback_context(a.vd, &a);
    view_dispatcher_set_navigation_event_callback(a.vd, back);
    view_dispatcher_set_tick_event_callback(a.vd, tick, 25);
    view_dispatcher_add_view(a.vd, 0, a.view);
    view_dispatcher_add_view(a.vd, 1, text_input_get_view(a.keyboard));
    view_dispatcher_add_view(a.vd, 2, popup_get_view(a.popup));
    view_dispatcher_attach_to_gui(a.vd, gui, ViewDispatcherTypeFullscreen);
    view_dispatcher_switch_to_view(a.vd, 0);
    view_dispatcher_run(a.vd);
    m = view_get_model(a.view);
    finish_session(&a, m);
    view_commit_model(a.view, false);
    if(a.uart) {
        furi_hal_serial_deinit(a.uart);
        furi_hal_serial_control_release(a.uart);
    }
    furi_stream_buffer_free(a.rx);
    view_dispatcher_remove_view(a.vd, 2);
    popup_free(a.popup);
    view_dispatcher_remove_view(a.vd, 1);
    view_dispatcher_remove_view(a.vd, 0);
    text_input_free(a.keyboard);
    view_free(a.view);
    view_dispatcher_free(a.vd);
    furi_record_close(RECORD_POWER);
    furi_record_close(RECORD_NOTIFICATION);
    furi_record_close(RECORD_GUI);
    return 0;
}
