// SPDX-License-Identifier: GPL-3.0-only
#include "mt_view_map.h"
#include "mt_icons.h"

#include "mt_geo.h"
#include "mt_map.h"

#include <furi.h>
#include <gui/elements.h>
#include <storage/storage.h>

#define MT_MAP_MARKS        24 // nodes drawn at once
#define MT_MAP_PAN_X        32
#define MT_MAP_PAN_Y        16
#define MT_MAP_THREAD_STACK 1536 // 1 KB of 2.5 never used on a Flipper
#define MT_MAP_NODE_ZOOM    14 // opened on a node
#define MT_MAP_DEEPEST      16 // without a map

typedef enum {
    MtMapFlagDraw = 1 << 0,
    MtMapFlagExit = 1 << 1,
} MtMapFlag;

typedef struct {
    int16_t x, y; // on the screen
    bool focus;
    bool mine;
    char name[MT_SHORT_NAME_LEN];
} MtMapMark;

typedef struct {
    uint8_t bits[MT_MAP_BYTES];
    MtMapLabel labels[MT_MAP_LABELS];
    uint8_t label_count;
    MtMapMark marks[MT_MAP_MARKS];
    uint8_t mark_count;
    // The window the picture is of: nodes are put on it, not on the one asked for, until
    // that one is drawn.
    int32_t left, top;
    uint8_t zoom;
    uint8_t want_zoom; // asked for: shown at once
    bool have_map;
    bool positions; // any node has one
} MtViewMapModel;

struct MtViewMap {
    View* view;
    MtModel* model;
    uint32_t focus;
    FuriThread* thread;
    FuriMutex* mutex; // the window asked for
    int32_t center_x, center_y; // world pixels at zoom
    uint8_t zoom;
    uint8_t min_zoom, max_zoom;
    // The render thread's.
    Storage* storage;
    File* file;
    MtMap map;
    uint8_t back[MT_MAP_BYTES];
};

// ---- the nodes

// Every node's marks for the window (left, top) at zoom: the focus first, then this radio,
// then the rest while there is room. False when none has a position.
static bool mt_view_map_marks(
    MtViewMap* v,
    int32_t left,
    int32_t top,
    uint8_t zoom,
    MtMapMark* marks,
    uint8_t* count) {
    *count = 0;
    bool any = false;
    mt_model_lock(v->model);
    uint32_t mine = v->model->my_node_num;
    for(int pass = 0; pass < 3; pass++) {
        for(uint16_t i = 0; i < v->model->node_count && *count < MT_MAP_MARKS; i++) {
            const MtNode* n = mt_model_node(v->model, i);
            if(!n->has_position || (n->latitude_i == 0 && n->longitude_i == 0)) continue;
            any = true;
            bool focus = n->num == v->focus, me = n->num == mine;
            if((pass == 0) != focus) continue;
            if(pass > 0 && (pass == 1) != (me && !focus)) continue;
            int32_t x, y;
            mt_geo_world_px(n->latitude_i, n->longitude_i, zoom, &x, &y);
            x -= left;
            y -= top;
            if(x < -4 || y < -4 || x >= MT_MAP_W + 4 || y >= MT_MAP_H + 4) continue;
            MtMapMark* mark = &marks[(*count)++];
            mark->x = (int16_t)x;
            mark->y = (int16_t)y;
            mark->focus = focus;
            mark->mine = me;
            memcpy(mark->name, n->short_name, sizeof(mark->name));
        }
    }
    mt_model_unlock(v->model);
    return any;
}

static void mt_view_map_place_nodes(MtViewMap* v) {
    int32_t left, top;
    uint8_t zoom;
    with_view_model(
        v->view,
        MtViewMapModel * vm,
        {
            left = vm->left;
            top = vm->top;
            zoom = vm->zoom;
        },
        false);
    MtMapMark marks[MT_MAP_MARKS];
    uint8_t count;
    bool any = mt_view_map_marks(v, left, top, zoom, marks, &count);
    with_view_model(
        v->view,
        MtViewMapModel * vm,
        {
            if(vm->left == left && vm->top == top && vm->zoom == zoom) {
                memcpy(vm->marks, marks, sizeof(marks[0]) * count);
                vm->mark_count = count;
            }
            vm->positions = any;
        },
        true);
}

void mt_view_map_update(MtViewMap* v) {
    mt_view_map_place_nodes(v);
}

// Where to start: on the focus, or with every node in sight; on the map's middle when no
// node has a position.
static void mt_view_map_start(MtViewMap* v) {
    int32_t min_x = INT32_MAX, min_y = INT32_MAX, max_x = INT32_MIN, max_y = INT32_MIN;
    bool focus = false;
    mt_model_lock(v->model);
    for(uint16_t i = 0; i < v->model->node_count; i++) {
        const MtNode* n = mt_model_node(v->model, i);
        if(!n->has_position || (n->latitude_i == 0 && n->longitude_i == 0)) continue;
        int32_t x, y;
        mt_geo_world_px(n->latitude_i, n->longitude_i, MT_MAP_DEEPEST, &x, &y);
        if(n->num == v->focus) {
            focus = true;
            min_x = max_x = x;
            min_y = max_y = y;
            break;
        }
        if(x < min_x) min_x = x;
        if(x > max_x) max_x = x;
        if(y < min_y) min_y = y;
        if(y > max_y) max_y = y;
    }
    mt_model_unlock(v->model);

    uint8_t zoom;
    int32_t x, y;
    if(focus) {
        zoom = MT_MAP_NODE_ZOOM;
        x = min_x;
        y = min_y;
    } else if(min_x <= max_x) {
        // The deepest zoom they all fit at, a few pixels in from the edges.
        zoom = MT_MAP_DEEPEST;
        while(zoom > 0 && ((max_x - min_x) >> (MT_MAP_DEEPEST - zoom) > MT_MAP_W - 12 ||
                           (max_y - min_y) >> (MT_MAP_DEEPEST - zoom) > MT_MAP_H - 12)) {
            zoom--;
        }
        x = min_x + (max_x - min_x) / 2;
        y = min_y + (max_y - min_y) / 2;
    } else {
        zoom = v->map.ready ? v->map.header.center_zoom : 4;
        mt_geo_world_px(
            v->map.header.center_lat_i, v->map.header.center_lon_i, MT_MAP_DEEPEST, &x, &y);
    }
    if(zoom > v->max_zoom) zoom = v->max_zoom;
    if(zoom < v->min_zoom) zoom = v->min_zoom;
    v->zoom = zoom;
    v->center_x = x >> (MT_MAP_DEEPEST - zoom);
    v->center_y = y >> (MT_MAP_DEEPEST - zoom);
}

// ---- drawing the map (its own thread: a picture is many reads from the card)

static bool mt_view_map_read(void* context, uint64_t offset, void* buf, size_t len) {
    MtViewMap* v = context;
    return storage_file_seek(v->file, (uint32_t)offset, true) &&
           storage_file_read(v->file, buf, len) == len;
}

static bool mt_view_map_superseded(void* context) {
    UNUSED(context);
    return furi_thread_flags_get() & (MtMapFlagDraw | MtMapFlagExit);
}

static int32_t mt_view_map_thread(void* context) {
    MtViewMap* v = context;
    while(true) {
        uint32_t flags = furi_thread_flags_wait(
            MtMapFlagDraw | MtMapFlagExit, FuriFlagWaitAny, FuriWaitForever);
        if(flags & FuriFlagError) continue;
        if(flags & MtMapFlagExit) break;
        furi_mutex_acquire(v->mutex, FuriWaitForever);
        int32_t left = v->center_x - MT_MAP_W / 2, top = v->center_y - MT_MAP_H / 2;
        uint8_t zoom = v->zoom;
        furi_mutex_release(v->mutex);
        uint32_t start = furi_get_tick();
        if(v->map.ready &&
           !mt_map_draw(&v->map, left, top, zoom, v->back, mt_view_map_superseded, v)) {
            continue; // another window is wanted
        }
        FURI_LOG_I(
            "MtMap",
            "z%u: %u tiles (%u missing) in %lu ms, stack never used %lu",
            zoom,
            v->map.tiles_drawn,
            v->map.tiles_missing,
            furi_get_tick() - start,
            (uint32_t)furi_thread_get_stack_space(furi_thread_get_current_id()));
        if(!v->map.ready) memset(v->back, 0, sizeof(v->back));
        with_view_model(
            v->view,
            MtViewMapModel * vm,
            {
                memcpy(vm->bits, v->back, sizeof(vm->bits));
                memcpy(vm->labels, v->map.labels, sizeof(vm->labels));
                vm->label_count = v->map.ready ? v->map.label_count : 0;
                vm->left = left;
                vm->top = top;
                vm->zoom = zoom;
                vm->mark_count = 0;
            },
            false);
        mt_view_map_place_nodes(v);
    }
    return 0;
}

static void mt_view_map_redraw(MtViewMap* v) {
    with_view_model(v->view, MtViewMapModel * vm, { vm->want_zoom = v->zoom; }, true);
    furi_thread_flags_set(furi_thread_get_id(v->thread), MtMapFlagDraw);
}

// ---- the screen

static bool mt_view_map_overlaps(const int16_t* box, const int16_t (*boxes)[4], uint8_t count) {
    for(uint8_t i = 0; i < count; i++) {
        if(box[0] < boxes[i][2] && boxes[i][0] < box[2] && box[1] < boxes[i][3] &&
           boxes[i][1] < box[3]) {
            return true;
        }
    }
    return false;
}

// Text on a clear patch, kept on the screen, if it does not cover what is there already
// (or, forced, whatever it covers).
static bool mt_view_map_text(
    Canvas* canvas,
    int16_t x,
    int16_t y,
    const char* text,
    int16_t (*boxes)[4],
    uint8_t* count,
    uint8_t room,
    bool force) {
    int16_t w = (int16_t)canvas_string_width(canvas, text);
    if(x < 0) x = 0;
    if(x + w > MT_MAP_W) x = (int16_t)(MT_MAP_W - w);
    if(y < 7) y = 7;
    if(y > MT_MAP_H - 1) y = MT_MAP_H - 1;
    int16_t box[4] = {(int16_t)(x - 1), (int16_t)(y - 7), (int16_t)(x + w + 1), (int16_t)(y + 1)};
    if(!force &&
       (*count >= room || mt_view_map_overlaps(box, (const int16_t(*)[4])boxes, *count))) {
        return false;
    }
    if(*count < room) memcpy(boxes[(*count)++], box, sizeof(box));
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_box(canvas, box[0], box[1], (size_t)(box[2] - box[0]), (size_t)(box[3] - box[1]));
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_str(canvas, x, y, text);
    return true;
}

static void mt_view_map_draw(Canvas* canvas, void* model) {
    MtViewMapModel* vm = model;
    canvas_clear(canvas);
    canvas_draw_xbm(canvas, 0, 0, MT_MAP_W, MT_MAP_H, vm->bits);
    canvas_set_font(canvas, FontKeyboard);

    int16_t boxes[MT_MAP_LABELS + MT_MAP_MARKS + 4][4];
    uint8_t count = 0;
    const uint8_t room = COUNT_OF(boxes);

    // The corners first: they always show. The map's credit, as its license asks.
    char zoom[8];
    snprintf(zoom, sizeof(zoom), "z%u", vm->want_zoom);
    mt_view_map_text(canvas, MT_MAP_W, MT_MAP_H - 1, zoom, boxes, &count, room, true);
    if(vm->have_map)
        mt_view_map_text(canvas, 0, MT_MAP_H - 1, "(c)OSM", boxes, &count, room, true);
    // The logo in the top left: names keep out of its corner.
    const int16_t logo_box[4] = {0, 0, 18, 12};
    memcpy(boxes[count++], logo_box, sizeof(logo_box));
    // The logo, its black only: what is under it shows through.
    if(mt_icon_logo) {
        canvas_set_bitmap_mode(canvas, true);
        canvas_draw_icon(canvas, 1, 1, mt_icon_logo);
        canvas_set_bitmap_mode(canvas, false);
    }

    // The nodes, over the map: the focus ringed and named, this radio hollow.
    for(uint8_t i = 0; i < vm->mark_count; i++) {
        const MtMapMark* m = &vm->marks[i];
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_box(canvas, m->x - 2, m->y - 2, 5, 5);
        canvas_set_color(canvas, ColorBlack);
        if(m->mine) {
            canvas_draw_frame(canvas, m->x - 2, m->y - 2, 5, 5);
        } else {
            canvas_draw_box(canvas, m->x - 1, m->y - 1, 3, 3);
        }
        if(m->focus) canvas_draw_circle(canvas, m->x, m->y, 5);
    }
    for(uint8_t i = 0; i < vm->mark_count; i++) {
        const MtMapMark* m = &vm->marks[i];
        int16_t box[4] = {
            (int16_t)(m->x - 3), (int16_t)(m->y - 3), (int16_t)(m->x + 4), (int16_t)(m->y + 4)};
        if(count < room) memcpy(boxes[count++], box, sizeof(box));
    }
    // Names: the focus's and this radio's, then the towns, then the others' as room allows.
    for(int pass = 0; pass < 3; pass++) {
        if(pass == 1) {
            for(uint8_t i = 0; i < vm->label_count; i++) {
                const MtMapLabel* l = &vm->labels[i];
                int16_t w = (int16_t)canvas_string_width(canvas, l->text);
                mt_view_map_text(
                    canvas,
                    (int16_t)(l->x - w / 2),
                    (int16_t)(l->y - 2),
                    l->text,
                    boxes,
                    &count,
                    room,
                    false);
            }
            continue;
        }
        for(uint8_t i = 0; i < vm->mark_count; i++) {
            const MtMapMark* m = &vm->marks[i];
            if((pass == 0) != (m->focus || m->mine)) continue;
            if(m->x < 0 || m->y < 0 || m->x >= MT_MAP_W || m->y >= MT_MAP_H) continue;
            int16_t w = (int16_t)canvas_string_width(canvas, m->name);
            int16_t right = (int16_t)(m->x + 5), left = (int16_t)(m->x - 5 - w);
            int16_t y = (int16_t)(m->y + 3);
            // The focus is always named: to the right, or the left when that is off the edge.
            if(mt_view_map_text(canvas, right, y, m->name, boxes, &count, room, false)) continue;
            if(mt_view_map_text(canvas, left, y, m->name, boxes, &count, room, false)) continue;
            if(m->focus) {
                mt_view_map_text(
                    canvas,
                    right + w <= MT_MAP_W ? right : left,
                    y,
                    m->name,
                    boxes,
                    &count,
                    room,
                    true);
            }
        }
    }

    if(!vm->have_map || !vm->positions) {
        canvas_set_font(canvas, FontSecondary);
        const char* say = !vm->positions ? "No node has a position yet" : "No map on the SD card";
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_box(canvas, 0, 0, MT_MAP_W, 11);
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_str_aligned(canvas, MT_MAP_W / 2, 1, AlignCenter, AlignTop, say);
    }
}

static bool mt_view_map_input(InputEvent* event, void* context) {
    MtViewMap* v = context;
    if(event->type != InputTypeShort && event->type != InputTypeRepeat &&
       event->type != InputTypeLong) {
        return false;
    }
    furi_mutex_acquire(v->mutex, FuriWaitForever);
    bool moved = true;
    if(event->key == InputKeyLeft) {
        v->center_x -= MT_MAP_PAN_X;
    } else if(event->key == InputKeyRight) {
        v->center_x += MT_MAP_PAN_X;
    } else if(event->key == InputKeyUp) {
        v->center_y -= MT_MAP_PAN_Y;
    } else if(event->key == InputKeyDown) {
        v->center_y += MT_MAP_PAN_Y;
    } else if(event->key == InputKeyOk && event->type == InputTypeShort && v->zoom < v->max_zoom) {
        v->zoom++;
        v->center_x *= 2;
        v->center_y *= 2;
    } else if(event->key == InputKeyOk && event->type == InputTypeLong && v->zoom > v->min_zoom) {
        v->zoom--;
        v->center_x /= 2;
        v->center_y /= 2;
    } else {
        moved = false;
    }
    furi_mutex_release(v->mutex);
    if(moved) mt_view_map_redraw(v);
    return moved || event->key != InputKeyBack;
}

MtViewMap* mt_view_map_alloc(MtModel* model, uint32_t focus) {
    MtViewMap* v = malloc(sizeof(MtViewMap));
    memset(v, 0, sizeof(*v));
    v->model = model;
    v->focus = focus;
    v->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    v->storage = furi_record_open(RECORD_STORAGE);
    v->file = storage_file_alloc(v->storage);
    if(storage_file_open(v->file, MT_MAP_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
        mt_map_open(&v->map, mt_view_map_read, v);
    }
    v->min_zoom = v->map.ready ? mt_map_min_zoom(&v->map) : 2;
    v->max_zoom = v->map.ready ? mt_map_max_zoom(&v->map) : MT_MAP_DEEPEST;
    mt_view_map_start(v);

    v->view = view_alloc();
    view_set_context(v->view, v);
    view_allocate_model(v->view, ViewModelTypeLocking, sizeof(MtViewMapModel));
    with_view_model(
        v->view,
        MtViewMapModel * vm,
        {
            memset(vm, 0, sizeof(*vm));
            vm->have_map = v->map.ready;
            vm->positions = true;
            vm->left = v->center_x - MT_MAP_W / 2;
            vm->top = v->center_y - MT_MAP_H / 2;
            vm->zoom = v->zoom;
            vm->want_zoom = v->zoom;
        },
        false);
    view_set_draw_callback(v->view, mt_view_map_draw);
    view_set_input_callback(v->view, mt_view_map_input);

    v->thread = furi_thread_alloc_ex("MtMap", MT_MAP_THREAD_STACK, mt_view_map_thread, v);
    furi_thread_start(v->thread);
    mt_view_map_redraw(v);
    return v;
}

void mt_view_map_free(MtViewMap* v) {
    furi_thread_flags_set(furi_thread_get_id(v->thread), MtMapFlagExit);
    furi_thread_join(v->thread);
    furi_thread_free(v->thread);
    view_free(v->view);
    storage_file_close(v->file);
    storage_file_free(v->file);
    furi_record_close(RECORD_STORAGE);
    furi_mutex_free(v->mutex);
    free(v);
}

View* mt_view_map_get_view(MtViewMap* v) {
    return v->view;
}
