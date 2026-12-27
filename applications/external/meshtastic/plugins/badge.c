// SPDX-License-Identifier: GPL-3.0-only
// Badge mode, a plugin: your name large, with Chirpy, the Flipper being your contact tag the
// whole time; and a count of the contacts collected by tapping other badges. On top, a tag
// hunt: a found tag holding "hunt:<name>" posts a check-in to the Hunt channel (or the
// primary one).
//
// NFC cannot be a tag and read one at once: the badge is a tag for a second and a bit, then
// a reader for a moment, round and round, with a random lag so that two badges held
// together soon catch each other the right way round.
#include "../src/mt_contact.h"
#include "../src/mt_emoji.h"
#include "../src/mt_text.h"
#include "../src/mt_font_big.h"
#include "../src/mt_icons.h"
#include "../src/mt_link.h"
#include "../src/mt_nfc.h"
#include "../src/mt_plugin.h"
#include "../src/mt_view_chirpy.h"

#include <furi_hal_random.h>
#include <storage/storage.h>

#define TAG                "MtBadge"
#define MT_BADGE_FILE      APP_DATA_PATH("badge.txt")
#define MT_BADGE_FLAG_STOP (1 << 8)
#define MT_BADGE_MAX_SEEN  64 // contacts and hunt tags remembered, to count each once
#define MT_BADGE_DATA_LEN  400
#define MT_BADGE_HUNT      "hunt:"
#define MT_BADGE_READ_MS   300 // a reader this long each round, enough to read an NTAG215

typedef struct {
    const MtPluginHost* host;
    View* view;
    FuriThread* thread;
    uint8_t* data; // the contact tag's data area
    size_t size;
    uint32_t my_num;
    // seen before (thread only): node numbers, and hunt tag names hashed
    uint32_t seen[MT_BADGE_MAX_SEEN];
    uint8_t seen_count;
} MtBadge;

typedef struct {
    char short_name[MT_SHORT_NAME_LEN];
    bool short_is_emoji; // then it is drawn as the emoji's picture, twice its size
    uint16_t short_emoji;
    char long_name[MT_LONG_NAME_LEN];
    uint16_t contacts;
    uint16_t found;
    char news[28]; // what the last tap did, for a while
    uint32_t news_tick;
} MtBadgeModel;

static uint32_t mt_badge_hash(const char* s) {
    uint32_t h = 2166136261u; // FNV-1a, with the top bit set: not a node number's room
    for(; *s; s++)
        h = (h ^ (uint8_t)*s) * 16777619u;
    return h | 0x80000000u;
}

static bool mt_badge_seen(MtBadge* b, uint32_t key) {
    for(uint8_t i = 0; i < b->seen_count; i++) {
        if(b->seen[i] == key) return true;
    }
    return false;
}

// The file: a line for each contact collected ("c <num>") and hunt tag found ("h <name>").
static void mt_badge_remember(MtBadge* b, char kind, uint32_t key, const char* text) {
    if(b->seen_count < MT_BADGE_MAX_SEEN) b->seen[b->seen_count++] = key;
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    if(storage_file_open(file, MT_BADGE_FILE, FSAM_WRITE, FSOM_OPEN_APPEND)) {
        char line[48];
        int n = kind == 'c' ? snprintf(line, sizeof(line), "c %08lx\n", (unsigned long)key) :
                              snprintf(line, sizeof(line), "h %s\n", text);
        storage_file_write(file, line, (size_t)n);
    }
    storage_file_close(file);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
}

static void mt_badge_load(MtBadge* b, uint16_t* contacts, uint16_t* found) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    *contacts = *found = 0;
    if(storage_file_open(file, MT_BADGE_FILE, FSAM_READ, FSOM_OPEN_EXISTING)) {
        char line[48];
        size_t n = 0;
        char c;
        while(storage_file_read(file, &c, 1) == 1) {
            if(c != '\n') {
                if(n < sizeof(line) - 1) line[n++] = c;
                continue;
            }
            line[n] = '\0';
            n = 0;
            if(line[0] == 'c' && line[1] == ' ') {
                uint32_t num = strtoul(line + 2, NULL, 16);
                if(!mt_badge_seen(b, num) && b->seen_count < MT_BADGE_MAX_SEEN) {
                    b->seen[b->seen_count++] = num;
                    (*contacts)++;
                }
            } else if(line[0] == 'h' && line[1] == ' ') {
                uint32_t key = mt_badge_hash(line + 2);
                if(!mt_badge_seen(b, key) && b->seen_count < MT_BADGE_MAX_SEEN) {
                    b->seen[b->seen_count++] = key;
                    (*found)++;
                }
            }
        }
    }
    storage_file_close(file);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
}

static void mt_badge_news(MtBadge* b, const char* news, bool contact, bool hunt) {
    with_view_model(
        b->view,
        MtBadgeModel * vm,
        {
            strlcpy(vm->news, news, sizeof(vm->news));
            vm->news_tick = furi_get_tick();
            if(contact) vm->contacts++;
            if(hunt) vm->found++;
        },
        true);
}

// The hunt channel: one named Hunt, else the primary.
static uint8_t mt_badge_hunt_channel(MtModel* m) {
    uint8_t channel = 0;
    mt_model_lock(m);
    for(uint8_t i = 0; i < MT_CHANNEL_SLOTS; i++) {
        if(m->channel_roles[i] && strcasecmp(m->channels[i], "hunt") == 0) channel = i;
    }
    mt_model_unlock(m);
    return channel;
}

// Badge thread: a tag that was read.
static void mt_badge_read(MtBadge* b, const uint8_t* data, size_t size) {
    MtContact* contact = malloc(sizeof(MtContact));
    char url[64];
    if(mt_contact_from_tag(data, size, contact) == MtContactOk) {
        if(contact->num != b->my_num && !mt_badge_seen(b, contact->num)) {
            mt_badge_remember(b, 'c', contact->num, NULL);
            b->host->collect_contact(b->host->app, contact);
            char news[72];
            snprintf(
                news,
                sizeof(news),
                "+ %s",
                contact->long_name[0] ? contact->long_name : "a contact");
            mt_badge_news(b, news, true, false);
        }
    } else if(
        mt_link_tag_uri(data, size, url, sizeof(url)) &&
        strncmp(url, MT_BADGE_HUNT, sizeof(MT_BADGE_HUNT) - 1) == 0 &&
        url[sizeof(MT_BADGE_HUNT) - 1]) {
        const char* name = url + sizeof(MT_BADGE_HUNT) - 1;
        uint32_t key = mt_badge_hash(name);
        if(!mt_badge_seen(b, key)) {
            mt_badge_remember(b, 'h', key, name);
            char text[80];
            snprintf(text, sizeof(text), "Found %s (hunt)", name);
            b->host->post_text(
                b->host->app, MT_BROADCAST, mt_badge_hunt_channel(b->host->model), text);
            char news[72];
            snprintf(news, sizeof(news), "Found %s!", name);
            mt_badge_news(b, news, false, true);
        }
    }
    free(contact);
}

static int32_t mt_badge_thread(void* context) {
    MtBadge* b = context;
    while(true) {
        // A tag for a while...
        MtNfcTag* tag = b->size ? mt_nfc_tag_start(b->data, b->size, b->my_num) : NULL;
        uint32_t ms = 1200 + furi_hal_random_get() % 900;
        uint32_t flags = furi_thread_flags_wait(MT_BADGE_FLAG_STOP, FuriFlagWaitAny, ms);
        mt_nfc_tag_stop(tag);
        if(!(flags & FuriFlagError) && (flags & MT_BADGE_FLAG_STOP)) break;
        // ...then a reader, for a moment. (Its buffers only then: the tag's are gone.)
        uint8_t* buf = malloc(MT_NFC_READ_MAX);
        bool stopped;
        size_t len =
            mt_nfc_read_once(buf, MT_NFC_READ_MAX, MT_BADGE_READ_MS, MT_BADGE_FLAG_STOP, &stopped);
        if(len) mt_badge_read(b, buf, len);
        free(buf);
        if(stopped) break;
    }
    return 0;
}

static void mt_badge_draw(Canvas* canvas, void* _model) {
    MtBadgeModel* vm = _model;
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    // The short name as large as fits beside Chirpy: three times for up to five letters.
    uint8_t xbm[MT_EMOJI_BYTES];
    if(vm->short_is_emoji && mt_emoji_picture(vm->short_emoji, xbm)) {
        for(uint8_t row = 0; row < MT_EMOJI_SIZE; row++) {
            uint16_t bits = (uint16_t)(xbm[row * 2] | (xbm[row * 2 + 1] << 8));
            for(uint8_t col = 0; bits; col++, bits >>= 1) {
                if(bits & 1) canvas_draw_box(canvas, 1 + col * 2, row * 2, 2, 2);
            }
        }
    }
    size_t len = vm->short_is_emoji ? 0 : strlen(vm->short_name);
    uint8_t scale = len * MT_FONT_BIG_WIDTH * 3 <= 84 ? 3 : 2;
    if(!vm->short_is_emoji) mt_font_big_draw(canvas, 1, 2, scale, vm->short_name);
    canvas_set_font(canvas, FontPrimary);
    char line[MT_LONG_NAME_LEN];
    strlcpy(line, vm->long_name, sizeof(line));
    for(size_t n = strlen(line); n && canvas_string_width(canvas, line) > 84;)
        line[--n] = '\0';
    canvas_draw_str(canvas, 1, 37, line);
    canvas_set_font(canvas, FontSecondary);
    bool fresh = vm->news[0] && furi_get_tick() - vm->news_tick < furi_ms_to_ticks(8000);
    if(fresh) {
        canvas_draw_str(canvas, 1, 50, vm->news);
    } else {
        canvas_draw_str(canvas, 1, 50, "Tap badges to swap");
    }
    snprintf(line, sizeof(line), "%u met", vm->contacts);
    if(vm->found)
        snprintf(line + strlen(line), sizeof(line) - strlen(line), "  %u found", vm->found);
    canvas_draw_str(canvas, 1, 62, line);
    mt_view_chirpy_draw(canvas, MT_CHIRPY_X, true);
}

static void* mt_badge_alloc(const MtPluginHost* host) {
    mt_icon_logo = host->logo;
    mt_icon_chirpy = host->chirpy;
    for(int part = 0; part < MtChirpyPartCount; part++) {
        mt_icon_chirpy_parts[part] = host->chirpy_parts[part];
    }
    mt_chirpy_mood_from = host->chirpy_mood;
    MtBadge* b = malloc(sizeof(MtBadge));
    memset(b, 0, sizeof(MtBadge));
    b->host = host;
    b->view = view_alloc();
    view_allocate_model(b->view, ViewModelTypeLocking, sizeof(MtBadgeModel));
    view_set_draw_callback(b->view, mt_badge_draw);

    // Who this is, and its contact link as a tag.
    MtModel* m = host->model;
    uint8_t raw[MT_MY_CONTACT_LEN];
    char* url = malloc(MT_CONTACT_URL_LEN);
    char short_name[MT_SHORT_NAME_LEN] = "?", long_name[MT_LONG_NAME_LEN] = "";
    uint16_t short_emoji = 0;
    bool short_is_emoji = false;
    mt_model_lock(m);
    size_t raw_len = m->my_contact_len;
    memcpy(raw, m->my_contact, raw_len);
    b->my_num = m->my_node_num;
    MtNode* me = mt_model_my_node(m);
    if(me) {
        strlcpy(short_name, me->short_name, sizeof(short_name));
        strlcpy(long_name, me->long_name, sizeof(long_name));
        short_is_emoji = mt_text_emoji_at(mt_model_node_short(m, me), &short_emoji);
    }
    mt_model_unlock(m);
    b->data = malloc(MT_BADGE_DATA_LEN);
    if(raw_len && mt_contact_link(raw, raw_len, url, MT_CONTACT_URL_LEN)) {
        b->size = mt_contact_tag_data(url, b->data, MT_BADGE_DATA_LEN);
    }
    free(url);

    uint16_t contacts, found;
    mt_badge_load(b, &contacts, &found);
    with_view_model(
        b->view,
        MtBadgeModel * vm,
        {
            memset(vm, 0, sizeof(MtBadgeModel));
            strlcpy(vm->short_name, short_name, sizeof(vm->short_name));
            vm->short_is_emoji = short_is_emoji;
            vm->short_emoji = short_emoji;
            strlcpy(vm->long_name, long_name, sizeof(vm->long_name));
            vm->contacts = contacts;
            vm->found = found;
        },
        true);
    b->thread = furi_thread_alloc_ex("MtBadge", 1536, mt_badge_thread, b); // 0.5 KB seen used
    furi_thread_start(b->thread);
    return b;
}

static View* mt_badge_view(void* context) {
    return ((MtBadge*)context)->view;
}

static void mt_badge_free(void* context) {
    MtBadge* b = context;
    furi_thread_flags_set(furi_thread_get_id(b->thread), MT_BADGE_FLAG_STOP);
    furi_thread_join(b->thread);
    furi_thread_free(b->thread);
    view_free(b->view);
    free(b->data);
    free(b);
}

static void mt_badge_tick(void* context) {
    MtBadge* b = context;
    with_view_model(b->view, MtBadgeModel * vm, { UNUSED(vm); }, true);
}

static const MtPluginApi mt_badge_api = {
    .alloc = mt_badge_alloc,
    .get_view = mt_badge_view,
    .free = mt_badge_free,
    .tick = mt_badge_tick,
};

MT_PLUGIN_DEFINE(mt_plugin_badge_ep, mt_badge_api)
