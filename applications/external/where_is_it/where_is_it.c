#include <furi.h>
#include <gui/gui.h>
#include <input/input.h>
#include <storage/storage.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

#define MAX_ITEMS 1000
#define NAME_LEN  36
#define LOC_LEN   44
#define DATA_DIR  EXT_PATH("apps_data/where_is_it")
#define DATA_FILE EXT_PATH("apps_data/where_is_it/items.txt")

typedef enum {
    ScreenMenu,
    ScreenList,
    ScreenLetter,
    ScreenDetail,
    ScreenHelp,
} Screen;

typedef struct {
    char name[NAME_LEN];
    char loc[LOC_LEN];
} Item;

typedef struct {
    Gui* gui;
    ViewPort* view_port;
    FuriMessageQueue* queue;
    Screen screen;
    Screen list_return;
    bool running;
    uint8_t menu_sel;
    Item items[MAX_ITEMS];
    uint16_t item_count;
    uint16_t filtered[MAX_ITEMS];
    uint16_t filtered_count;
    uint16_t sel;
    uint16_t top;
    char letter;
    bool sample_created;
    bool load_error;
} App;

static const char* SAMPLE = "# Where Is It? - one item per line: Name|Location\n"
                            "# Edit this file on your PC. Lines starting with # are ignored.\n"
                            "Passport|Desk, top drawer\n"
                            "Spare keys|Kitchen, blue box\n"
                            "USB cables|Box 3, garage shelf\n"
                            "Batteries AA|Hallway cabinet\n"
                            "Winter gloves|Wardrobe, left side\n"
                            "Cloudpunk (DVD)|DVD-004, slot 12\n"
                            "Screwdriver set|Toolbox, red case\n"
                            "First aid kit|Bathroom cabinet\n";

static char lower_char(char c) {
    if(c >= 'A' && c <= 'Z') return (char)(c - 'A' + 'a');
    return c;
}

static int compare_names(const char* a, const char* b) {
    for(size_t i = 0;; i++) {
        char ca = lower_char(a[i]);
        char cb = lower_char(b[i]);
        if(ca != cb) return (int)(unsigned char)ca - (int)(unsigned char)cb;
        if(ca == '\0') return 0;
    }
}

// qsort is disabled in the Flipper API, so sort by insertion
static void sort_items(Item* items, uint16_t count) {
    for(uint16_t i = 1; i < count; i++) {
        Item tmp = items[i];
        int32_t j = (int32_t)i - 1;
        while(j >= 0 && compare_names(items[j].name, tmp.name) > 0) {
            items[j + 1] = items[j];
            j--;
        }
        items[j + 1] = tmp;
    }
}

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

static void parse_line(App* app, char* line, size_t len) {
    if(app->item_count >= MAX_ITEMS) return;
    size_t off = 0;
    while(off < len && (line[off] == ' ' || line[off] == '\t'))
        off++;
    if(off >= len || line[off] == '#' || line[off] == '\r') return;
    // find separator: | preferred, then ; then ,
    char* sep = NULL;
    const char seps[] = {'|', ';', ','};
    for(size_t s = 0; s < sizeof(seps) && !sep; s++) {
        for(size_t i = off; i < len; i++) {
            if(line[i] == seps[s]) {
                sep = line + i;
                break;
            }
        }
    }
    Item* item = &app->items[app->item_count];
    if(sep) {
        copy_trimmed(item->name, NAME_LEN, line + off, (size_t)(sep - (line + off)));
        copy_trimmed(item->loc, LOC_LEN, sep + 1, len - (size_t)(sep + 1 - line));
    } else {
        copy_trimmed(item->name, NAME_LEN, line + off, len - off);
        snprintf(item->loc, LOC_LEN, "-");
    }
    if(item->name[0] == '\0') return;
    if(item->loc[0] == '\0') snprintf(item->loc, LOC_LEN, "-");
    app->item_count++;
}

static void load_items(App* app) {
    app->load_error = false;
    app->sample_created = false;
    Storage* storage = furi_record_open(RECORD_STORAGE);
    storage_common_mkdir(storage, EXT_PATH("apps_data"));
    storage_common_mkdir(storage, DATA_DIR);

    File* file = storage_file_alloc(storage);
    if(!storage_file_open(file, DATA_FILE, FSAM_READ, FSOM_OPEN_EXISTING)) {
        storage_file_close(file);
        // first run: create an editable sample list
        if(storage_file_open(file, DATA_FILE, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
            storage_file_write(file, SAMPLE, strlen(SAMPLE));
            storage_file_close(file);
            app->sample_created = true;
        } else {
            storage_file_close(file);
            app->load_error = true;
        }
        if(!storage_file_open(file, DATA_FILE, FSAM_READ, FSOM_OPEN_EXISTING)) {
            storage_file_close(file);
            storage_file_free(file);
            furi_record_close(RECORD_STORAGE);
            app->load_error = true;
            app->item_count = 0;
            return;
        }
    }

    // stream the file line by line: no big buffer, so the item
    // array can hold up to MAX_ITEMS entries within the app heap
    app->item_count = 0;
    char chunk[256];
    char line[160];
    size_t line_len = 0;
    bool line_overflow = false;
    size_t read;
    while((read = storage_file_read(file, chunk, sizeof(chunk))) > 0) {
        for(size_t i = 0; i < read; i++) {
            char c = chunk[i];
            if(c == '\n') {
                if(!line_overflow) parse_line(app, line, line_len);
                line_len = 0;
                line_overflow = false;
            } else if(line_len < sizeof(line)) {
                line[line_len++] = c;
            } else {
                line_overflow = true;
            }
        }
        if(app->item_count >= MAX_ITEMS) break;
    }
    if(line_len > 0 && !line_overflow) parse_line(app, line, line_len);
    storage_file_close(file);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);

    sort_items(app->items, app->item_count);
}

static void build_filter_all(App* app) {
    app->filtered_count = app->item_count;
    for(uint16_t i = 0; i < app->item_count; i++)
        app->filtered[i] = i;
    app->sel = 0;
    app->top = 0;
}

static uint16_t count_letter(App* app, char letter) {
    uint16_t count = 0;
    for(uint16_t i = 0; i < app->item_count; i++) {
        if(lower_char(app->items[i].name[0]) == lower_char(letter)) count++;
    }
    return count;
}

static void build_filter_letter(App* app) {
    app->filtered_count = 0;
    for(uint16_t i = 0; i < app->item_count; i++) {
        if(lower_char(app->items[i].name[0]) == lower_char(app->letter)) {
            app->filtered[app->filtered_count++] = i;
        }
    }
    app->sel = 0;
    app->top = 0;
}

static void draw_header(Canvas* canvas, const char* title) {
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 64, 2, AlignCenter, AlignTop, title);
    canvas_draw_line(canvas, 0, 13, 127, 13);
}

// simple word wrap; returns y after the last line
static uint8_t draw_wrapped(
    Canvas* canvas,
    const char* text,
    uint8_t x,
    uint8_t y,
    uint8_t chars_per_line,
    uint8_t line_h,
    uint8_t max_lines) {
    char line[48];
    const char* p = text;
    for(uint8_t l = 0; l < max_lines && *p; l++) {
        size_t len = strlen(p);
        size_t take = len;
        if(take > chars_per_line) {
            take = chars_per_line;
            // back up to a space if possible
            size_t cut = take;
            while(cut > 0 && p[cut] != ' ')
                cut--;
            if(cut > chars_per_line / 2) take = cut;
        }
        if(take >= sizeof(line)) take = sizeof(line) - 1;
        memcpy(line, p, take);
        line[take] = '\0';
        canvas_draw_str(canvas, x, y, line);
        y = (uint8_t)(y + line_h);
        p += take;
        while(*p == ' ')
            p++;
    }
    return y;
}

static void draw_callback(Canvas* canvas, void* ctx) {
    App* app = ctx;
    canvas_clear(canvas);
    char buf[64];
    switch(app->screen) {
    case ScreenMenu: {
        draw_header(canvas, "WHERE IS IT?");
        canvas_set_font(canvas, FontSecondary);
        if(app->load_error) {
            canvas_draw_str(canvas, 4, 23, "Cannot read SD card.");
        } else if(app->sample_created) {
            snprintf(buf, sizeof(buf), "Sample list created (%u)", app->item_count);
            canvas_draw_str(canvas, 4, 23, buf);
        } else {
            snprintf(buf, sizeof(buf), "%u items in your list", app->item_count);
            canvas_draw_str(canvas, 4, 23, buf);
        }
        static const char* items[] = {"Browse all", "Search by letter", "How to edit list"};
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
        if(app->list_return == ScreenLetter) {
            snprintf(buf, sizeof(buf), "Letter %c (%u)", app->letter, app->filtered_count);
        } else {
            snprintf(buf, sizeof(buf), "All items (%u)", app->filtered_count);
        }
        draw_header(canvas, buf);
        canvas_set_font(canvas, FontSecondary);
        if(app->filtered_count == 0) {
            canvas_draw_str(canvas, 4, 30, "No items found.");
            canvas_draw_str(canvas, 4, 62, "Back: menu");
            break;
        }
        for(uint8_t row = 0; row < 4; row++) {
            uint16_t idx = (uint16_t)(app->top + row);
            if(idx >= app->filtered_count) break;
            uint8_t y = (uint8_t)(24 + row * 10);
            if(idx == app->sel) {
                canvas_draw_box(canvas, 2, y - 8, 124, 10);
                canvas_set_color(canvas, ColorWhite);
            }
            char name[24];
            snprintf(name, sizeof(name), "%s", app->items[app->filtered[idx]].name);
            // trim to the screen width so rows never run under the counter
            while(name[0] && canvas_string_width(canvas, name) > 114) {
                name[strlen(name) - 1] = '\0';
            }
            canvas_draw_str(canvas, 8, y, name);
            canvas_set_color(canvas, ColorBlack);
        }
        // position indicator, in its own footer line below the rows
        snprintf(buf, sizeof(buf), "%u/%u", app->sel + 1, app->filtered_count);
        canvas_draw_str_aligned(canvas, 126, 63, AlignRight, AlignBottom, buf);
        break;
    }
    case ScreenLetter: {
        draw_header(canvas, "Search by letter");
        // FontBigNumbers has digits only, so the letter needs FontKeyboard
        canvas_set_font(canvas, FontKeyboard);
        char letter_str[2] = {app->letter, '\0'};
        canvas_draw_str_aligned(canvas, 64, 18, AlignCenter, AlignTop, letter_str);
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, 30, 26, AlignCenter, AlignCenter, "<");
        canvas_draw_str_aligned(canvas, 98, 26, AlignCenter, AlignCenter, ">");
        snprintf(buf, sizeof(buf), "%u items", count_letter(app, app->letter));
        canvas_draw_str_aligned(canvas, 64, 44, AlignCenter, AlignTop, buf);
        canvas_draw_str_aligned(canvas, 64, 63, AlignCenter, AlignBottom, "< > letter   OK: show");
        break;
    }
    case ScreenDetail: {
        Item* item = &app->items[app->filtered[app->sel]];
        draw_header(canvas, "Found it!");
        canvas_set_font(canvas, FontSecondary);
        uint8_t y = draw_wrapped(canvas, item->name, 4, 22, 21, 9, 2);
        canvas_draw_str(canvas, 4, (uint8_t)(y + 1), "Location:");
        canvas_set_font(canvas, FontPrimary);
        // up to two location lines, ending above the screen edge;
        // no footer here, it used to overlap the location text
        draw_wrapped(canvas, item->loc, 4, (uint8_t)(y + 13), 17, 10, 2);
        break;
    }
    case ScreenHelp:
        draw_header(canvas, "How to edit list");
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, 4, 23, "Edit this file on PC:");
        canvas_draw_str(canvas, 4, 33, "apps_data/where_is_it/");
        canvas_draw_str(canvas, 4, 43, "items.txt");
        canvas_draw_str(canvas, 4, 53, "One per line:");
        canvas_draw_str(canvas, 4, 62, "Name|Location");
        break;
    }
}

static void input_callback(InputEvent* event, void* ctx) {
    App* app = ctx;
    furi_message_queue_put(app->queue, event, FuriWaitForever);
}

static void list_move(App* app, int16_t delta) {
    if(app->filtered_count == 0) return;
    int32_t sel = (int32_t)app->sel + delta;
    if(sel < 0) sel = 0;
    if(sel > (int32_t)app->filtered_count - 1) sel = app->filtered_count - 1;
    app->sel = (uint16_t)sel;
    if(app->sel < app->top) app->top = app->sel;
    if(app->sel >= app->top + 4) app->top = (uint16_t)(app->sel - 3);
}

static void handle_input(App* app, InputEvent* e) {
    if(e->type != InputTypeShort && e->type != InputTypeRepeat) return;
    switch(app->screen) {
    case ScreenMenu:
        if(e->key == InputKeyUp && app->menu_sel > 0) app->menu_sel--;
        if(e->key == InputKeyDown && app->menu_sel < 2) app->menu_sel++;
        if(e->key == InputKeyBack) app->running = false;
        if(e->key == InputKeyOk) {
            if(app->menu_sel == 0) {
                build_filter_all(app);
                app->list_return = ScreenMenu;
                app->screen = ScreenList;
            } else if(app->menu_sel == 1) {
                app->screen = ScreenLetter;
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
        if(e->key == InputKeyBack) app->screen = app->list_return;
        if(e->key == InputKeyOk && app->filtered_count > 0) app->screen = ScreenDetail;
        break;
    case ScreenLetter:
        if(e->key == InputKeyLeft || e->key == InputKeyUp) {
            app->letter = (app->letter == 'A') ? 'Z' : (char)(app->letter - 1);
        }
        if(e->key == InputKeyRight || e->key == InputKeyDown) {
            app->letter = (app->letter == 'Z') ? 'A' : (char)(app->letter + 1);
        }
        if(e->key == InputKeyBack) app->screen = ScreenMenu;
        if(e->key == InputKeyOk) {
            build_filter_letter(app);
            app->list_return = ScreenLetter;
            app->screen = ScreenList;
        }
        break;
    case ScreenDetail:
        if(e->key == InputKeyBack || e->key == InputKeyOk) app->screen = ScreenList;
        break;
    case ScreenHelp:
        if(e->key == InputKeyBack || e->key == InputKeyOk) app->screen = ScreenMenu;
        break;
    }
}

int32_t where_is_it_app(void* p) {
    UNUSED(p);
    App* app = malloc(sizeof(App));
    memset(app, 0, sizeof(App));
    app->screen = ScreenMenu;
    app->list_return = ScreenMenu;
    app->running = true;
    app->letter = 'A';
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
