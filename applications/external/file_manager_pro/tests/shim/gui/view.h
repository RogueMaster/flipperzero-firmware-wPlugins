/* Host-test shim for <gui/view.h>. */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <gui/gui.h>
#include <input/input.h>

typedef struct View View;

typedef enum {
    ViewModelTypeLocking = 0,
    ViewModelTypeLockFree,
} ViewModelType;

typedef void (*ViewDrawCallback)(Canvas* canvas, void* model);
typedef bool (*ViewInputCallback)(InputEvent* event, void* context);

View* view_alloc(void);
void view_free(View* view);
void view_set_draw_callback(View* view, ViewDrawCallback callback);
void view_set_input_callback(View* view, ViewInputCallback callback);
void view_set_context(View* view, void* context);
void view_allocate_model(View* view, ViewModelType type, size_t size);
void* view_get_model(View* view);
void view_commit_model(View* view, bool update);
