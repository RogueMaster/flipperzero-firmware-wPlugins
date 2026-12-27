// SPDX-License-Identifier: GPL-3.0-only
// Huddle, a plugin: one Flipper makes a private channel with a random key and puts it on
// its radio; friends tap the Flipper (Channels: + Join by NFC, or a phone) to add it to
// theirs. A group channel in ten seconds, no typing, no QR code.
#include "../src/mt_channels.h"
#include "../src/mt_icons.h"
#include "../src/mt_link.h"
#include "../src/mt_nfc.h"
#include "../src/mt_plugin.h"
#include "../src/mt_view_chirpy.h"
#include "../src/mt_view_header.h"

#include <furi_hal_random.h>
#include <gui/elements.h>

#define MT_HUDDLE_URL_LEN  160
#define MT_HUDDLE_DATA_LEN 180

typedef struct {
    const MtPluginHost* host;
    View* view;
    MtNfcTag* tag;
    uint8_t* data;
    size_t size;
} MtHuddle;

typedef struct {
    bool started;
    bool on_radio; // the radio took it
    char name[MT_CHANNEL_SET_NAME_LEN];
} MtHuddleModel;

static void mt_huddle_draw(Canvas* canvas, void* _model) {
    MtHuddleModel* vm = _model;
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    mt_view_header_draw(canvas, "Huddle", NULL);
    if(!vm->started) {
        canvas_draw_str(canvas, 0, 24, "A private channel");
        canvas_draw_str(canvas, 0, 34, "for those here,");
        canvas_draw_str(canvas, 0, 44, "joined by a tap.");
        elements_button_center(canvas, "Start");
        mt_view_chirpy_draw(canvas, MT_CHIRPY_X, false);
        return;
    }
    char line[32];
    snprintf(line, sizeof(line), "#%s", vm->name);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 0, 25, line);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, 0, 37, vm->on_radio ? "On this radio." : "No radio to add it to.");
    canvas_draw_str(canvas, 0, 49, "Friends tap here:");
    canvas_draw_str(canvas, 0, 59, "Channels > Join");
    mt_view_chirpy_draw(canvas, MT_CHIRPY_X, true);
}

// A channel of its own: "Huddle" and four hex digits, a 32-byte random key (AES-256).
static void mt_huddle_start(MtHuddle* h) {
    MtChannelSet* set = malloc(sizeof(MtChannelSet));
    memset(set, 0, sizeof(*set));
    uint8_t key[32];
    furi_hal_random_fill_buf(key, sizeof(key));
    char name[MT_CHANNEL_SET_NAME_LEN];
    snprintf(name, sizeof(name), "Huddle%02X%02X", key[0], key[1]);
    // ChannelSettings: psk = 2, name = 3.
    MtChannelSettings* ch = &set->channels[0];
    size_t n = mt_pb_put_key(ch->bytes, 2, 2, sizeof(key));
    memcpy(ch->bytes + n, key, sizeof(key));
    n += sizeof(key);
    n += mt_pb_put_key(ch->bytes + n, 3, 2, (uint32_t)strlen(name));
    memcpy(ch->bytes + n, name, strlen(name));
    n += strlen(name);
    ch->len = (uint8_t)n;
    set->count = 1;
    set->add = true;

    // On this radio...
    MtChannelPlan* plan = malloc(sizeof(MtChannelPlan));
    MtModel* m = h->host->model;
    mt_model_lock(m);
    bool ready = m->link == MtLinkReady;
    uint32_t num = m->my_node_num;
    mt_channel_plan_add(plan, set, m->channel_roles, m->channel_settings);
    mt_model_unlock(m);
    bool on_radio = ready && plan->added && h->host->apply_channels(h->host->app, plan);
    free(plan);

    // ...and as a tag: a channel link that adds, for the others.
    uint8_t raw[MT_CHANNEL_SETTINGS_LEN + 8];
    char* url = malloc(MT_HUDDLE_URL_LEN);
    size_t raw_len = mt_channel_set_encode(set, raw, sizeof(raw));
    h->data = malloc(MT_HUDDLE_DATA_LEN);
    if(raw_len && mt_link_make(MtLinkChannels, true, raw, raw_len, url, MT_HUDDLE_URL_LEN)) {
        h->size = mt_link_tag_data(url, h->data, MT_HUDDLE_DATA_LEN);
    }
    free(url);
    free(set);
    if(h->size) h->tag = mt_nfc_tag_start(h->data, h->size, num);
    with_view_model(
        h->view,
        MtHuddleModel * vm,
        {
            vm->started = true;
            vm->on_radio = on_radio;
            strlcpy(vm->name, name, sizeof(vm->name));
        },
        true);
}

static bool mt_huddle_input(InputEvent* event, void* context) {
    MtHuddle* h = context;
    if(event->type != InputTypeShort || event->key != InputKeyOk) return false;
    bool started = false;
    with_view_model(h->view, MtHuddleModel * vm, { started = vm->started; }, false);
    if(!started) mt_huddle_start(h);
    return true;
}

static void* mt_huddle_alloc(const MtPluginHost* host) {
    mt_icon_logo = host->logo;
    mt_icon_chirpy = host->chirpy;
    for(int part = 0; part < MtChirpyPartCount; part++) {
        mt_icon_chirpy_parts[part] = host->chirpy_parts[part];
    }
    mt_chirpy_mood_from = host->chirpy_mood;
    MtHuddle* h = malloc(sizeof(MtHuddle));
    memset(h, 0, sizeof(MtHuddle));
    h->host = host;
    h->view = view_alloc();
    view_allocate_model(h->view, ViewModelTypeLocking, sizeof(MtHuddleModel));
    with_view_model(h->view, MtHuddleModel * vm, { memset(vm, 0, sizeof(*vm)); }, false);
    view_set_context(h->view, h);
    view_set_draw_callback(h->view, mt_huddle_draw);
    view_set_input_callback(h->view, mt_huddle_input);
    return h;
}

static View* mt_huddle_view(void* context) {
    return ((MtHuddle*)context)->view;
}

static void mt_huddle_free(void* context) {
    MtHuddle* h = context;
    mt_nfc_tag_stop(h->tag);
    view_free(h->view);
    free(h->data);
    free(h);
}

static void mt_huddle_tick(void* context) {
    MtHuddle* h = context;
    with_view_model(h->view, MtHuddleModel * vm, { UNUSED(vm); }, true);
}

static const MtPluginApi mt_huddle_api = {
    .alloc = mt_huddle_alloc,
    .get_view = mt_huddle_view,
    .free = mt_huddle_free,
    .tick = mt_huddle_tick,
};

MT_PLUGIN_DEFINE(mt_plugin_huddle_ep, mt_huddle_api)
