// SPDX-License-Identifier: GPL-3.0-only
#include "mt_view_list.h"
#include "mt_view_header.h"
#include "mt_view_text.h"

#include <gui/elements.h>

struct MtListItem {
    MtList* list;
    char label[MT_LIST_LABEL];
    char value[MT_LIST_VALUE];
    uint32_t index; // a menu row's, as added
    uint8_t values_count; // 0: a menu row
    uint8_t value_index;
    MtListPickCallback pick;
    MtListChangeCallback change;
    void* context;
};

struct MtList {
    View* view;
    // The rows live here, not in the view's model, so that an item's address stays put; the
    // model's lock guards them all the same (every change is made inside with_view_model).
    MtListItem items[MT_LIST_MAX];
};

typedef struct {
    MtList* list;
    char title[MT_LIST_TITLE];
    uint8_t count;
    uint8_t cursor;
    uint8_t top;
} MtListModel;

#define MT_LIST_ROW_BASE 10 // the text's baseline in a row

static void mt_list_draw(Canvas* canvas, void* _model) {
    MtListModel* vm = _model;
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    mt_view_header_draw(canvas, vm->title, NULL);
    canvas_set_font(canvas, FontSecondary);
    bool scroll = vm->count > MT_VIEW_LIST_ROWS;
    int32_t width = scroll ? 123 : 128;
    for(uint8_t row = 0; row < MT_VIEW_LIST_ROWS && vm->top + row < vm->count; row++) {
        uint8_t i = vm->top + row;
        const MtListItem* item = &vm->list->items[i];
        int32_t y = MT_VIEW_LIST_TOP + row * MT_VIEW_TEXT_EMOJI_ROW_H;
        int32_t base = y + MT_LIST_ROW_BASE;
        if(i == vm->cursor) {
            canvas_set_color(canvas, ColorBlack);
            canvas_draw_box(canvas, 0, y + 1, width, MT_VIEW_TEXT_EMOJI_ROW_H - 1);
            canvas_set_color(canvas, ColorWhite);
        }
        canvas_draw_str(canvas, 3, base, item->label);
        if(item->values_count) {
            // The value at the right, between arrows where it can still go that way.
            int32_t right = width - 3;
            if(item->value_index + 1 < item->values_count) {
                canvas_draw_str_aligned(canvas, right, base, AlignRight, AlignBottom, ">");
            }
            right -= 7;
            canvas_draw_str_aligned(canvas, right, base, AlignRight, AlignBottom, item->value);
            if(item->value_index > 0) {
                int32_t left = right - (int32_t)canvas_string_width(canvas, item->value) - 7;
                canvas_draw_str(canvas, left, base, "<");
            }
        }
        canvas_set_color(canvas, ColorBlack);
    }
    if(scroll) {
        elements_scrollbar_pos(
            canvas,
            127,
            MT_VIEW_LIST_TOP + 1,
            MT_VIEW_LIST_ROWS * MT_VIEW_TEXT_EMOJI_ROW_H - 1,
            vm->cursor,
            vm->count);
    }
}

static void mt_list_follow(MtListModel* vm) {
    if(vm->cursor < vm->top) vm->top = vm->cursor;
    if(vm->cursor >= vm->top + MT_VIEW_LIST_ROWS) vm->top = vm->cursor - MT_VIEW_LIST_ROWS + 1;
}

static bool mt_list_input(InputEvent* event, void* context) {
    MtList* list = context;
    if(event->key == InputKeyBack) return false;
    if(event->type != InputTypeShort && event->type != InputTypeRepeat) {
        return event->key != InputKeyBack;
    }
    // What to call, once the lock is let go: the callbacks may change the list.
    MtListItem* picked = NULL;
    MtListItem* changed = NULL;
    with_view_model(
        list->view,
        MtListModel * vm,
        {
            if(vm->count) {
                MtListItem* item = &list->items[vm->cursor];
                if(event->key == InputKeyUp) {
                    vm->cursor = (uint8_t)((vm->cursor + vm->count - 1) % vm->count);
                } else if(event->key == InputKeyDown) {
                    vm->cursor = (uint8_t)((vm->cursor + 1) % vm->count);
                } else if(event->key == InputKeyLeft && item->values_count && item->value_index > 0) {
                    item->value_index--;
                    changed = item;
                } else if(
                    event->key == InputKeyRight && item->values_count &&
                    item->value_index + 1 < item->values_count) {
                    item->value_index++;
                    changed = item;
                } else if(
                    event->key == InputKeyOk && event->type == InputTypeShort &&
                    !item->values_count) {
                    picked = item;
                }
                mt_list_follow(vm);
            }
        },
        true);
    if(changed && changed->change) changed->change(changed);
    if(picked && picked->pick) picked->pick(picked->context, picked->index);
    return true;
}

MtList* mt_list_alloc(void) {
    MtList* list = malloc(sizeof(MtList));
    memset(list, 0, sizeof(MtList));
    list->view = view_alloc();
    view_set_context(list->view, list);
    view_allocate_model(list->view, ViewModelTypeLocking, sizeof(MtListModel));
    with_view_model(
        list->view,
        MtListModel * vm,
        {
            memset(vm, 0, sizeof(*vm));
            vm->list = list;
        },
        false);
    view_set_draw_callback(list->view, mt_list_draw);
    view_set_input_callback(list->view, mt_list_input);
    return list;
}

void mt_list_free(MtList* list) {
    furi_check(list);
    view_free(list->view);
    free(list);
}

View* mt_list_get_view(MtList* list) {
    return list->view;
}

void mt_list_reset(MtList* list) {
    with_view_model(
        list->view,
        MtListModel * vm,
        {
            memset(list->items, 0, sizeof(list->items));
            vm->title[0] = '\0';
            vm->count = vm->cursor = vm->top = 0;
        },
        true);
}

void mt_list_set_header(MtList* list, const char* title) {
    with_view_model(
        list->view, MtListModel * vm, { strlcpy(vm->title, title, sizeof(vm->title)); }, true);
}

static MtListItem* mt_list_new(MtList* list, const char* label) {
    MtListItem* item = NULL;
    with_view_model(
        list->view,
        MtListModel * vm,
        {
            furi_check(vm->count < MT_LIST_MAX);
            item = &list->items[vm->count++];
            memset(item, 0, sizeof(*item));
            item->list = list;
            strlcpy(item->label, label, sizeof(item->label));
        },
        true);
    return item;
}

void mt_list_add_item(
    MtList* list,
    const char* label,
    uint32_t index,
    MtListPickCallback callback,
    void* context) {
    MtListItem* item = mt_list_new(list, label);
    item->index = index;
    item->pick = callback;
    item->context = context;
}

void mt_list_set_selected_item(MtList* list, uint32_t index) {
    with_view_model(
        list->view,
        MtListModel * vm,
        {
            for(uint8_t i = 0; i < vm->count; i++) {
                if(!list->items[i].values_count && list->items[i].index == index) vm->cursor = i;
            }
            vm->top = 0;
            mt_list_follow(vm);
        },
        true);
}

MtListItem* mt_list_add(
    MtList* list,
    const char* label,
    uint8_t values_count,
    MtListChangeCallback callback,
    void* context) {
    MtListItem* item = mt_list_new(list, label);
    item->values_count = values_count;
    item->change = callback;
    item->context = context;
    return item;
}

uint8_t mt_list_get_selected_item_index(MtList* list) {
    uint8_t cursor = 0;
    with_view_model(list->view, MtListModel * vm, { cursor = vm->cursor; }, false);
    return cursor;
}

void mt_list_item_set_value_index(MtListItem* item, uint8_t index) {
    with_view_model(
        item->list->view,
        MtListModel * vm,
        {
            UNUSED(vm);
            item->value_index = index < item->values_count ? index : 0;
        },
        true);
}

void mt_list_item_set_value_text(MtListItem* item, const char* text) {
    with_view_model(
        item->list->view,
        MtListModel * vm,
        {
            UNUSED(vm);
            strlcpy(item->value, text, sizeof(item->value));
        },
        true);
}

uint8_t mt_list_item_get_value_index(MtListItem* item) {
    return item->value_index;
}

void* mt_list_item_get_context(MtListItem* item) {
    return item->context;
}
