// SPDX-License-Identifier: GPL-3.0-only
// Phrase sets, a plugin: canned-message lists as files, one message a line, in
// /ext/apps_data/meshtastic/phrases (made with hiking, event and festival sets to start
// with). Pick one, see it, and OK makes it the radio's list.
#include "../src/mt_icons.h"
#include "../src/mt_plugin.h"
#include "../src/mt_view_header.h"

#include <gui/elements.h>
#include <storage/storage.h>

#define MT_PHRASES_DIR  APP_DATA_PATH("phrases")
#define MT_PHRASES_MAX  10
#define MT_PHRASES_NAME 24
#define MT_PHRASES_LIST 201 // what the radio keeps: 200 bytes

static const struct {
    const char* name;
    const char* text;
} mt_phrases_defaults[] = {
    {"hiking",
     "On my way\nAt the trailhead\nAt camp\nTaking a break\nNeed water\n"
     "Turning back\nAll good\nSlow down\nWait for me\nSummit!\n"},
    {"event",
     "Where are you?\nAt the stage\nAt the food court\nMeet at the gate\n"
     "Running late\nBe there in 10\nSave me a seat\nHeading home\nOK\nThanks!\n"},
    {"festival",
     "At the main stage\nMeet at camp\nLost in the crowd\nGetting food\nWater refill\n"
     "By the flags\nSet starts soon\nGoing to the tent\nPhone almost dead\nBack at camp\n"},
};

typedef struct {
    const MtPluginHost* host;
    View* view;
} MtPhrases;

typedef struct {
    uint8_t count;
    char names[MT_PHRASES_MAX][MT_PHRASES_NAME];
    uint8_t cursor;
    bool showing; // the set's messages, before OK sends them
    char list[MT_PHRASES_LIST]; // "a|b|c", as it goes to the radio
    uint8_t items;
    uint8_t top;
    bool sent;
} MtPhrasesModel;

static void mt_phrases_seed(Storage* storage) {
    if(storage_dir_exists(storage, MT_PHRASES_DIR)) return;
    storage_simply_mkdir(storage, MT_PHRASES_DIR);
    File* file = storage_file_alloc(storage);
    for(size_t i = 0; i < COUNT_OF(mt_phrases_defaults); i++) {
        FuriString* path =
            furi_string_alloc_printf(MT_PHRASES_DIR "/%s.txt", mt_phrases_defaults[i].name);
        if(storage_file_open(file, furi_string_get_cstr(path), FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
            storage_file_write(
                file, mt_phrases_defaults[i].text, strlen(mt_phrases_defaults[i].text));
        }
        storage_file_close(file);
        furi_string_free(path);
    }
    storage_file_free(file);
}

static void mt_phrases_list_dir(MtPhrasesModel* vm) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    mt_phrases_seed(storage);
    File* dir = storage_file_alloc(storage);
    vm->count = 0;
    if(storage_dir_open(dir, MT_PHRASES_DIR)) {
        FileInfo info;
        char name[64];
        while(vm->count < MT_PHRASES_MAX && storage_dir_read(dir, &info, name, sizeof(name))) {
            size_t len = strlen(name);
            if(info.flags & FSF_DIRECTORY || len < 5 || strcmp(name + len - 4, ".txt") != 0)
                continue;
            name[len - 4] = '\0';
            strlcpy(vm->names[vm->count++], name, MT_PHRASES_NAME);
        }
    }
    storage_dir_close(dir);
    storage_file_free(dir);
    furi_record_close(RECORD_STORAGE);
}

// A set's lines as the radio's list: "|" between them, as many as fit in 200 bytes.
static void mt_phrases_read(MtPhrasesModel* vm, const char* name) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    FuriString* path = furi_string_alloc_printf(MT_PHRASES_DIR "/%s.txt", name);
    size_t n = 0;
    vm->items = 0;
    if(storage_file_open(file, furi_string_get_cstr(path), FSAM_READ, FSOM_OPEN_EXISTING)) {
        char line[64];
        size_t k = 0;
        char c;
        bool more = true;
        while(more) {
            more = storage_file_read(file, &c, 1) == 1;
            if(more && c != '\n' && c != '\r') {
                if(k < sizeof(line) - 1 && c != '|') line[k++] = c;
                continue;
            }
            if(!k) continue;
            // the line, if it fits whole with its separator
            if(n + (n ? 1 : 0) + k < MT_PHRASES_LIST) {
                if(n) vm->list[n++] = '|';
                memcpy(vm->list + n, line, k);
                n += k;
                vm->items++;
            }
            k = 0;
        }
    }
    vm->list[n] = '\0';
    storage_file_close(file);
    storage_file_free(file);
    furi_string_free(path);
    furi_record_close(RECORD_STORAGE);
}

static void mt_phrases_draw(Canvas* canvas, void* _model) {
    MtPhrasesModel* vm = _model;
    char line[64];
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    if(!vm->showing) {
        mt_view_header_draw(canvas, "Phrase sets", NULL);
        if(!vm->count) {
            canvas_draw_str(canvas, 0, 26, "None in apps_data/");
            canvas_draw_str(canvas, 0, 36, "meshtastic/phrases");
            return;
        }
        uint8_t top = vm->cursor > 3 ? vm->cursor - 3 : 0;
        for(uint8_t row = 0; row < 4 && top + row < vm->count; row++) {
            int32_t y = 13 + row * 12;
            if(top + row == vm->cursor) {
                canvas_draw_box(canvas, 0, y, 128, 12);
                canvas_set_color(canvas, ColorWhite);
            }
            canvas_draw_str(canvas, 2, y + 9, vm->names[top + row]);
            canvas_set_color(canvas, ColorBlack);
        }
        return;
    }
    snprintf(line, sizeof(line), "%u", vm->items);
    mt_view_header_draw(canvas, vm->names[vm->cursor], line);
    // its messages, three at a time, Up and Down to scroll
    const char* p = vm->list;
    for(uint8_t i = 0; i < vm->top && *p; i++) {
        p = strchr(p, '|');
        p = p ? p + 1 : "";
    }
    for(uint8_t row = 0; row < 3 && *p; row++) {
        size_t k = strcspn(p, "|");
        if(k > sizeof(line) - 1) k = sizeof(line) - 1;
        memcpy(line, p, k);
        line[k] = '\0';
        canvas_draw_str(canvas, 0, 23 + row * 10, line);
        p += k;
        if(*p == '|') p++;
    }
    if(vm->sent) {
        canvas_draw_str(canvas, 0, 62, "On the radio now.");
    } else {
        elements_button_center(canvas, "Use");
    }
}

static bool mt_phrases_input(InputEvent* event, void* context) {
    MtPhrases* p = context;
    if(event->type != InputTypeShort && event->type != InputTypeRepeat) return false;
    bool handled = false;
    char* send = NULL;
    with_view_model(
        p->view,
        MtPhrasesModel * vm,
        {
            if(vm->showing) {
                if(event->key == InputKeyBack) {
                    vm->showing = false;
                    handled = true;
                } else if(event->key == InputKeyDown && vm->top + 3 < vm->items) {
                    vm->top++;
                    handled = true;
                } else if(event->key == InputKeyUp && vm->top) {
                    vm->top--;
                    handled = true;
                } else if(event->key == InputKeyOk && vm->items && !vm->sent) {
                    send = malloc(MT_PHRASES_LIST);
                    strlcpy(send, vm->list, MT_PHRASES_LIST);
                    vm->sent = true;
                    handled = true;
                }
            } else if(vm->count) {
                if(event->key == InputKeyUp || event->key == InputKeyDown) {
                    vm->cursor = event->key == InputKeyUp ?
                                     (vm->cursor + vm->count - 1) % vm->count :
                                     (vm->cursor + 1) % vm->count;
                    handled = true;
                } else if(event->key == InputKeyOk) {
                    mt_phrases_read(vm, vm->names[vm->cursor]);
                    vm->showing = true;
                    vm->sent = false;
                    vm->top = 0;
                    handled = true;
                }
            }
        },
        true);
    if(send) {
        p->host->set_canned(p->host->app, send);
        free(send);
    }
    return handled;
}

static void* mt_phrases_alloc(const MtPluginHost* host) {
    mt_icon_logo = host->logo;
    mt_icon_chirpy = host->chirpy;
    for(int part = 0; part < MtChirpyPartCount; part++) {
        mt_icon_chirpy_parts[part] = host->chirpy_parts[part];
    }
    MtPhrases* p = malloc(sizeof(MtPhrases));
    p->host = host;
    p->view = view_alloc();
    view_allocate_model(p->view, ViewModelTypeLocking, sizeof(MtPhrasesModel));
    with_view_model(
        p->view,
        MtPhrasesModel * vm,
        {
            memset(vm, 0, sizeof(MtPhrasesModel));
            mt_phrases_list_dir(vm);
        },
        true);
    view_set_context(p->view, p);
    view_set_draw_callback(p->view, mt_phrases_draw);
    view_set_input_callback(p->view, mt_phrases_input);
    return p;
}

static View* mt_phrases_view(void* context) {
    return ((MtPhrases*)context)->view;
}

static void mt_phrases_free(void* context) {
    MtPhrases* p = context;
    view_free(p->view);
    free(p);
}

static const MtPluginApi mt_phrases_api = {
    .alloc = mt_phrases_alloc,
    .get_view = mt_phrases_view,
    .free = mt_phrases_free,
    .tick = NULL,
};

MT_PLUGIN_DEFINE(mt_plugin_phrases_ep, mt_phrases_api)
