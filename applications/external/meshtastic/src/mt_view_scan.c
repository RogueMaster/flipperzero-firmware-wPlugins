// SPDX-License-Identifier: GPL-3.0-only
#include "mt_view_scan.h"
#include "mt_nfc.h"
#include "mt_view_chirpy.h"
#include "mt_view_header.h"

#include <dolphin/dolphin.h>
#include <gui/elements.h>

struct MtViewScan {
    View* view;
    MtNfc* nfc; // reads only while this view is on the screen
    MtContact* read; // reader thread only: what the tag in the field holds
    MtViewScanAddCallback add_cb;
    void* add_ctx;
};

typedef struct {
    MtModel* model;
    bool found;
    bool tried; // a tag was read that had no contact: `result` says why
    MtContactResult result;
    MtContact contact;
} MtViewScanModel;

static void mt_view_scan_draw(Canvas* canvas, void* _model) {
    MtViewScanModel* vm = _model;
    char line[40];

    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);

    if(!vm->found) {
        mt_view_header_draw(canvas, "Add contact", NULL);
        canvas_draw_str(canvas, 0, 24, "Hold a contact");
        canvas_draw_str(canvas, 0, 34, "tag to the back");
        canvas_draw_str(canvas, 0, 44, "of the Flipper.");
        if(vm->tried) {
            canvas_draw_str(
                canvas,
                0,
                60,
                vm->result == MtContactNoLink    ? "No link on it." :
                vm->result == MtContactOtherLink ? "Not a contact." :
                                                   "Can't read it.");
        }
        mt_view_chirpy_draw(canvas, MT_CHIRPY_X, true);
        return;
    }

    const MtContact* c = &vm->contact;
    snprintf(line, sizeof(line), "!%08lx", (unsigned long)c->num);
    mt_view_header_draw(canvas, c->long_name[0] ? c->long_name : line, NULL);
    if(c->short_name[0]) {
        snprintf(line, sizeof(line), "%s  !%08lx", c->short_name, (unsigned long)c->num);
    }
    canvas_draw_str(canvas, 0, 23, line);
    canvas_draw_str(canvas, 0, 33, c->has_key ? "With its public key" : "No public key");

    mt_model_lock(vm->model);
    bool ready = vm->model->link == MtLinkReady;
    bool known = mt_model_node_find(vm->model, c->num) != NULL;
    mt_model_unlock(vm->model);
    if(ready) {
        canvas_draw_str(canvas, 0, 43, known ? "Already in the node list" : "New to this radio");
        elements_button_center(canvas, known ? "Update" : "Add");
    } else {
        canvas_draw_str(canvas, 0, 43, "No radio to give it to.");
    }
}

static bool mt_view_scan_input(InputEvent* event, void* context) {
    MtViewScan* v = context;
    if(event->key != InputKeyOk) return false;
    if(event->type != InputTypeShort) return true;

    MtContact* contact = malloc(sizeof(MtContact));
    bool add = false;
    with_view_model(
        v->view,
        MtViewScanModel * vm,
        {
            mt_model_lock(vm->model);
            add = vm->found && vm->model->link == MtLinkReady;
            mt_model_unlock(vm->model);
            if(add) *contact = vm->contact;
        },
        false);
    if(add && v->add_cb) v->add_cb(v->add_ctx, contact);
    free(contact);
    return true;
}

// Reader thread.
static bool mt_view_scan_tag(void* context, const uint8_t* data, size_t size) {
    MtViewScan* v = context;
    MtContactResult result = mt_contact_from_tag(data, size, v->read);
    with_view_model(
        v->view,
        MtViewScanModel * vm,
        {
            vm->result = result;
            vm->tried = true;
            vm->found = result == MtContactOk;
            if(vm->found) vm->contact = *v->read;
        },
        true);
    if(result == MtContactOk) dolphin_deed(DolphinDeedNfcReadSuccess);
    return result == MtContactOk;
}

static void mt_view_scan_enter(void* context) {
    MtViewScan* v = context;
    with_view_model(
        v->view,
        MtViewScanModel * vm,
        {
            vm->found = false;
            vm->tried = false;
        },
        true);
    v->read = malloc(sizeof(MtContact));
    mt_nfc_start(v->nfc);
}

static void mt_view_scan_exit(void* context) {
    MtViewScan* v = context;
    mt_nfc_stop(v->nfc);
    free(v->read);
    v->read = NULL;
}

MtViewScan* mt_view_scan_alloc(MtModel* model) {
    MtViewScan* v = malloc(sizeof(MtViewScan));
    memset(v, 0, sizeof(MtViewScan));
    v->nfc = mt_nfc_alloc();
    mt_nfc_set_callback(v->nfc, mt_view_scan_tag, v);
    v->view = view_alloc();
    view_allocate_model(v->view, ViewModelTypeLocking, sizeof(MtViewScanModel));
    with_view_model(
        v->view,
        MtViewScanModel * vm,
        {
            memset(vm, 0, sizeof(MtViewScanModel));
            vm->model = model;
        },
        false);
    view_set_context(v->view, v);
    view_set_draw_callback(v->view, mt_view_scan_draw);
    view_set_input_callback(v->view, mt_view_scan_input);
    view_set_enter_callback(v->view, mt_view_scan_enter);
    view_set_exit_callback(v->view, mt_view_scan_exit);
    return v;
}

void mt_view_scan_free(MtViewScan* v) {
    furi_check(v);
    mt_nfc_free(v->nfc);
    free(v->read);
    view_free(v->view);
    free(v);
}

View* mt_view_scan_get_view(MtViewScan* v) {
    return v->view;
}

void mt_view_scan_set_add_callback(MtViewScan* v, MtViewScanAddCallback callback, void* context) {
    v->add_cb = callback;
    v->add_ctx = context;
}

void mt_view_scan_update(MtViewScan* v) {
    with_view_model(v->view, MtViewScanModel * vm, { UNUSED(vm); }, true);
}
