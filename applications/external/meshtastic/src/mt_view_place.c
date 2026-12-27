// SPDX-License-Identifier: GPL-3.0-only
#include "mt_view_place.h"
#include "mt_geo.h"
#include "mt_link.h"
#include "mt_nfc.h"
#include "mt_view_chirpy.h"
#include "mt_view_header.h"

#include <dolphin/dolphin.h>
#include <gui/elements.h>

#define MT_PLACE_URI_LEN  64
#define MT_PLACE_DATA_LEN 80

typedef enum {
    MtPlaceReading, // waiting for a tag
    MtPlaceFound, // a place: OK sets it
    MtPlaceSet,
    MtPlaceNoPosition, // writing, and the radio has no position to write
    MtPlaceWaiting, // for a tag to write
    MtPlaceReady, // a tag is there: OK writes it
    MtPlaceUnusable,
    MtPlaceWriting,
    MtPlaceWritten,
    MtPlaceFailed,
} MtPlaceState;

struct MtViewPlace {
    View* view;
    MtModel* model;
    MtNfc* nfc; // reading: only while the screen is up
    MtNfcWriter* writer; // writing: the same
    MtViewPlaceSetCallback set_cb;
    void* set_ctx;
};

typedef struct {
    MtModel* model;
    MtPlaceState state;
    bool tried; // a tag was read with no place on it
    int32_t lat_i, lon_i, alt_m;
    bool has_alt;
} MtViewPlaceModel;

static void mt_view_place_draw(Canvas* canvas, void* _model) {
    MtViewPlaceModel* vm = _model;
    char line[40];
    const char* lines[3] = {"", "", ""};
    const char* hint = "";
    bool chirpy = true;

    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    bool writing = vm->state >= MtPlaceNoPosition;
    mt_view_header_draw(canvas, writing ? "Place tag" : "Location", NULL);

    if(vm->state == MtPlaceFound || vm->state == MtPlaceSet) {
        mt_geo_format_position(line, sizeof(line), vm->lat_i, vm->lon_i);
        canvas_draw_str(canvas, 0, 23, line);
        if(vm->has_alt) {
            snprintf(line, sizeof(line), "%ld m up", (long)vm->alt_m);
            canvas_draw_str(canvas, 0, 33, line);
        }
        // How far from where the radio thinks it is now.
        mt_model_lock(vm->model);
        const MtNode* me = mt_model_my_node(vm->model);
        bool ready = vm->model->link == MtLinkReady;
        if(me && me->has_position) {
            const char* compass = "";
            char distance[20];
            uint32_t m =
                mt_geo_distance_m(me->latitude_i, me->longitude_i, vm->lat_i, vm->lon_i, &compass);
            mt_geo_format(distance, sizeof(distance), m, compass);
            snprintf(line, sizeof(line), "%s from now", distance);
            canvas_draw_str(canvas, 0, 43, line);
        }
        mt_model_unlock(vm->model);
        if(vm->state == MtPlaceSet) {
            canvas_draw_str(canvas, 0, 62, "The radio is here now.");
        } else if(ready) {
            elements_button_center(canvas, "Set");
        } else {
            canvas_draw_str(canvas, 0, 62, "No radio to tell.");
        }
        return;
    }

    switch(vm->state) {
    case MtPlaceReading:
        lines[0] = "Hold a location";
        lines[1] = "tag to the back";
        lines[2] = "of the Flipper.";
        hint = vm->tried ? "No place on it." : "> write one";
        break;
    case MtPlaceNoPosition:
        lines[0] = "The radio has no";
        lines[1] = "position to write.";
        hint = "> read one";
        chirpy = false;
        break;
    case MtPlaceWaiting:
        lines[0] = "Hold a tag to put";
        lines[1] = "the radio's place";
        lines[2] = "on it.";
        hint = "> read one";
        break;
    case MtPlaceReady:
        lines[0] = "Tag found.";
        lines[1] = "OK: write over";
        lines[2] = "what it has.";
        break;
    case MtPlaceUnusable:
        lines[0] = "This tag can't";
        lines[1] = "take it.";
        break;
    case MtPlaceWriting:
        lines[0] = "Writing...";
        break;
    case MtPlaceWritten:
        lines[0] = "Written. Stick it";
        lines[1] = "where it was.";
        break;
    case MtPlaceFailed:
        lines[0] = "Not written.";
        lines[1] = "Trying again.";
        break;
    default:
        break;
    }
    for(uint8_t i = 0; i < 3; i++)
        canvas_draw_str(canvas, 0, 24 + i * 10, lines[i]);
    canvas_draw_str(canvas, 0, 62, hint);
    if(chirpy)
        mt_view_chirpy_draw(
            canvas, MT_CHIRPY_X, vm->state == MtPlaceReading || vm->state == MtPlaceWaiting);
}

// Reader thread.
static bool mt_view_place_tag(void* context, const uint8_t* data, size_t size) {
    MtViewPlace* v = context;
    char uri[MT_PLACE_URI_LEN];
    int32_t lat, lon, alt;
    bool has_alt;
    bool found = mt_link_tag_uri(data, size, uri, sizeof(uri)) &&
                 mt_geo_parse_uri(uri, &lat, &lon, &alt, &has_alt);
    with_view_model(
        v->view,
        MtViewPlaceModel * vm,
        {
            vm->tried = true;
            if(found && vm->state == MtPlaceReading) {
                vm->lat_i = lat;
                vm->lon_i = lon;
                vm->alt_m = alt;
                vm->has_alt = has_alt;
                vm->state = MtPlaceFound;
            }
        },
        true);
    if(found) dolphin_deed(DolphinDeedNfcReadSuccess);
    return found;
}

// Writer thread.
static void mt_view_place_written(void* context, MtNfcWriteEvent event) {
    MtViewPlace* v = context;
    with_view_model(
        v->view,
        MtViewPlaceModel * vm,
        {
            if(vm->state >= MtPlaceWaiting) {
                vm->state = event == MtNfcWriteTagReady    ? MtPlaceReady :
                            event == MtNfcWriteTagUnusable ? MtPlaceUnusable :
                            event == MtNfcWriteDone        ? MtPlaceWritten :
                                                             MtPlaceFailed;
            }
        },
        true);
    if(event == MtNfcWriteDone) dolphin_deed(DolphinDeedNfcSave);
}

static void mt_view_place_stop(MtViewPlace* v) {
    mt_nfc_stop(v->nfc);
    mt_nfc_writer_stop(v->writer);
    v->writer = NULL;
}

// Reading (the way it starts) or writing the radio's own position.
static void mt_view_place_start(MtViewPlace* v, bool write) {
    mt_view_place_stop(v);
    MtPlaceState state = MtPlaceReading;
    if(write) {
        char uri[MT_PLACE_URI_LEN];
        uint8_t data[MT_PLACE_DATA_LEN];
        size_t size = 0;
        mt_model_lock(v->model);
        const MtNode* me = mt_model_my_node(v->model);
        if(me && me->has_position &&
           mt_geo_format_uri(uri, sizeof(uri), me->latitude_i, me->longitude_i, NULL)) {
            size = mt_link_tag_data(uri, data, sizeof(data));
        }
        mt_model_unlock(v->model);
        state = size ? MtPlaceWaiting : MtPlaceNoPosition;
        if(size) v->writer = mt_nfc_writer_start(data, size, mt_view_place_written, v);
    } else {
        mt_nfc_start(v->nfc);
        dolphin_deed(DolphinDeedNfcRead);
    }
    with_view_model(
        v->view,
        MtViewPlaceModel * vm,
        {
            vm->state = state;
            vm->tried = false;
        },
        true);
}

static bool mt_view_place_input(InputEvent* event, void* context) {
    MtViewPlace* v = context;
    if(event->type != InputTypeShort) return false;
    MtPlaceState state = MtPlaceReading;
    MtViewPlaceModel snapshot;
    with_view_model(
        v->view,
        MtViewPlaceModel * vm,
        {
            state = vm->state;
            snapshot = *vm;
        },
        false);
    if(event->key == InputKeyRight && state != MtPlaceWriting) {
        mt_view_place_start(v, state < MtPlaceNoPosition);
        return true;
    }
    if(event->key != InputKeyOk) return false;
    if(state == MtPlaceFound) {
        mt_model_lock(v->model);
        bool ready = v->model->link == MtLinkReady;
        mt_model_unlock(v->model);
        if(ready && v->set_cb) {
            v->set_cb(
                v->set_ctx,
                snapshot.lat_i,
                snapshot.lon_i,
                snapshot.has_alt ? &snapshot.alt_m : NULL);
            with_view_model(v->view, MtViewPlaceModel * vm, { vm->state = MtPlaceSet; }, true);
        }
    } else if(state == MtPlaceReady && v->writer) {
        with_view_model(v->view, MtViewPlaceModel * vm, { vm->state = MtPlaceWriting; }, true);
        mt_nfc_writer_go(v->writer);
    }
    return true;
}

static void mt_view_place_enter(void* context) {
    mt_view_place_start(context, false);
}

static void mt_view_place_exit(void* context) {
    mt_view_place_stop(context);
}

MtViewPlace* mt_view_place_alloc(MtModel* model) {
    MtViewPlace* v = malloc(sizeof(MtViewPlace));
    memset(v, 0, sizeof(MtViewPlace));
    v->model = model;
    v->nfc = mt_nfc_alloc();
    mt_nfc_set_callback(v->nfc, mt_view_place_tag, v);
    v->view = view_alloc();
    view_allocate_model(v->view, ViewModelTypeLocking, sizeof(MtViewPlaceModel));
    with_view_model(
        v->view,
        MtViewPlaceModel * vm,
        {
            memset(vm, 0, sizeof(MtViewPlaceModel));
            vm->model = model;
        },
        false);
    view_set_context(v->view, v);
    view_set_draw_callback(v->view, mt_view_place_draw);
    view_set_input_callback(v->view, mt_view_place_input);
    view_set_enter_callback(v->view, mt_view_place_enter);
    view_set_exit_callback(v->view, mt_view_place_exit);
    return v;
}

void mt_view_place_free(MtViewPlace* v) {
    furi_check(v);
    mt_view_place_stop(v);
    mt_nfc_free(v->nfc);
    view_free(v->view);
    free(v);
}

View* mt_view_place_get_view(MtViewPlace* v) {
    return v->view;
}

void mt_view_place_set_set_callback(MtViewPlace* v, MtViewPlaceSetCallback callback, void* context) {
    v->set_cb = callback;
    v->set_ctx = context;
}

void mt_view_place_update(MtViewPlace* v) {
    with_view_model(v->view, MtViewPlaceModel * vm, { UNUSED(vm); }, true);
}
