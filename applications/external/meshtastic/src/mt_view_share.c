// SPDX-License-Identifier: GPL-3.0-only
#include "mt_view_share.h"
#include "mt_channels.h"
#include "mt_link.h"
#include "mt_nfc.h"
#include "mt_icons.h"
#include "mt_qr.h"
#include "mt_view_chirpy.h"
#include "mt_view_header.h"

#include <dolphin/dolphin.h>

// A channel set at its largest, as a link, as a tag's data.
#define MT_SHARE_URL_LEN  (40 + (MT_CHANNEL_SET_LEN * 4 + 2) / 3)
#define MT_SHARE_DATA_LEN (MT_SHARE_URL_LEN + 16)

typedef enum {
    MtShareNothing, // the radio has not said who it is
    MtShareWaiting, // for a tag
    MtShareReady, // a tag is there: OK writes it
    MtShareUnusable,
    MtShareWriting,
    MtShareDone,
    MtShareFailed,
    MtSharePhone, // the Flipper is the tag
    MtShareTooBig, // more than the Flipper can be a tag for
    MtShareQr, // a QR code on the screen
    MtShareQrTooBig, // more than a screen's QR code holds
} MtShareState;

struct MtViewShare {
    View* view;
    MtModel* model;
    // GUI thread only. One of the two at most, while the screen is up.
    MtNfcWriter* writer;
    MtNfcTag* tag;
    uint8_t* data; // the tag's data area with the contact link
    size_t size;
    char* url; // the link itself, for the QR code
    uint32_t num;
    bool channels; // what is shared: the radio's channels, or else its contact
    uint32_t back_view;
};

typedef struct {
    MtShareState state;
    uint8_t qr[MT_QR_BUFFER_LEN]; // a copy for the draw: the view model has its own lock
    int qr_size;
    char what[20]; // "RPLY's contact", "3 channels"
} MtViewShareModel;

static void mt_view_share_draw_qr(Canvas* canvas, MtViewShareModel* vm) {
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    // A module of quiet zone at least, centered in the 64 rows, at the left.
    int32_t x0 = (64 - vm->qr_size) / 2, y0 = (64 - vm->qr_size) / 2;
    for(int y = 0; y < vm->qr_size; y++) {
        for(int x = 0; x < vm->qr_size; x++) {
            if(mt_qr_module(vm->qr, x, y)) canvas_draw_dot(canvas, x0 + x, y0 + y);
        }
    }
    canvas_set_font(canvas, FontSecondary);
    // Beside it, in the 60 pixels the code leaves.
    char what[24];
    strlcpy(what, vm->what, sizeof(what));
    for(size_t len = strlen(what); len && canvas_string_width(canvas, what) > 60;) {
        what[--len] = '\0';
    }
    // The logo, its black only: what is under it shows through.
    if(mt_icon_logo) {
        canvas_set_bitmap_mode(canvas, true);
        canvas_draw_icon(canvas, 67, 1, mt_icon_logo);
        canvas_set_bitmap_mode(canvas, false);
    }
    canvas_draw_str(canvas, 67, 24, "Scan it in");
    canvas_draw_str(canvas, 67, 34, "the app:");
    canvas_draw_str(canvas, 67, 46, what);
    canvas_draw_str(canvas, 67, 62, "> NFC tag");
}

static void mt_view_share_draw(Canvas* canvas, void* _model) {
    MtViewShareModel* vm = _model;
    if(vm->state == MtShareQr) {
        mt_view_share_draw_qr(canvas, vm);
        return;
    }
    char lines[3][28] = {"", "", ""};
    const char* hint = "";
    bool chirping = false;

    switch(vm->state) {
    case MtShareNothing:
        snprintf(lines[0], 28, "The radio has not");
        snprintf(lines[1], 28, "said that yet.");
        break;
    case MtShareWaiting:
        snprintf(lines[0], 28, "Hold a tag to the");
        snprintf(lines[1], 28, "Flipper's back for");
        snprintf(lines[2], 28, "%s.", vm->what);
        hint = "> for a phone";
        chirping = true;
        break;
    case MtShareReady:
        snprintf(lines[0], 28, "Tag found.");
        snprintf(lines[1], 28, "OK: write over");
        snprintf(lines[2], 28, "what it has.");
        break;
    case MtShareUnusable:
        snprintf(lines[0], 28, "This tag can't");
        snprintf(lines[1], 28, "take it: locked,");
        snprintf(lines[2], 28, "or too small.");
        break;
    case MtShareWriting:
        snprintf(lines[0], 28, "Writing...");
        snprintf(lines[1], 28, "Hold it still.");
        chirping = true;
        break;
    case MtShareDone:
        snprintf(lines[0], 28, "Written.");
        snprintf(lines[1], 28, "The tag now has");
        snprintf(lines[2], 28, "%s.", vm->what);
        break;
    case MtShareFailed:
        snprintf(lines[0], 28, "Not written.");
        snprintf(lines[1], 28, "Hold the tag");
        snprintf(lines[2], 28, "still; trying again.");
        break;
    case MtSharePhone:
        snprintf(lines[0], 28, "Hold a phone to");
        snprintf(lines[1], 28, "the Flipper's back");
        snprintf(lines[2], 28, "for %s.", vm->what);
        hint = "> QR code";
        chirping = true;
        break;
    case MtShareTooBig:
        snprintf(lines[0], 28, "Too much for the");
        snprintf(lines[1], 28, "Flipper to be the");
        snprintf(lines[2], 28, "tag for a phone.");
        hint = "> QR code";
        break;
    case MtShareQrTooBig:
        snprintf(lines[0], 28, "Too much for a QR");
        snprintf(lines[1], 28, "code on this screen.");
        hint = "> for a tag";
        break;
    case MtShareQr:
        break;
    }

    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    mt_view_header_draw(canvas, "Share", NULL); // short: Chirpy has the header's right end
    for(uint8_t i = 0; i < 3; i++) {
        canvas_draw_str(canvas, 0, 24 + i * 10, lines[i]);
    }
    canvas_draw_str(canvas, 0, 62, hint);
    mt_view_chirpy_draw(canvas, MT_CHIRPY_X, chirping);
}

static void mt_view_share_set_state(MtViewShare* v, MtShareState state) {
    with_view_model(v->view, MtViewShareModel * vm, { vm->state = state; }, true);
}

// Writer thread.
static void mt_view_share_written(void* context, MtNfcWriteEvent event) {
    MtViewShare* v = context;
    with_view_model(
        v->view,
        MtViewShareModel * vm,
        {
            // Not over the phone mode, should a last event come in as the mode changes.
            if(vm->state != MtSharePhone && vm->state != MtShareNothing &&
               vm->state != MtShareTooBig && vm->state != MtShareQr &&
               vm->state != MtShareQrTooBig) {
                vm->state = event == MtNfcWriteTagReady    ? MtShareReady :
                            event == MtNfcWriteTagUnusable ? MtShareUnusable :
                            event == MtNfcWriteDone        ? MtShareDone :
                                                             MtShareFailed;
            }
        },
        true);
    if(event == MtNfcWriteDone) dolphin_deed(DolphinDeedNfcSave);
}

static void mt_view_share_stop(MtViewShare* v) {
    mt_nfc_writer_stop(v->writer);
    v->writer = NULL;
    mt_nfc_tag_stop(v->tag);
    v->tag = NULL;
}

typedef enum {
    MtShareToTag,
    MtShareToPhone,
    MtShareToQr,
} MtShareWay;

// To a tag (the way it starts), to a phone by NFC, or as a QR code.
static void mt_view_share_start(MtViewShare* v, MtShareWay way) {
    mt_view_share_stop(v);
    if(!v->size) {
        mt_view_share_set_state(v, MtShareNothing);
    } else if(way == MtShareToQr) {
        uint8_t* buffers = malloc(2 * MT_QR_BUFFER_LEN);
        int size = mt_qr_encode(v->url, buffers, buffers + MT_QR_BUFFER_LEN);
        with_view_model(
            v->view,
            MtViewShareModel * vm,
            {
                vm->qr_size = size;
                if(size) memcpy(vm->qr, buffers, MT_QR_BUFFER_LEN);
                vm->state = size ? MtShareQr : MtShareQrTooBig;
            },
            true);
        free(buffers);
    } else if(way == MtShareToPhone) {
        v->tag = mt_nfc_tag_start(v->data, v->size, v->num);
        mt_view_share_set_state(v, v->tag ? MtSharePhone : MtShareTooBig);
        if(v->tag) dolphin_deed(DolphinDeedNfcEmulate);
    } else {
        mt_view_share_set_state(v, MtShareWaiting);
        v->writer = mt_nfc_writer_start(v->data, v->size, mt_view_share_written, v);
    }
}

static bool mt_view_share_input(InputEvent* event, void* context) {
    MtViewShare* v = context;
    if(event->type != InputTypeShort) return false;
    MtShareState state = MtShareNothing;
    with_view_model(v->view, MtViewShareModel * vm, { state = vm->state; }, false);

    // Right: to the other way of sharing, from wherever this one has got to (but not
    // in the middle of writing a tag).
    if(event->key == InputKeyRight && state != MtShareNothing && state != MtShareWriting) {
        // tag, then phone, then QR code, then tag again
        MtShareWay next = (state == MtSharePhone || state == MtShareTooBig) ? MtShareToQr :
                          (state == MtShareQr || state == MtShareQrTooBig)  ? MtShareToTag :
                                                                              MtShareToPhone;
        mt_view_share_start(v, next);
        return true;
    }
    if(event->key == InputKeyOk) {
        bool go = false;
        with_view_model(
            v->view,
            MtViewShareModel * vm,
            {
                go = vm->state == MtShareReady;
                if(go) vm->state = MtShareWriting;
            },
            true);
        if(go && v->writer) mt_nfc_writer_go(v->writer);
        return true;
    }
    return false;
}

// Call with the model lock held. The radio's channels as a set: the primary, then the
// others in the order of their slots, and its LoRa settings.
static void mt_view_share_channel_set(MtModel* m, MtChannelSet* set) {
    memset(set, 0, sizeof(*set));
    for(uint8_t pass = 0; pass < 2; pass++) {
        for(uint8_t i = 0; i < MT_CHANNEL_SLOTS; i++) {
            uint8_t wanted = pass == 0 ? MT_CHANNEL_PRIMARY : MT_CHANNEL_SECONDARY;
            if(m->channel_roles[i] == wanted) set->channels[set->count++] = m->channel_settings[i];
        }
    }
    set->lora_len = m->lora_len;
    memcpy(set->lora, m->lora, m->lora_len);
}

static void mt_view_share_enter(void* context) {
    MtViewShare* v = context;
    MtModel* m = v->model;
    uint8_t* raw = malloc(MT_CHANNEL_SET_LEN);
    char* url = malloc(MT_SHARE_URL_LEN);
    char what[20] = "";
    v->data = malloc(MT_SHARE_DATA_LEN);
    size_t raw_len = 0;

    mt_model_lock(m);
    v->num = m->my_node_num;
    if(v->channels) {
        MtChannelSet* set = malloc(sizeof(MtChannelSet));
        mt_view_share_channel_set(m, set);
        if(set->count) raw_len = mt_channel_set_encode(set, raw, MT_CHANNEL_SET_LEN);
        snprintf(what, sizeof(what), "%u channel%s", set->count, set->count == 1 ? "" : "s");
        free(set);
    } else {
        raw_len = m->my_contact_len;
        memcpy(raw, m->my_contact, raw_len);
        MtNode* me = mt_model_my_node(m);
        // (Only this radio's: and its short name may be an emoji, which this font lacks.)
        UNUSED(me);
        snprintf(what, sizeof(what), "your contact");
    }
    mt_model_unlock(m);

    v->size = 0;
    if(raw_len && mt_link_make(
                      v->channels ? MtLinkChannels : MtLinkContact,
                      false,
                      raw,
                      raw_len,
                      url,
                      MT_SHARE_URL_LEN)) {
        v->size = mt_link_tag_data(url, v->data, MT_SHARE_DATA_LEN);
    }
    v->url = url; // kept for the QR code, until the screen is left
    free(raw);

    with_view_model(
        v->view, MtViewShareModel * vm, { strlcpy(vm->what, what, sizeof(vm->what)); }, false);
    if(!v->size) {
        free(v->data);
        v->data = NULL;
    }
    mt_view_share_start(v, MtShareToTag);
}

static void mt_view_share_exit(void* context) {
    MtViewShare* v = context;
    mt_view_share_stop(v);
    free(v->data);
    v->data = NULL;
    v->size = 0;
    free(v->url);
    v->url = NULL;
}

MtViewShare* mt_view_share_alloc(MtModel* model) {
    MtViewShare* v = malloc(sizeof(MtViewShare));
    memset(v, 0, sizeof(MtViewShare));
    v->model = model;
    v->view = view_alloc();
    view_allocate_model(v->view, ViewModelTypeLocking, sizeof(MtViewShareModel));
    with_view_model(
        v->view, MtViewShareModel * vm, { memset(vm, 0, sizeof(MtViewShareModel)); }, false);
    view_set_context(v->view, v);
    view_set_draw_callback(v->view, mt_view_share_draw);
    view_set_input_callback(v->view, mt_view_share_input);
    view_set_enter_callback(v->view, mt_view_share_enter);
    view_set_exit_callback(v->view, mt_view_share_exit);
    return v;
}

void mt_view_share_free(MtViewShare* v) {
    furi_check(v);
    mt_view_share_stop(v);
    view_free(v->view);
    free(v->data);
    free(v->url);
    free(v);
}

View* mt_view_share_get_view(MtViewShare* v) {
    return v->view;
}

void mt_view_share_update(MtViewShare* v) {
    with_view_model(v->view, MtViewShareModel * vm, { UNUSED(vm); }, true);
}

void mt_view_share_set_what(MtViewShare* v, bool channels, uint32_t back_view) {
    v->channels = channels;
    v->back_view = back_view;
}

uint32_t mt_view_share_get_back_view(MtViewShare* v) {
    return v->back_view;
}
