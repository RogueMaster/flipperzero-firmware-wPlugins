#include <furi.h>
#include <gui/gui.h>
#include <input/input.h>
#include <storage/storage.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

#define MAX_ITEMS 300
#define NAME_LEN  36
#define QTY_LEN   12
#define DATA_DIR  EXT_PATH("apps_data/shopping_list")
#define LIST_FILE EXT_PATH("apps_data/shopping_list/list.txt")
#define DONE_FILE EXT_PATH("apps_data/shopping_list/done.txt")

typedef enum {
    ScreenMenu,
    ScreenList,
    ScreenConfirmReset,
    ScreenHelp,
} Screen;

typedef struct {
    char name[NAME_LEN];
    char qty[QTY_LEN];
    bool done;
} Item;

typedef struct {
    Gui* gui;
    ViewPort* view_port;
    FuriMessageQueue* queue;
    Screen screen;
    bool running;
    uint8_t menu_sel;
    Item items[MAX_ITEMS];
    uint16_t item_count;
    uint16_t sel;
    uint16_t top;
    bool sample_created;
    bool load_error;
} App;

static const char* SAMPLE = "# Shopping List - one item per line, optional quantity after |\n"
                            "# Edit this file on your PC. Lines starting with # are ignored.\n"
                            "Milk|2\n"
                            "Bread\n"
                            "Eggs|12\n"
                            "Pasta|500g\n"
                            "Tomatoes\n"
                            "Cheese\n"
                            "Coffee\n"
                            "Toilet paper|4\n";

static void copy_trimmed(char* dst, size_t dst_size, const char* src, size_t len) {
    while(len > 0 && (src[0] == ' ' || src[0] == '\t')) {
        src++;
        len--;
    }
    while(len > 0 && (src[len - 1] == ' ' || src[len - 1] == '\t' || src[len - 1] == '\r'))
        len--;
    if(len >= dst_size) len = dst_size - 1;
    memcpy(dst, src, len);
    dst[len] = '\0';
}

static uint16_t count_done(App* app) {
    uint16_t done = 0;
    for(uint16_t i = 0; i < app->item_count; i++) {
        if(app->items[i].done) done++;
    }
    return done;
}

// one list.txt line: Name or Name|quantity, file order is kept
static void parse_list_line(App* app, char* line, size_t len) {
    if(app->item_count >= MAX_ITEMS) return;
    size_t off = 0;
    while(off < len && (line[off] == ' ' || line[off] == '\t'))
        off++;
    if(off >= len || line[off] == '#' || line[off] == '\r') return;
    char* sep = NULL;
    for(size_t i = off; i < len; i++) {
        if(line[i] == '|') {
            sep = line + i;
            break;
        }
    }
    Item* item = &app->items[app->item_count];
    item->done = false;
    item->qty[0] = '\0';
    if(sep) {
        copy_trimmed(item->name, NAME_LEN, line + off, (size_t)(sep - (line + off)));
        copy_trimmed(item->qty, QTY_LEN, sep + 1, len - (size_t)(sep + 1 - line));
    } else {
        copy_trimmed(item->name, NAME_LEN, line + off, len - off);
    }
    if(item->name[0] == '\0') return;
    app->item_count++;
}

// one done.txt line: the name of a ticked item
static void parse_done_line(App* app, char* line, size_t len) {
    char name[NAME_LEN];
    copy_trimmed(name, NAME_LEN, line, len);
    if(name[0] == '\0' || name[0] == '#') return;
    // tick the first not-yet-ticked item with this name, so duplicate
    // names in the list keep working one tick at a time
    for(uint16_t i = 0; i < app->item_count; i++) {
        if(!app->items[i].done && strcmp(app->items[i].name, name) == 0) {
            app->items[i].done = true;
            return;
        }
    }
}

// stream a file line by line: no big buffer in the app heap
static void stream_lines(App* app, File* file, void (*parse)(App*, char*, size_t)) {
    char chunk[256];
    char line[160];
    size_t line_len = 0;
    bool line_overflow = false;
    size_t read;
    while((read = storage_file_read(file, chunk, sizeof(chunk))) > 0) {
        for(size_t i = 0; i < read; i++) {
            char c = chunk[i];
            if(c == '\n') {
                if(!line_overflow) parse(app, line, line_len);
                line_len = 0;
                line_overflow = false;
            } else if(line_len < sizeof(line)) {
                line[line_len++] = c;
            } else {
                line_overflow = true;
            }
        }
    }
    if(line_len > 0 && !line_overflow) parse(app, line, line_len);
}

static void load_items(App* app) {
    app->load_error = false;
    app->sample_created = false;
    app->item_count = 0;
    Storage* storage = furi_record_open(RECORD_STORAGE);
    storage_common_mkdir(storage, EXT_PATH("apps_data"));
    storage_common_mkdir(storage, DATA_DIR);

    File* file = storage_file_alloc(storage);
    if(!storage_file_open(file, LIST_FILE, FSAM_READ, FSOM_OPEN_EXISTING)) {
        storage_file_close(file);
        // first run: create an editable sample list
        if(storage_file_open(file, LIST_FILE, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
            storage_file_write(file, SAMPLE, strlen(SAMPLE));
            storage_file_close(file);
            app->sample_created = true;
        } else {
            storage_file_close(file);
            app->load_error = true;
        }
        if(!storage_file_open(file, LIST_FILE, FSAM_READ, FSOM_OPEN_EXISTING)) {
            storage_file_close(file);
            storage_file_free(file);
            furi_record_close(RECORD_STORAGE);
            app->load_error = true;
            return;
        }
    }
    stream_lines(app, file, parse_list_line);
    storage_file_close(file);

    // restore ticks saved on the previous run, if any
    if(storage_file_open(file, DONE_FILE, FSAM_READ, FSOM_OPEN_EXISTING)) {
        stream_lines(app, file, parse_done_line);
        storage_file_close(file);
    }
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
}

// persist ticked item names, one per line, on every change
static void save_done(App* app) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    storage_common_mkdir(storage, EXT_PATH("apps_data"));
    storage_common_mkdir(storage, DATA_DIR);
    File* file = storage_file_alloc(storage);
    if(storage_file_open(file, DONE_FILE, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        for(uint16_t i = 0; i < app->item_count; i++) {
            if(app->items[i].done) {
                storage_file_write(file, app->items[i].name, strlen(app->items[i].name));
                storage_file_write(file, "\n", 1);
            }
        }
    }
    storage_file_close(file);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
}

static void draw_header(Canvas* canvas, const char* title) {
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 64, 2, AlignCenter, AlignTop, title);
    canvas_draw_line(canvas, 0, 13, 127, 13);
}

static void draw_callback(Canvas* canvas, void* ctx) {
    App* app = ctx;
    canvas_clear(canvas);
    char buf[64];
    switch(app->screen) {
    case ScreenMenu: {
        draw_header(canvas, "SHOPPING LIST");
        canvas_set_font(canvas, FontSecondary);
        if(app->load_error) {
            canvas_draw_str(canvas, 4, 23, "Cannot read SD card.");
        } else if(app->sample_created) {
            snprintf(buf, sizeof(buf), "Sample list created (%u)", app->item_count);
            canvas_draw_str(canvas, 4, 23, buf);
        } else {
            snprintf(buf, sizeof(buf), "%u items, %u done", app->item_count, count_done(app));
            canvas_draw_str(canvas, 4, 23, buf);
        }
        static const char* items[] = {"Open list", "Reset ticks", "How to edit list"};
        for(uint8_t i = 0; i < 3; i++) {
            uint8_t y = (uint8_t)(36 + i * 11);
            if(i == app->menu_sel) {
                canvas_draw_box(canvas, 2, y - 8, 124, 11);
                canvas_set_color(canvas, ColorWhite);
            }
            canvas_draw_str(canvas, 8, y, items[i]);
            canvas_set_color(canvas, ColorBlack);
        }
        break;
    }
    case ScreenList: {
        draw_header(canvas, "Shopping list");
        canvas_set_font(canvas, FontSecondary);
        if(app->item_count == 0) {
            canvas_draw_str(canvas, 4, 30, "List is empty.");
            canvas_draw_str(canvas, 4, 63, "Back: menu");
            break;
        }
        for(uint8_t row = 0; row < 4; row++) {
            uint16_t idx = (uint16_t)(app->top + row);
            if(idx >= app->item_count) break;
            uint8_t y = (uint8_t)(24 + row * 10);
            if(idx == app->sel) {
                canvas_draw_box(canvas, 2, y - 8, 124, 10);
                canvas_set_color(canvas, ColorWhite);
            }
            Item* item = &app->items[idx];
            char text[56];
            if(item->qty[0]) {
                snprintf(
                    text,
                    sizeof(text),
                    "[%c] %s x%s",
                    item->done ? 'x' : ' ',
                    item->name,
                    item->qty);
            } else {
                snprintf(text, sizeof(text), "[%c] %s", item->done ? 'x' : ' ', item->name);
            }
            // trim to the screen width so rows never run off the edge
            while(text[0] && canvas_string_width(canvas, text) > 114) {
                text[strlen(text) - 1] = '\0';
            }
            canvas_draw_str(canvas, 8, y, text);
            canvas_set_color(canvas, ColorBlack);
        }
        // footer in its own line below the rows, never overlapping
        canvas_draw_str(canvas, 4, 63, "OK: tick");
        snprintf(buf, sizeof(buf), "%u/%u done", count_done(app), app->item_count);
        canvas_draw_str_aligned(canvas, 126, 63, AlignRight, AlignBottom, buf);
        break;
    }
    case ScreenConfirmReset:
        draw_header(canvas, "Reset ticks");
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, 4, 28, "Untick every item?");
        snprintf(buf, sizeof(buf), "%u of %u are done.", count_done(app), app->item_count);
        canvas_draw_str(canvas, 4, 40, buf);
        canvas_draw_str(canvas, 4, 63, "OK: yes    Back: no");
        break;
    case ScreenHelp:
        draw_header(canvas, "How to edit list");
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, 4, 23, "Edit this file on PC:");
        canvas_draw_str(canvas, 4, 33, "apps_data/shopping_list/");
        canvas_draw_str(canvas, 4, 43, "list.txt");
        canvas_draw_str(canvas, 4, 53, "One per line:");
        canvas_draw_str(canvas, 4, 63, "Name|quantity");
        break;
    }
}

static void input_callback(InputEvent* event, void* ctx) {
    App* app = ctx;
    furi_message_queue_put(app->queue, event, FuriWaitForever);
}

static void list_move(App* app, int16_t delta) {
    if(app->item_count == 0) return;
    int32_t sel = (int32_t)app->sel + delta;
    if(sel < 0) sel = 0;
    if(sel > (int32_t)app->item_count - 1) sel = app->item_count - 1;
    app->sel = (uint16_t)sel;
    if(app->sel < app->top) app->top = app->sel;
    if(app->sel >= app->top + 4) app->top = (uint16_t)(app->sel - 3);
}

static void handle_input(App* app, InputEvent* e) {
    if(e->type != InputTypeShort && e->type != InputTypeRepeat) return;
    // actions fire on a short press only, so holding OK cannot
    // toggle a tick on and off again
    bool short_press = (e->type == InputTypeShort);
    switch(app->screen) {
    case ScreenMenu:
        if(e->key == InputKeyUp && app->menu_sel > 0) app->menu_sel--;
        if(e->key == InputKeyDown && app->menu_sel < 2) app->menu_sel++;
        if(e->key == InputKeyBack && short_press) app->running = false;
        if(e->key == InputKeyOk && short_press) {
            if(app->menu_sel == 0) {
                app->screen = ScreenList;
            } else if(app->menu_sel == 1) {
                app->screen = ScreenConfirmReset;
            } else {
                app->screen = ScreenHelp;
            }
        }
        break;
    case ScreenList:
        if(e->key == InputKeyUp) list_move(app, -1);
        if(e->key == InputKeyDown) list_move(app, 1);
        if(e->key == InputKeyLeft) list_move(app, -10);
        if(e->key == InputKeyRight) list_move(app, 10);
        if(e->key == InputKeyBack && short_press) app->screen = ScreenMenu;
        if(e->key == InputKeyOk && short_press && app->item_count > 0) {
            app->items[app->sel].done = !app->items[app->sel].done;
            save_done(app);
        }
        break;
    case ScreenConfirmReset:
        if(e->key == InputKeyOk && short_press) {
            for(uint16_t i = 0; i < app->item_count; i++)
                app->items[i].done = false;
            save_done(app);
            app->screen = ScreenMenu;
        }
        if(e->key == InputKeyBack && short_press) app->screen = ScreenMenu;
        break;
    case ScreenHelp:
        if((e->key == InputKeyBack || e->key == InputKeyOk) && short_press) {
            app->screen = ScreenMenu;
        }
        break;
    }
}

int32_t shopping_list_app(void* p) {
    UNUSED(p);
    App* app = malloc(sizeof(App));
    memset(app, 0, sizeof(App));
    app->screen = ScreenMenu;
    app->running = true;
    load_items(app);
    app->queue = furi_message_queue_alloc(8, sizeof(InputEvent));
    app->view_port = view_port_alloc();
    view_port_draw_callback_set(app->view_port, draw_callback, app);
    view_port_input_callback_set(app->view_port, input_callback, app);
    app->gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(app->gui, app->view_port, GuiLayerFullscreen);

    InputEvent event;
    while(app->running) {
        if(furi_message_queue_get(app->queue, &event, 100) == FuriStatusOk) {
            handle_input(app, &event);
            view_port_update(app->view_port);
        }
    }

    gui_remove_view_port(app->gui, app->view_port);
    furi_record_close(RECORD_GUI);
    view_port_free(app->view_port);
    furi_message_queue_free(app->queue);
    free(app);
    return 0;
}
