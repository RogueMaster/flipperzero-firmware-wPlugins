#include "scout_text.h"
#include "scout_draw.h"

#include <furi.h>
#include <gui/elements.h>

#define SCOUT_TEXT_X        (2)
#define SCOUT_TEXT_WIDTH    (120) // leaves room for the scrollbar
#define SCOUT_TEXT_BASELINE (24)
#define SCOUT_TEXT_PITCH    (10)
#define SCOUT_TEXT_VISIBLE  (4)
#define SCOUT_TEXT_LINE_MAX (48)

struct ScoutText {
    View* view;
};

typedef struct {
    char title[24];
    char info[SCOUT_TEXT_INFO_MAX];
    FuriString* body;
    uint16_t offset; // first line shown
    uint16_t lines; // counted by the last draw, which is the only place a font is at hand
} ScoutTextModel;

// The next line of text that fits: broken after the last whole word, or inside a word too long
// for a line. Returns its length and sets *next to where the line after it starts.
static size_t scout_text_wrap(Canvas* canvas, const char* text, const char** next) {
    size_t width = 0;
    size_t len = 0;
    size_t word_end = 0;
    while(text[len] && text[len] != '\n') {
        width += canvas_glyph_width(canvas, (uint8_t)text[len]);
        if(width > SCOUT_TEXT_WIDTH || len == SCOUT_TEXT_LINE_MAX) break;
        len++;
        if(text[len] == ' ' || text[len] == '\0' || text[len] == '\n') word_end = len;
    }

    if(text[len] == '\0' || text[len] == '\n') {
        *next = text + len + (text[len] == '\n');
        return len;
    }
    if(word_end) {
        const char* rest = text + word_end;
        while(*rest == ' ')
            rest++;
        // The break already ends this line, so a newline right after it adds no empty one
        if(*rest == '\n') rest++;
        *next = rest;
        return word_end;
    }
    if(!len) len = 1; // a glyph wider than the line still has to move on
    *next = text + len;
    return len;
}

static void scout_text_draw(Canvas* canvas, void* data) {
    ScoutTextModel* model = data;
    canvas_clear(canvas);
    scout_draw_header_info(canvas, model->title, model->info);
    canvas_set_font(canvas, FontSecondary);

    char line[SCOUT_TEXT_LINE_MAX + 1];
    uint16_t index = 0;
    for(const char* text = furi_string_get_cstr(model->body); *text; index++) {
        const char* next;
        const size_t len = scout_text_wrap(canvas, text, &next);
        if(index >= model->offset && index < model->offset + SCOUT_TEXT_VISIBLE) {
            memcpy(line, text, len);
            line[len] = '\0';
            const int32_t row = index - model->offset;
            canvas_draw_str(
                canvas, SCOUT_TEXT_X, SCOUT_TEXT_BASELINE + row * SCOUT_TEXT_PITCH, line);
        }
        text = next;
    }
    model->lines = index;

    if(model->lines > SCOUT_TEXT_VISIBLE) {
        elements_scrollbar_pos(
            canvas,
            128,
            SCOUT_HEADER_BOTTOM + 2,
            64 - SCOUT_HEADER_BOTTOM - 2,
            model->offset,
            model->lines - SCOUT_TEXT_VISIBLE + 1);
    }
}

static bool scout_text_input(InputEvent* event, void* context) {
    ScoutText* text = context;
    if(event->type != InputTypeShort && event->type != InputTypeRepeat) return false;
    if(event->key != InputKeyUp && event->key != InputKeyDown) return false;

    // A held key at either end changes nothing, so it must not redraw
    bool moved = false;
    with_view_model(
        text->view,
        ScoutTextModel * model,
        {
            if(event->key == InputKeyUp && model->offset) {
                model->offset--;
                moved = true;
            } else if(event->key == InputKeyDown && model->offset + SCOUT_TEXT_VISIBLE < model->lines) {
                model->offset++;
                moved = true;
            }
        },
        moved);
    return true;
}

ScoutText* scout_text_alloc(void) {
    ScoutText* text = malloc(sizeof(ScoutText));
    text->view = view_alloc();
    view_allocate_model(text->view, ViewModelTypeLocking, sizeof(ScoutTextModel));
    view_set_context(text->view, text);
    view_set_draw_callback(text->view, scout_text_draw);
    view_set_input_callback(text->view, scout_text_input);
    with_view_model(
        text->view, ScoutTextModel * model, { model->body = furi_string_alloc(); }, false);
    return text;
}

void scout_text_free(ScoutText* text) {
    furi_check(text);
    with_view_model(text->view, ScoutTextModel * model, { furi_string_free(model->body); }, false);
    view_free(text->view);
    free(text);
}

View* scout_text_get_view(ScoutText* text) {
    furi_check(text);
    return text->view;
}

void scout_text_set(ScoutText* text, const char* title, const char* info, const char* body) {
    furi_check(text);
    furi_check(title);
    furi_check(info);
    furi_check(body);
    with_view_model(
        text->view,
        ScoutTextModel * model,
        {
            strlcpy(model->title, title, sizeof(model->title));
            strlcpy(model->info, info, sizeof(model->info));
            furi_string_set_str(model->body, body);
            model->offset = 0;
            model->lines = 0;
        },
        true);
}
