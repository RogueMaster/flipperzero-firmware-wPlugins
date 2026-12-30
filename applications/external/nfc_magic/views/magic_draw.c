#include "magic_draw.h"

#include "nfc_magic_icons.h"

#include <gui/canvas.h>
#include <stdio.h>
#include <string.h>

// Beside the 60 px wide picture
#define CARD_TEXT_X     (66)
#define CARD_TEXT_WIDTH (INK_W - CARD_TEXT_X)

// Baselines of the three rows of a form
#define FORM_BASE_Y (26)
#define FORM_ROW_H  (11)
#define FORM_HALF_X (69) // of the second warning on a row

#define BUSY_WIDTH (INK_W - 4)

static bool magic_draw_has_keys(const MagicModel* model) {
    return model->left || model->ok || model->right || model->hold_action;
}

uint8_t magic_draw_get_rows(const MagicModel* model) {
    return (magic_draw_has_keys(model) || model->footer) ? INK_ROWS_KEYS : INK_ROWS;
}

static float magic_draw_level(uint32_t done, uint32_t total) {
    return total ? (float)done / (float)total : 0.f;
}

static void magic_draw_list(Canvas* canvas, const MagicModel* model) {
    const InkList* position = &model->list.position;
    const uint8_t rows = magic_draw_get_rows(model);
    for(uint8_t slot = 0; slot < rows && position->offset + slot < model->list.count; slot++) {
        const uint16_t index = position->offset + slot;
        const MagicListItem* item = &model->list.items[index];
        ink_row(
            canvas,
            slot,
            index == position->selected,
            item->glyph,
            item->label,
            item->value,
            model->list.count > rows);
    }
    ink_scrollbar(canvas, position, model->list.count, rows);
}

static void magic_draw_card(Canvas* canvas, const MagicModel* model) {
    canvas_draw_icon(canvas, 0, 8, &I_NFC_manual_60x50);
    ink_verdict_text(
        canvas,
        CARD_TEXT_X,
        CARD_TEXT_WIDTH,
        model->message.head,
        model->message.line1,
        model->message.line2);
    ink_busy(canvas, CARD_TEXT_X, 52, CARD_TEXT_WIDTH - 4, model->phase);
}

// ink_fact keeps a quarter of the row for the label. A 7 or 8-byte UID needs more, and its label less.
static void magic_draw_fact(Canvas* canvas, int32_t base, const char* label, const char* value) {
    canvas_set_font(canvas, FontSecondary);
    const int32_t label_width = canvas_string_width(canvas, label) + 3;
    const int32_t value_width = canvas_string_width(canvas, value);
    canvas_draw_str(canvas, 2, base, label);
    ink_str_fit(
        canvas,
        MAX(INK_W - 2 - value_width, 2 + label_width),
        base,
        value,
        INK_W - 4 - label_width);
}

static void magic_draw_form(Canvas* canvas, const MagicModel* model) {
    for(uint8_t i = 0; i < MAGIC_FORM_ROWS; i++) {
        const MagicFormRow* row = &model->form[i];
        const int32_t base = FORM_BASE_Y + FORM_ROW_H * i;
        switch(row->type) {
        case MagicFormRowNone:
            break;
        case MagicFormRowFile:
            ink_glyph(canvas, 2, base - 9, InkGlyphFile);
            canvas_set_font(canvas, FontPrimary);
            ink_str_fit(canvas, 15, base, row->text, INK_W - 16);
            break;
        case MagicFormRowFact:
            magic_draw_fact(canvas, base, row->text, row->value);
            break;
        case MagicFormRowWarning:
            ink_check(canvas, 2, base, InkGlyphUnknown, row->text);
            if(row->value[0]) {
                ink_check(canvas, FORM_HALF_X, base, InkGlyphUnknown, row->value);
            }
            break;
        case MagicFormRowNote:
            canvas_set_font(canvas, FontSecondary);
            ink_str_fit(canvas, 2, base, row->text, INK_W - 4);
            break;
        }
    }
}

static void magic_draw_progress(Canvas* canvas, const MagicModel* model) {
    const uint16_t total = model->progress.total;
    if(!total) {
        ink_busy(canvas, 2, 28, BUSY_WIDTH, model->phase);
        return;
    }
    const uint16_t done = MIN(model->progress.done, total);
    char number[8];
    char unit[24];
    snprintf(number, sizeof(number), "%u", done);
    snprintf(unit, sizeof(unit), "of %u %s", total, model->progress.unit);
    ink_reading(canvas, 33, number, unit);
    ink_gauge(canvas, 2, 38, BUSY_WIDTH, magic_draw_level(done, total), -1.f);
}

static void magic_draw_key_search(Canvas* canvas, const MagicModel* model) {
    char what[32];
    char value[24];
    snprintf(
        what,
        sizeof(what),
        model->search.reuse ? "Fits sector %u?" : "Sector %u, key",
        model->search.sector);
    snprintf(value, sizeof(value), "%lu of %lu", model->search.key, model->search.keys_listed);
    ink_fact(canvas, 2, 25, INK_W - 4, what, model->search.reuse ? NULL : value);
    const float level = model->search.reuse ?
                            magic_draw_level(model->search.sector, model->search.sectors_total) :
                            magic_draw_level(model->search.key, model->search.keys_listed);
    ink_gauge(canvas, 2, 29, BUSY_WIDTH, level, -1.f);
    snprintf(
        value, sizeof(value), "%u/%u", model->search.keys_found, model->search.sectors_total * 2);
    ink_fact(canvas, 2, 47, 54, "Keys", value);
    snprintf(
        value, sizeof(value), "%u/%u", model->search.sectors_read, model->search.sectors_total);
    ink_fact(canvas, 62, 47, 64, "Sectors", value);
}

static void magic_draw_text(Canvas* canvas, const MagicModel* model) {
    const InkList* position = &model->text.position;
    const uint8_t rows = magic_draw_get_rows(model);
    const char* line = model->text.lines;
    canvas_set_font(canvas, FontSecondary);
    for(uint16_t i = 0; line && *line && i < position->offset + rows; i++) {
        const char* end = strchr(line, '\n');
        if(i >= position->offset) {
            char text[MAGIC_TEXT_SIZE];
            const size_t length = end ? (size_t)(end - line) : strlen(line);
            strlcpy(text, line, MIN(length + 1, sizeof(text)));
            ink_str_fit(
                canvas, 2, 25 + MAGIC_TEXT_ROW_H * (i - position->offset), text, INK_W - 8);
        }
        line = end ? end + 1 : NULL;
    }
    ink_scrollbar(canvas, position, model->text.count, rows);
}

void magic_draw(Canvas* canvas, const MagicModel* model, uint32_t now_ms) {
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);

    // The picture is taller than the space under a header
    if(model->screen == MagicScreenCard) {
        magic_draw_card(canvas, model);
        return;
    }

    ink_header(canvas, model->title, model->info);
    canvas_set_color(canvas, ColorBlack);
    switch(model->screen) {
    case MagicScreenList:
        magic_draw_list(canvas, model);
        break;
    case MagicScreenCard:
        break;
    case MagicScreenMessage:
        ink_verdict(
            canvas,
            model->message.glyph,
            model->message.head,
            model->message.line1,
            model->message.line2);
        break;
    case MagicScreenForm:
        magic_draw_form(canvas, model);
        break;
    case MagicScreenProgress:
        magic_draw_progress(canvas, model);
        break;
    case MagicScreenKeySearch:
        magic_draw_key_search(canvas, model);
        break;
    case MagicScreenText:
        magic_draw_text(canvas, model);
        break;
    }

    if(model->hold_action) {
        ink_keys_hold_on(
            canvas, model->hold_key, model->hold_action, ink_hold_progress(&model->hold, now_ms));
    } else if(magic_draw_has_keys(model)) {
        ink_keys(canvas, model->left, model->ok, model->right);
    } else if(model->footer) {
        ink_footer(canvas, model->footer);
    }
}

void magic_model_set_message(
    MagicModel* model,
    InkGlyph glyph,
    const char* head,
    const char* line1,
    const char* line2) {
    model->message.glyph = glyph;
    strlcpy(model->message.head, head ? head : "", sizeof(model->message.head));
    strlcpy(model->message.line1, line1 ? line1 : "", sizeof(model->message.line1));
    strlcpy(model->message.line2, line2 ? line2 : "", sizeof(model->message.line2));
}

void magic_model_set_row(
    MagicModel* model,
    uint8_t row,
    MagicFormRowType type,
    const char* text,
    const char* value) {
    furi_assert(row < MAGIC_FORM_ROWS);

    model->form[row].type = type;
    strlcpy(model->form[row].text, text, MAGIC_TEXT_SIZE);
    strlcpy(model->form[row].value, value ? value : "", MAGIC_TEXT_SIZE);
}

void magic_model_add_item(MagicModel* model, uint8_t id, const char* label, const char* value) {
    furi_check(model->list.count < MAGIC_LIST_MAX);
    model->list.items[model->list.count++] =
        (MagicListItem){.label = label, .value = value, .id = id};
}

void magic_model_select_item(MagicModel* model, uint32_t id) {
    for(uint16_t i = 0; i < model->list.count; i++) {
        if(model->list.items[i].id == id) {
            ink_list_move(&model->list.position, i, model->list.count, magic_draw_get_rows(model));
            return;
        }
    }
}
