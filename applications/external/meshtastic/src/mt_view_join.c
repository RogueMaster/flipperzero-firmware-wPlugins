// SPDX-License-Identifier: GPL-3.0-only
#include "mt_view_join.h"
#include "mt_nfc.h"
#include "mt_view_chirpy.h"
#include "mt_view_header.h"

#include <dolphin/dolphin.h>
#include <gui/elements.h>

typedef enum {
    MtJoinWaiting, // for a tag
    MtJoinFound, // a channel set: OK adds, Right goes on to replacing
    MtJoinConfirm, // replacing everything: OK once more
    MtJoinSent,
} MtJoinState;

struct MtViewJoin {
    View* view;
    MtModel* model;
    MtNfc* nfc; // reads only while this view is on the screen
    MtChannelSet* read; // reader thread only
    MtViewJoinApplyCallback apply_cb;
    void* apply_ctx;
};

typedef struct {
    MtModel* model;
    MtJoinState state;
    bool tried; // a tag was read that had no channels: `result` says why
    MtLinkResult result;
    bool replaced; // what was sent
    MtChannelSet set;
    MtChannelPlan plan; // adding the set to what the radio has now
} MtViewJoinModel;

// Call with the model lock held (the view model's is). What joining would do.
static void mt_view_join_plan(MtViewJoinModel* vm) {
    mt_model_lock(vm->model);
    mt_channel_plan_add(
        &vm->plan, &vm->set, vm->model->channel_roles, vm->model->channel_settings);
    mt_model_unlock(vm->model);
}

static void mt_view_join_draw(Canvas* canvas, void* _model) {
    MtViewJoinModel* vm = _model;
    char line[64];
    char name[MT_CHANNEL_SET_NAME_LEN];

    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);

    if(vm->state == MtJoinWaiting) {
        mt_view_header_draw(canvas, "Join", NULL); // short: Chirpy has the header's right end
        canvas_draw_str(canvas, 0, 24, "Hold a channel");
        canvas_draw_str(canvas, 0, 34, "tag to the back");
        canvas_draw_str(canvas, 0, 44, "of the Flipper.");
        if(vm->tried) {
            canvas_draw_str(
                canvas,
                0,
                60,
                vm->result == MtLinkNone  ? "No link on it." :
                vm->result == MtLinkOther ? "Not channels." :
                                            "Can't read it.");
        }
        mt_view_chirpy_draw(canvas, MT_CHIRPY_X, true);
        return;
    }

    const MtChannelSet* set = &vm->set;
    const MtChannelPlan* plan = &vm->plan;
    snprintf(line, sizeof(line), "%u channel%s", set->count, set->count == 1 ? "" : "s");
    mt_view_header_draw(canvas, line, NULL);

    if(vm->state == MtJoinSent) {
        canvas_draw_str(canvas, 0, 24, "Sent to the radio.");
        canvas_draw_str(
            canvas, 0, 34, vm->replaced ? "It restarts with them." : "They are in Channels.");
        return;
    }
    if(vm->state == MtJoinConfirm) {
        canvas_draw_str(canvas, 0, 23, "Replace ALL the radio's");
        canvas_draw_str(canvas, 0, 33, "channels and its LoRa");
        canvas_draw_str(canvas, 0, 43, "settings? It restarts.");
        elements_button_center(canvas, "Replace");
        return;
    }

    // Their names, as many as fit: "#Primary #Hax #Summit Crew".
    size_t n = 0;
    line[0] = '\0';
    for(uint8_t i = 0; i < set->count && n < sizeof(line) - 16; i++) {
        mt_channel_settings_name(&set->channels[i], name, sizeof(name));
        n += snprintf(
            line + n, sizeof(line) - n, "%s#%s", i ? " " : "", name[0] ? name : "Primary");
    }
    for(size_t len = strlen(line); len && canvas_string_width(canvas, line) > 128;) {
        line[--len] = '\0';
    }
    canvas_draw_str(canvas, 0, 23, line);

    mt_model_lock(vm->model);
    bool ready = vm->model->link == MtLinkReady;
    mt_model_unlock(vm->model);
    if(!ready) {
        canvas_draw_str(canvas, 0, 33, "No radio to give them to.");
        return;
    }
    if(plan->added) {
        snprintf(
            line,
            sizeof(line),
            "%u new%s",
            plan->added,
            plan->already ? ", the rest are here" : " to this radio");
    } else if(plan->no_room) {
        snprintf(line, sizeof(line), "No free slot on the radio");
    } else {
        snprintf(line, sizeof(line), "The radio has them all");
    }
    canvas_draw_str(canvas, 0, 33, line);
    if(plan->added && plan->no_room) {
        snprintf(line, sizeof(line), "No slot for %u more", plan->no_room);
        canvas_draw_str(canvas, 0, 43, line);
    }
    if(plan->added) elements_button_center(canvas, "Add");
    // A whole set (not an "add these" link) can also become the radio's set.
    if(!set->add) elements_button_right(canvas, "Replace");
}

static bool mt_view_join_input(InputEvent* event, void* context) {
    MtViewJoin* v = context;
    if(event->type != InputTypeShort) return false;

    MtChannelPlan* plan = malloc(sizeof(MtChannelPlan));
    bool send = false;
    bool handled = false;
    with_view_model(
        v->view,
        MtViewJoinModel * vm,
        {
            mt_model_lock(vm->model);
            bool ready = vm->model->link == MtLinkReady;
            mt_model_unlock(vm->model);
            if(vm->state == MtJoinFound && ready) {
                if(event->key == InputKeyOk) {
                    mt_view_join_plan(vm); // against the radio as it is now
                    if(vm->plan.added) {
                        *plan = vm->plan;
                        vm->replaced = false;
                        send = true;
                    }
                    handled = true;
                } else if(event->key == InputKeyRight && !vm->set.add) {
                    vm->state = MtJoinConfirm;
                    handled = true;
                }
            } else if(vm->state == MtJoinConfirm) {
                if(event->key == InputKeyOk && ready) {
                    mt_channel_plan_replace(plan, &vm->set);
                    vm->replaced = true;
                    send = true;
                    handled = true;
                } else if(event->key == InputKeyBack) {
                    vm->state = MtJoinFound; // not after all
                    handled = true;
                }
            }
        },
        true);
    if(send) {
        bool sent = v->apply_cb && v->apply_cb(v->apply_ctx, plan);
        with_view_model(
            v->view, MtViewJoinModel * vm, { vm->state = sent ? MtJoinSent : MtJoinFound; }, true);
    }
    free(plan);
    return handled;
}

// Reader thread.
static bool mt_view_join_tag(void* context, const uint8_t* data, size_t size) {
    MtViewJoin* v = context;
    MtLinkResult result = mt_channel_set_from_tag(data, size, v->read);
    with_view_model(
        v->view,
        MtViewJoinModel * vm,
        {
            vm->result = result;
            vm->tried = true;
            if(result == MtLinkOk) {
                vm->set = *v->read;
                mt_view_join_plan(vm);
                vm->state = MtJoinFound;
            }
        },
        true);
    if(result == MtLinkOk) dolphin_deed(DolphinDeedNfcReadSuccess);
    return result == MtLinkOk;
}

static void mt_view_join_enter(void* context) {
    MtViewJoin* v = context;
    with_view_model(
        v->view,
        MtViewJoinModel * vm,
        {
            vm->state = MtJoinWaiting;
            vm->tried = false;
        },
        true);
    v->read = malloc(sizeof(MtChannelSet));
    mt_nfc_start(v->nfc);
}

static void mt_view_join_exit(void* context) {
    MtViewJoin* v = context;
    mt_nfc_stop(v->nfc);
    free(v->read);
    v->read = NULL;
}

MtViewJoin* mt_view_join_alloc(MtModel* model) {
    MtViewJoin* v = malloc(sizeof(MtViewJoin));
    memset(v, 0, sizeof(MtViewJoin));
    v->model = model;
    v->nfc = mt_nfc_alloc();
    mt_nfc_set_callback(v->nfc, mt_view_join_tag, v);
    v->view = view_alloc();
    view_allocate_model(v->view, ViewModelTypeLocking, sizeof(MtViewJoinModel));
    with_view_model(
        v->view,
        MtViewJoinModel * vm,
        {
            memset(vm, 0, sizeof(MtViewJoinModel));
            vm->model = model;
        },
        false);
    view_set_context(v->view, v);
    view_set_draw_callback(v->view, mt_view_join_draw);
    view_set_input_callback(v->view, mt_view_join_input);
    view_set_enter_callback(v->view, mt_view_join_enter);
    view_set_exit_callback(v->view, mt_view_join_exit);
    return v;
}

void mt_view_join_free(MtViewJoin* v) {
    furi_check(v);
    mt_nfc_free(v->nfc);
    free(v->read);
    view_free(v->view);
    free(v);
}

View* mt_view_join_get_view(MtViewJoin* v) {
    return v->view;
}

void mt_view_join_set_apply_callback(
    MtViewJoin* v,
    MtViewJoinApplyCallback callback,
    void* context) {
    v->apply_cb = callback;
    v->apply_ctx = context;
}

void mt_view_join_update(MtViewJoin* v) {
    with_view_model(v->view, MtViewJoinModel * vm, { UNUSED(vm); }, true);
}
