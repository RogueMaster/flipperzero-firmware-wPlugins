/* Fake GUI layer for host tests: 128x64 monochrome framebuffer recorder plus
 * minimal View / ViewDispatcher / TextInput / notification / furi shims. */
#include "fake_platform.h"

#include <gui/gui.h>
#include <gui/modules/text_input.h>
#include <gui/view.h>
#include <gui/view_dispatcher.h>
#include <notification/notification.h>
#include <notification/notification_messages.h>
#include <toolbox/version.h>

/* ---- framebuffer -------------------------------------------------------- */

struct Canvas {
    uint8_t px[64][128]; /* 1 = black pixel (on), 0 = white */
    Color color;
};

static Canvas g_canvas;
static int g_oob = 0;

void fake_canvas_reset(void) {
    memset(&g_canvas, 0, sizeof(g_canvas));
    g_oob = 0;
}

int fake_oob_count(void) {
    return g_oob;
}

static void px_set(int32_t x, int32_t y, Color color) {
    if(x < 0 || x >= 128 || y < 0 || y >= 64) {
        g_oob++; /* real firmware would silently clip this pixel */
        return;
    }
    g_canvas.px[y][x] = (color == ColorBlack) ? 1 : 0;
}

void canvas_clear(Canvas* canvas) {
    if(!canvas) return;
    memset(canvas->px, 0, sizeof(canvas->px));
}

void canvas_set_color(Canvas* canvas, Color color) {
    if(canvas) canvas->color = color;
}

void canvas_draw_dot(Canvas* canvas, int32_t x, int32_t y) {
    if(!canvas) return;
    px_set(x, y, canvas->color);
}

void canvas_draw_box(Canvas* canvas, int32_t x, int32_t y, size_t width, size_t height) {
    if(!canvas) return;
    for(size_t dy = 0; dy < height; dy++) {
        for(size_t dx = 0; dx < width; dx++)
            px_set(x + (int32_t)dx, y + (int32_t)dy, canvas->color);
    }
}

void canvas_draw_frame(Canvas* canvas, int32_t x, int32_t y, size_t width, size_t height) {
    if(!canvas || width == 0 || height == 0) return;
    for(size_t dx = 0; dx < width; dx++) {
        px_set(x + (int32_t)dx, y, canvas->color);
        px_set(x + (int32_t)dx, y + (int32_t)height - 1, canvas->color);
    }
    for(size_t dy = 0; dy < height; dy++) {
        px_set(x, y + (int32_t)dy, canvas->color);
        px_set(x + (int32_t)width - 1, y + (int32_t)dy, canvas->color);
    }
}

void canvas_draw_xbm(
    Canvas* canvas,
    int32_t x,
    int32_t y,
    size_t width,
    size_t height,
    const uint8_t* data) {
    if(!canvas || !data) return;
    size_t stride = (width + 7) / 8;
    for(size_t row = 0; row < height; row++) {
        for(size_t col = 0; col < width; col++) {
            uint8_t byte = data[row * stride + col / 8];
            if(byte & (1U << (col % 8))) px_set(x + (int32_t)col, y + (int32_t)row, canvas->color);
        }
    }
}

int fake_count_on(void) {
    int n = 0;
    for(int y = 0; y < 64; y++)
        for(int x = 0; x < 128; x++)
            n += g_canvas.px[y][x];
    return n;
}

bool fake_pixel(int x, int y) {
    if(x < 0 || x >= 128 || y < 0 || y >= 64) return false;
    return g_canvas.px[y][x] != 0;
}

/* ---- View --------------------------------------------------------------- */

struct View {
    ViewDrawCallback draw_cb;
    ViewInputCallback input_cb;
    void* context;
    void* model;
    size_t model_size;
};

View* view_alloc(void) {
    return (View*)calloc(1, sizeof(View));
}

void view_free(View* view) {
    if(!view) return;
    free(view->model);
    free(view);
}

void view_set_draw_callback(View* view, ViewDrawCallback callback) {
    if(view) view->draw_cb = callback;
}

void view_set_input_callback(View* view, ViewInputCallback callback) {
    if(view) view->input_cb = callback;
}

void view_set_context(View* view, void* context) {
    if(view) view->context = context;
}

void view_allocate_model(View* view, ViewModelType type, size_t size) {
    (void)type;
    if(!view) return;
    free(view->model);
    view->model = calloc(1, size ? size : 1);
    view->model_size = size;
}

void* view_get_model(View* view) {
    return view ? view->model : NULL;
}

void view_commit_model(View* view, bool update) {
    (void)view;
    (void)update; /* the fake renderer draws on demand via fake_render() */
}

/* ---- Text input --------------------------------------------------------- */

struct TextInput {
    View view;
    TextInputCallback callback;
    void* context;
    char* buffer;
    size_t buffer_size;
    size_t min_length;
    bool clear_default;
    char header[64];
    bool active;
};

TextInput* text_input_alloc(void) {
    return (TextInput*)calloc(1, sizeof(TextInput));
}

void text_input_free(TextInput* text_input) {
    free(text_input);
}

View* text_input_get_view(TextInput* text_input) {
    return text_input ? &text_input->view : NULL;
}

void text_input_reset(TextInput* text_input) {
    if(!text_input) return;
    text_input->callback = NULL;
    text_input->context = NULL;
    text_input->buffer = NULL;
    text_input->buffer_size = 0;
    text_input->min_length = 0;
    text_input->active = false;
}

void text_input_set_header_text(TextInput* text_input, const char* text) {
    if(!text_input) return;
    fmp_strlcpy(text_input->header, text ? text : "", sizeof(text_input->header));
}

void text_input_set_minimum_length(TextInput* text_input, size_t minimum_length) {
    if(text_input) text_input->min_length = minimum_length;
}

void text_input_set_result_callback(
    TextInput* text_input,
    TextInputCallback callback,
    void* callback_context,
    char* text_buffer,
    size_t text_buffer_size,
    bool clear_default_text) {
    if(!text_input) return;
    text_input->callback = callback;
    text_input->context = callback_context;
    text_input->buffer = text_buffer;
    text_input->buffer_size = text_buffer_size;
    text_input->clear_default = clear_default_text;
    text_input->active = true;
}

/* ---- View dispatcher ---------------------------------------------------- */

#define FMP_FAKE_MAX_VIEWS 4

struct ViewDispatcher {
    void* context;
    ViewDispatcherCustomEventCallback custom_cb;
    ViewDispatcherNavigationEventCallback nav_cb;
    ViewDispatcherTickEventCallback tick_cb;
    uint32_t tick_period;
    View* views[FMP_FAKE_MAX_VIEWS];
    uint32_t ids[FMP_FAKE_MAX_VIEWS];
    int count;
    int current;
    bool running;
    bool stop;
};

ViewDispatcher* view_dispatcher_alloc(void) {
    ViewDispatcher* d = (ViewDispatcher*)calloc(1, sizeof(ViewDispatcher));
    if(d) d->current = -1;
    return d;
}

void view_dispatcher_free(ViewDispatcher* view_dispatcher) {
    free(view_dispatcher);
}

void view_dispatcher_run(ViewDispatcher* view_dispatcher) {
    if(view_dispatcher) view_dispatcher->running = true;
}

void view_dispatcher_stop(ViewDispatcher* view_dispatcher) {
    if(view_dispatcher) {
        view_dispatcher->stop = true;
        view_dispatcher->running = false;
    }
}

void view_dispatcher_attach_to_gui(
    ViewDispatcher* view_dispatcher,
    Gui* gui,
    ViewDispatcherType type) {
    (void)view_dispatcher;
    (void)gui;
    (void)type;
}

void view_dispatcher_set_event_callback_context(ViewDispatcher* view_dispatcher, void* context) {
    if(view_dispatcher) view_dispatcher->context = context;
}

void view_dispatcher_set_custom_event_callback(
    ViewDispatcher* view_dispatcher,
    ViewDispatcherCustomEventCallback callback) {
    if(view_dispatcher) view_dispatcher->custom_cb = callback;
}

void view_dispatcher_set_navigation_event_callback(
    ViewDispatcher* view_dispatcher,
    ViewDispatcherNavigationEventCallback callback) {
    if(view_dispatcher) view_dispatcher->nav_cb = callback;
}

void view_dispatcher_set_tick_event_callback(
    ViewDispatcher* view_dispatcher,
    ViewDispatcherTickEventCallback callback,
    uint32_t period) {
    if(!view_dispatcher) return;
    view_dispatcher->tick_cb = callback;
    view_dispatcher->tick_period = period;
}

void view_dispatcher_add_view(ViewDispatcher* view_dispatcher, uint32_t view_id, View* view) {
    if(!view_dispatcher || view_dispatcher->count >= FMP_FAKE_MAX_VIEWS) return;
    view_dispatcher->ids[view_dispatcher->count] = view_id;
    view_dispatcher->views[view_dispatcher->count] = view;
    view_dispatcher->count++;
}

void view_dispatcher_remove_view(ViewDispatcher* view_dispatcher, uint32_t view_id) {
    if(!view_dispatcher) return;
    for(int i = 0; i < view_dispatcher->count; i++) {
        if(view_dispatcher->ids[i] != view_id) continue;
        for(int j = i; j + 1 < view_dispatcher->count; j++) {
            view_dispatcher->ids[j] = view_dispatcher->ids[j + 1];
            view_dispatcher->views[j] = view_dispatcher->views[j + 1];
        }
        view_dispatcher->count--;
        if(view_dispatcher->current >= view_dispatcher->count)
            view_dispatcher->current = view_dispatcher->count - 1;
        return;
    }
}

void view_dispatcher_switch_to_view(ViewDispatcher* view_dispatcher, uint32_t view_id) {
    if(!view_dispatcher) return;
    for(int i = 0; i < view_dispatcher->count; i++) {
        if(view_dispatcher->ids[i] == view_id) {
            view_dispatcher->current = i;
            return;
        }
    }
}

static View* current_view(FmpApp* app) {
    ViewDispatcher* d = app ? app->dispatcher : NULL;
    if(!d || d->current < 0 || d->current >= d->count) return NULL;
    return d->views[d->current];
}

static uint32_t current_view_id(FmpApp* app) {
    ViewDispatcher* d = app ? app->dispatcher : NULL;
    if(!d || d->current < 0 || d->current >= d->count) return 0;
    return d->ids[d->current];
}

void view_dispatcher_send_custom_event(ViewDispatcher* view_dispatcher, uint32_t event) {
    if(view_dispatcher && view_dispatcher->custom_cb)
        view_dispatcher->custom_cb(view_dispatcher->context, event);
}

const Canvas* fake_render(FmpApp* app) {
    fake_canvas_reset();
    if(!app || !app->view) return &g_canvas;
    View* v = app->view;
    if(v->draw_cb) v->draw_cb(&g_canvas, v->model);
    return &g_canvas;
}

/* ---- Input routing ------------------------------------------------------ */

void fake_input(FmpApp* app, InputKey key, InputType type) {
    if(!app || !app->dispatcher) return;
    ViewDispatcher* d = app->dispatcher;
    if(current_view_id(app) == FMP_VIEW_TEXT_INPUT) {
        /* TextInput view: Short Back closes the keyboard via the navigation callback. */
        if(key == InputKeyBack && type == InputTypeShort) {
            if(d->nav_cb) d->nav_cb(d->context);
        }
        return;
    }
    View* v = current_view(app);
    if(!v) return;
    InputEvent ev = {.key = key, .type = type};
    bool consumed = v->input_cb ? v->input_cb(&ev, v->context) : false;
    if(!consumed && key == InputKeyBack) {
        if(d->nav_cb) d->nav_cb(d->context);
    }
}

void fake_tap(FmpApp* app, InputKey key) {
    fake_input(app, key, InputTypeShort);
}

void fake_hold(FmpApp* app, InputKey key) {
    fake_input(app, key, InputTypeLong);
}

void fake_back(FmpApp* app) {
    fake_input(app, InputKeyBack, InputTypeShort);
}

void fake_ok(FmpApp* app) {
    fake_input(app, InputKeyOk, InputTypeShort);
}

void fake_long_ok(FmpApp* app) {
    fake_input(app, InputKeyOk, InputTypeLong);
}

bool fake_text_visible(FmpApp* app) {
    return current_view_id(app) == FMP_VIEW_TEXT_INPUT;
}

bool fake_text_submit(FmpApp* app, const char* text) {
    if(!app || !app->text_input) return false;
    if(current_view_id(app) != FMP_VIEW_TEXT_INPUT) return false;
    TextInput* ti = app->text_input;
    if(!ti->callback || !ti->buffer) return false;
    if(!text) text = "";
    size_t len = strlen(text);
    size_t min_len = ti->min_length;
    if(len < min_len) return false; /* keyboard would refuse to submit */
    if(len >= ti->buffer_size) len = ti->buffer_size - 1;
    memcpy(ti->buffer, text, len);
    ti->buffer[len] = 0;
    ti->active = false;
    ti->callback(ti->context);
    return true;
}

int fake_run_ticks(FmpApp* app, int max_ticks) {
    if(!app || !app->dispatcher) return 0;
    ViewDispatcher* d = app->dispatcher;
    int n = 0;
    while(n < max_ticks) {
        if(app->screen == FmpScreenConflict) break;
        if(!fmp_ui_needs_tick(app)) break;
        if(d->tick_cb) d->tick_cb(d->context);
        n++;
    }
    return n;
}

/* ---- furi / notification / version shims -------------------------------- */

static int g_vibro_count = 0;
static struct {
    int dummy;
} g_gui, g_notifications;

const NotificationSequence sequence_single_vibro = {0};
const NotificationSequence sequence_double_vibro = {1};

int fake_vibro_count(void) {
    return g_vibro_count;
}

void notification_message(NotificationApp* app, const NotificationSequence* sequence) {
    (void)app;
    (void)sequence;
    g_vibro_count++;
}

void* furi_record_open(const char* name) {
    if(!name) return NULL;
    if(strcmp(name, RECORD_GUI) == 0) return &g_gui;
    if(strcmp(name, RECORD_STORAGE) == 0) return fake_storage_instance();
    if(strcmp(name, RECORD_NOTIFICATION) == 0) return &g_notifications;
    return NULL;
}

void furi_record_close(const char* name) {
    (void)name;
}

static uint32_t g_fake_epoch = 1766000000U; /* fixed "now" for reproducible tests */

uint32_t furi_hal_rtc_get_timestamp(void) {
    return g_fake_epoch;
}

static const Version g_version = {
    .git_hash = "host-test",
    .git_branch = "test",
    .build_date = "2026-12-20",
    .version = "host-test",
    .target = "f7",
};

const Version* version_get(void) {
    return &g_version;
}
