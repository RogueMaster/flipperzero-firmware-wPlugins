#include <furi.h>
#include <gui/gui.h>
#include <input/input.h>
#include <storage/storage.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

#define MAX_LISTS     16
#define MAX_ITEMS     400
#define LIST_NAME_LEN 28
#define ITEM_NAME_LEN 36
#define DATA_DIR      EXT_PATH("apps_data/checklists")
#define LISTS_FILE    EXT_PATH("apps_data/checklists/lists.txt")
#define DONE_FILE     EXT_PATH("apps_data/checklists/done.txt")

typedef enum {
    ScreenChoose,
    ScreenItems,
    ScreenHelp,
    ScreenConfirmReset,
} Screen;

typedef struct {
    char name[LIST_NAME_LEN];
    uint16_t start; // index of first item
    uint16_t count;
} Checklist;

typedef struct {
    char name[ITEM_NAME_LEN];
    uint8_t list;
    bool done;
} Item;

typedef struct {
    Gui* gui;
    ViewPort* view_port;
    FuriMessageQueue* queue;
    Screen screen;
    bool running;
    Checklist lists[MAX_LISTS];
    uint8_t list_count;
    Item items[MAX_ITEMS];
    uint16_t item_count;
    int8_t parse_list; // list currently being filled while loading
    uint16_t choose_sel; // 0..list_count, last entry is "How to edit lists"
    uint16_t choose_top;
    uint8_t cur_list;
    uint16_t sel; // index within current list
    uint16_t top;
    bool sample_created;
    bool load_error;
} App;

static const char* SAMPLE = "# Checklists - one list per [section], one item per line.\n"
                            "# Edit this file on your PC. Lines starting with # are ignored.\n"
                            "\n"
                            "[Suitcase]\n"
                            "Passport\n"
                            "Phone charger\n"
                            "Toothbrush\n"
                            "Change of clothes\n"
                            "Medicines\n"
                            "Sunglasses\n"
                            "\n"
                            "[Work bag]\n"
                            "Laptop\n"
                            "Notebook and pen\n"
                            "Keys\n"
                            "Water bottle\n"
                            "Lunch box\n";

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
    // '|' is the separator in done.txt, keep names free of it
    for(size_t i = 0; dst[i]; i++) {
        if(dst[i] == '|') dst[i] = '/';
    }
}

typedef void (*LineHandler)(App* app, char* line, size_t len);

// stream a file line by line: no big buffer in the app heap
static void read_lines(File* file, App* app, LineHandler handler) {
    char chunk[256];
    char line[160];
    size_t line_len = 0;
    bool line_overflow = false;
    size_t read;
    while((read = storage_file_read(file, chunk, sizeof(chunk))) > 0) {
        for(size_t i = 0; i < read; i++) {
            char c = chunk[i];
            if(c == '\n') {
                if(!line_overflow) handler(app, line, line_len);
                line_len = 0;
                line_overflow = false;
            } else if(line_len < sizeof(line)) {
                line[line_len++] = c;
            } else {
                line_overflow = true;
            }
        }
    }
    if(line_len > 0 && !line_overflow) handler(app, line, line_len);
}

static void parse_lists_line(App* app, char* line, size_t len) {
    size_t off = 0;
    while(off < len && (line[off] == ' ' || line[off] == '\t'))
        off++;
    if(off >= len || line[off] == '#' || line[off] == '\r') return;
    if(line[off] == '[') {
        // section header: [List name]
        size_t end = off + 1;
        while(end < len && line[end] != ']')
            end++;
        if(app->list_count >= MAX_LISTS) {
            app->parse_list = -1;
            return;
        }
        Checklist* list = &app->lists[app->list_count];
        copy_trimmed(list->name, LIST_NAME_LEN, line + off + 1, end - (off + 1));
        if(list->name[0] == '\0')
            snprintf(list->name, LIST_NAME_LEN, "List %u", app->list_count + 1);
        list->start = app->item_count;
        list->count = 0;
        app->parse_list = (int8_t)app->list_count;
        app->list_count++;
        return;
    }
    if(app->parse_list < 0) {
        // items before any [section] go into an implicit list
        if(app->list_count >= MAX_LISTS) return;
        Checklist* list = &app->lists[app->list_count];
        snprintf(list->name, LIST_NAME_LEN, "Checklist");
        list->start = app->item_count;
        list->count = 0;
        app->parse_list = (int8_t)app->list_count;
        app->list_count++;
    }
    if(app->item_count >= MAX_ITEMS) return;
    Item* item = &app->items[app->item_count];
    copy_trimmed(item->name, ITEM_NAME_LEN, line + off, len - off);
    if(item->name[0] == '\0') return;
    item->list = (uint8_t)app->parse_list;
    item->done = false;
    app->item_count++;
    app->lists[app->parse_list].count++;
}

static void parse_done_line(App* app, char* line, size_t len) {
    // format: ListName|ItemName
    size_t sep = 0;
    while(sep < len && line[sep] != '|')
        sep++;
    if(sep >= len) return;
    char list_name[LIST_NAME_LEN];
    char item_name[ITEM_NAME_LEN];
    copy_trimmed(list_name, sizeof(list_name), line, sep);
    copy_trimmed(item_name, sizeof(item_name), line + sep + 1, len - sep - 1);
    for(uint16_t i = 0; i < app->item_count; i++) {
        if(strcmp(app->lists[app->items[i].list].name, list_name) == 0 &&
           strcmp(app->items[i].name, item_name) == 0) {
            app->items[i].done = true;
            return;
        }
    }
}

static void save_done(App* app) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    storage_common_mkdir(storage, EXT_PATH("apps_data"));
    storage_common_mkdir(storage, DATA_DIR);
    File* file = storage_file_alloc(storage);
    if(storage_file_open(file, DONE_FILE, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        char buf[LIST_NAME_LEN + ITEM_NAME_LEN + 2];
        for(uint16_t i = 0; i < app->item_count; i++) {
            if(!app->items[i].done) continue;
            int n = snprintf(
                buf,
                sizeof(buf),
                "%s|%s\n",
                app->lists[app->items[i].list].name,
                app->items[i].name);
            if(n > 0) storage_file_write(file, buf, (size_t)n);
        }
    }
    storage_file_close(file);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
}

static void load_data(App* app) {
    app->load_error = false;
    app->sample_created = false;
    app->list_count = 0;
    app->item_count = 0;
    app->parse_list = -1;
    Storage* storage = furi_record_open(RECORD_STORAGE);
    storage_common_mkdir(storage, EXT_PATH("apps_data"));
    storage_common_mkdir(storage, DATA_DIR);

    File* file = storage_file_alloc(storage);
    if(!storage_file_open(file, LISTS_FILE, FSAM_READ, FSOM_OPEN_EXISTING)) {
        storage_file_close(file);
        // first run: create an editable sample file
        if(storage_file_open(file, LISTS_FILE, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
            storage_file_write(file, SAMPLE, strlen(SAMPLE));
            storage_file_close(file);
            app->sample_created = true;
        } else {
            storage_file_close(file);
            app->load_error = true;
        }
        if(!storage_file_open(file, LISTS_FILE, FSAM_READ, FSOM_OPEN_EXISTING)) {
            storage_file_close(file);
            storage_file_free(file);
            furi_record_close(RECORD_STORAGE);
            app->load_error = true;
            return;
        }
    }
    read_lines(file, app, parse_lists_line);
    storage_file_close(file);

    // restore ticks, if a done.txt exists
    if(storage_file_open(file, DONE_FILE, FSAM_READ, FSOM_OPEN_EXISTING)) {
        read_lines(file, app, parse_done_line);
        storage_file_close(file);
    }
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
}

static uint16_t list_done_count(App* app, uint8_t list_idx) {
    Checklist* list = &app->lists[list_idx];
    uint16_t done = 0;
    for(uint16_t i = 0; i < list->count; i++) {
        if(app->items[list->start + i].done) done++;
    }
    return done;
}

static void draw_header(Canvas* canvas, const char* title) {
    canvas_set_font(canvas, FontPrimary);
    char buf[40];
    snprintf(buf, sizeof(buf), "%s", title);
    while(buf[0] && canvas_string_width(canvas, buf) > 120) {
        buf[strlen(buf) - 1] = '\0';
    }
    canvas_draw_str_aligned(canvas, 64, 2, AlignCenter, AlignTop, buf);
    canvas_draw_line(canvas, 0, 13, 127, 13);
}

// trim text in place to a pixel width in the current font
static void trim_to_width(Canvas* canvas, char* text, uint8_t max_width) {
    while(text[0] && canvas_string_width(canvas, text) > max_width) {
        text[strlen(text) - 1] = '\0';
    }
}

static void draw_callback(Canvas* canvas, void* ctx) {
    App* app = ctx;
    canvas_clear(canvas);
    char buf[64];
    switch(app->screen) {
    case ScreenChoose: {
        draw_header(canvas, "CHECKLISTS");
        canvas_set_font(canvas, FontSecondary);
        if(app->load_error) {
            canvas_draw_str(canvas, 4, 30, "Cannot read SD card.");
            break;
        }
        uint16_t entries = (uint16_t)(app->list_count + 1); // + "How to edit lists"
        for(uint8_t row = 0; row < 4; row++) {
            uint16_t idx = (uint16_t)(app->choose_top + row);
            if(idx >= entries) break;
            uint8_t y = (uint8_t)(24 + row * 10);
            if(idx == app->choose_sel) {
                canvas_draw_box(canvas, 2, y - 8, 124, 10);
                canvas_set_color(canvas, ColorWhite);
            }
            if(idx < app->list_count) {
                char name[LIST_NAME_LEN];
                snprintf(name, sizeof(name), "%s", app->lists[idx].name);
                trim_to_width(canvas, name, 92);
                canvas_draw_str(canvas, 8, y, name);
                snprintf(
                    buf,
                    sizeof(buf),
                    "%u/%u",
                    list_done_count(app, (uint8_t)idx),
                    app->lists[idx].count);
                canvas_draw_str_aligned(canvas, 124, y, AlignRight, AlignBottom, buf);
            } else {
                canvas_draw_str(canvas, 8, y, "How to edit lists");
            }
            canvas_set_color(canvas, ColorBlack);
        }
        if(app->sample_created) {
            canvas_draw_str_aligned(
                canvas, 64, 63, AlignCenter, AlignBottom, "Sample lists created on SD");
        } else {
            snprintf(buf, sizeof(buf), "%u lists", app->list_count);
            canvas_draw_str_aligned(canvas, 126, 63, AlignRight, AlignBottom, buf);
        }
        break;
    }
    case ScreenItems: {
        Checklist* list = &app->lists[app->cur_list];
        draw_header(canvas, list->name);
        canvas_set_font(canvas, FontSecondary);
        if(list->count == 0) {
            canvas_draw_str(canvas, 4, 30, "No items in this list.");
            canvas_draw_str_aligned(canvas, 4, 63, AlignLeft, AlignBottom, "Back: lists");
            break;
        }
        for(uint8_t row = 0; row < 4; row++) {
            uint16_t idx = (uint16_t)(app->top + row);
            if(idx >= list->count) break;
            Item* item = &app->items[list->start + idx];
            uint8_t y = (uint8_t)(24 + row * 10);
            if(idx == app->sel) {
                canvas_draw_box(canvas, 2, y - 8, 124, 10);
                canvas_set_color(canvas, ColorWhite);
            }
            snprintf(buf, sizeof(buf), "[%c] %s", item->done ? 'x' : ' ', item->name);
            trim_to_width(canvas, buf, 114);
            canvas_draw_str(canvas, 8, y, buf);
            canvas_set_color(canvas, ColorBlack);
        }
        // footer in its own line below the rows
        snprintf(buf, sizeof(buf), "%u/%u done", list_done_count(app, app->cur_list), list->count);
        canvas_draw_str_aligned(canvas, 4, 63, AlignLeft, AlignBottom, buf);
        canvas_draw_str_aligned(canvas, 126, 63, AlignRight, AlignBottom, "hold <: reset");
        break;
    }
    case ScreenConfirmReset: {
        draw_header(canvas, "Reset list?");
        canvas_set_font(canvas, FontSecondary);
        char name[LIST_NAME_LEN];
        snprintf(name, sizeof(name), "%s", app->lists[app->cur_list].name);
        trim_to_width(canvas, name, 114);
        canvas_draw_str(canvas, 4, 30, "Clear all ticks in:");
        canvas_draw_str(canvas, 4, 42, name);
        canvas_draw_str_aligned(canvas, 64, 63, AlignCenter, AlignBottom, "OK: yes    Back: no");
        break;
    }
    case ScreenHelp:
        draw_header(canvas, "How to edit lists");
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, 4, 23, "Edit this file on PC:");
        canvas_draw_str(canvas, 4, 33, "apps_data/checklists/");
        canvas_draw_str(canvas, 4, 43, "lists.txt");
        canvas_draw_str(canvas, 4, 53, "[List name] then items,");
        canvas_draw_str(canvas, 4, 63, "one item per line.");
        break;
    }
}

static void input_callback(InputEvent* event, void* ctx) {
    App* app = ctx;
    furi_message_queue_put(app->queue, event, FuriWaitForever);
}

static void move_sel(uint16_t* sel, uint16_t* top, uint16_t count, int16_t delta) {
    if(count == 0) return;
    int32_t next = (int32_t)*sel + delta;
    if(next < 0) next = 0;
    if(next > (int32_t)count - 1) next = count - 1;
    *sel = (uint16_t)next;
    if(*sel < *top) *top = *sel;
    if(*sel >= *top + 4) *top = (uint16_t)(*sel - 3);
}

static void handle_input(App* app, InputEvent* e) {
    // long-press Left inside a list asks to reset its ticks
    if(e->type == InputTypeLong && app->screen == ScreenItems && e->key == InputKeyLeft) {
        app->screen = ScreenConfirmReset;
        return;
    }
    if(e->type != InputTypeShort && e->type != InputTypeRepeat) return;
    switch(app->screen) {
    case ScreenChoose: {
        uint16_t entries = (uint16_t)(app->list_count + 1);
        if(e->key == InputKeyUp) move_sel(&app->choose_sel, &app->choose_top, entries, -1);
        if(e->key == InputKeyDown) move_sel(&app->choose_sel, &app->choose_top, entries, 1);
        if(e->key == InputKeyBack) app->running = false;
        if(e->key == InputKeyOk && e->type == InputTypeShort) {
            if(app->choose_sel < app->list_count) {
                app->cur_list = (uint8_t)app->choose_sel;
                app->sel = 0;
                app->top = 0;
                app->screen = ScreenItems;
            } else {
                app->screen = ScreenHelp;
            }
        }
        break;
    }
    case ScreenItems: {
        Checklist* list = &app->lists[app->cur_list];
        if(e->key == InputKeyUp) move_sel(&app->sel, &app->top, list->count, -1);
        if(e->key == InputKeyDown) move_sel(&app->sel, &app->top, list->count, 1);
        if(e->key == InputKeyLeft) move_sel(&app->sel, &app->top, list->count, -10);
        if(e->key == InputKeyRight) move_sel(&app->sel, &app->top, list->count, 10);
        if(e->key == InputKeyBack) app->screen = ScreenChoose;
        if(e->key == InputKeyOk && e->type == InputTypeShort && list->count > 0) {
            Item* item = &app->items[list->start + app->sel];
            item->done = !item->done;
            save_done(app);
        }
        break;
    }
    case ScreenConfirmReset:
        if(e->key == InputKeyOk && e->type == InputTypeShort) {
            Checklist* list = &app->lists[app->cur_list];
            for(uint16_t i = 0; i < list->count; i++) {
                app->items[list->start + i].done = false;
            }
            save_done(app);
            app->screen = ScreenItems;
        }
        if(e->key == InputKeyBack) app->screen = ScreenItems;
        break;
    case ScreenHelp:
        if(e->key == InputKeyBack || e->key == InputKeyOk) app->screen = ScreenChoose;
        break;
    }
}

int32_t checklists_app(void* p) {
    UNUSED(p);
    App* app = malloc(sizeof(App));
    memset(app, 0, sizeof(App));
    app->screen = ScreenChoose;
    app->running = true;
    load_data(app);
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
