#include "receiver_info.h"

#include <assets_icons.h>
#include <input/input.h>
#include <gui/elements.h>
#include <stdio.h>
#include <string.h>

struct SubGhzViewReceiverInfo {
    View* view;
    SubGhzViewReceiverInfoCallback callback;
    void* context;
};

typedef struct {
    FuriString* frequency_str;
    FuriString* modulation_str;
    FuriString* text;
    bool parse_ok;
    bool show_save;
    bool show_send;
    bool has_gps;
    uint16_t history_idx;
    uint16_t history_total;
} SubGhzViewReceiverInfoModel;

void subghz_view_receiver_info_set_callback(
    SubGhzViewReceiverInfo* instance,
    SubGhzViewReceiverInfoCallback callback,
    void* context) {
    furi_assert(instance);
    instance->callback = callback;
    instance->context = context;
}

void subghz_view_receiver_info_set_data(
    SubGhzViewReceiverInfo* instance,
    const char* frequency_str,
    const char* modulation_str,
    const char* text,
    bool show_save,
    bool show_send,
    bool has_gps,
    uint16_t history_idx,
    uint16_t history_total) {
    furi_assert(instance);
    with_view_model(
        instance->view,
        SubGhzViewReceiverInfoModel * model,
        {
            furi_string_set(model->frequency_str, frequency_str);
            furi_string_set(model->modulation_str, modulation_str);
            furi_string_set(model->text, text);
            model->parse_ok = true;
            model->show_save = show_save;
            model->show_send = show_send;
            model->has_gps = has_gps;
            model->history_idx = history_idx;
            model->history_total = history_total;
        },
        true);
}

void subghz_view_receiver_info_set_error(
    SubGhzViewReceiverInfo* instance,
    uint16_t history_idx,
    uint16_t history_total) {
    furi_assert(instance);
    with_view_model(
        instance->view,
        SubGhzViewReceiverInfoModel * model,
        {
            furi_string_reset(model->frequency_str);
            furi_string_reset(model->modulation_str);
            furi_string_reset(model->text);
            model->parse_ok = false;
            model->show_save = false;
            model->show_send = false;
            model->history_idx = history_idx;
            model->history_total = history_total;
        },
        true);
}

void subghz_view_receiver_info_set_index(
    SubGhzViewReceiverInfo* instance,
    uint16_t history_idx,
    uint16_t history_total) {
    furi_assert(instance);
    bool updated = false;
    with_view_model(
        instance->view,
        SubGhzViewReceiverInfoModel * model,
        {
            if((model->history_idx != history_idx) || (model->history_total != history_total)) {
                model->history_idx = history_idx;
                model->history_total = history_total;
                updated = true;
            }
        },
        updated);
}

void subghz_view_receiver_info_reset(SubGhzViewReceiverInfo* instance) {
    furi_assert(instance);
    with_view_model(
        instance->view,
        SubGhzViewReceiverInfoModel * model,
        {
            furi_string_reset(model->frequency_str);
            furi_string_reset(model->modulation_str);
            furi_string_reset(model->text);
            model->parse_ok = false;
            model->show_save = false;
            model->show_send = false;
            model->history_idx = 0;
            model->history_total = 0;
        },
        false);
}

static void subghz_view_receiver_info_fit_width(Canvas* canvas, FuriString* str, size_t max_w) {
    if(canvas_string_width(canvas, furi_string_get_cstr(str)) <= max_w) {
        return;
    }
    const size_t dots_w = canvas_string_width(canvas, "..");
    const size_t limit = (max_w > dots_w) ? (max_w - dots_w) : 0;
    while((furi_string_size(str) > 0) &&
          (canvas_string_width(canvas, furi_string_get_cstr(str)) > limit)) {
        furi_string_left(str, furi_string_size(str) - 1);
    }
    furi_string_cat(str, "..");
}

static void subghz_view_receiver_info_draw_text(
    Canvas* canvas,
    const char* text,
    bool has_frequency,
    bool has_header) {
    const size_t font_height = canvas_current_font_height(canvas);
    const int32_t max_y = canvas_height(canvas) - 12;
    const size_t canvas_w = canvas_width(canvas);
    FuriString* line = furi_string_alloc();
    int32_t y = has_header ? (int32_t)font_height : 0;

    const char* start = text;
    while((*start != '\0') && ((y + 8) <= max_y)) {
        const char* nl = strchr(start, '\n');
        size_t len = nl ? (size_t)(nl - start) : strlen(start);
        size_t trim_len = len;
        while((trim_len > 0) && (start[trim_len - 1] == '\r')) {
            trim_len--;
        }

        const bool is_first_line = (y == 0);
        const bool is_last_line = ((y + (int32_t)font_height + 8) > max_y);
        const size_t max_w = (is_first_line && has_frequency) ? 77 : canvas_w;

        if(trim_len == 0) {
            y += font_height;
            if(!nl) break;
            start = nl + 1;
            continue;
        }

        furi_string_set_strn(line, start, trim_len);
        if((canvas_string_width(canvas, furi_string_get_cstr(line)) <= max_w) || is_first_line ||
           is_last_line) {
            subghz_view_receiver_info_fit_width(canvas, line, max_w);
            canvas_draw_str_aligned(canvas, 0, y, AlignLeft, AlignTop, furi_string_get_cstr(line));
            y += font_height;
            if(!nl) break;
            start = nl + 1;
        } else {
            size_t fit_len = trim_len;
            while(fit_len > 1) {
                furi_string_set_strn(line, start, fit_len);
                if(canvas_string_width(canvas, furi_string_get_cstr(line)) <= max_w) {
                    break;
                }
                fit_len--;
            }
            canvas_draw_str_aligned(canvas, 0, y, AlignLeft, AlignTop, furi_string_get_cstr(line));
            y += font_height;
            start += fit_len;
        }
    }

    furi_string_free(line);
}

static void subghz_view_receiver_info_draw(Canvas* canvas, SubGhzViewReceiverInfoModel* model) {
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontSecondary);

    const bool has_history_controls = model->history_total > 1;
    if(has_history_controls) {
        char count[16];
        const uint16_t index = MIN(model->history_idx, model->history_total - 1);
        snprintf(
            count, sizeof(count), "%u/%u", (unsigned)index + 1, (unsigned)model->history_total);
        if(index > 0) canvas_draw_icon(canvas, 0, 2, &I_ButtonUp_7x4);
        if(index + 1 < model->history_total) canvas_draw_icon(canvas, 8, 2, &I_ButtonDown_7x4);
        canvas_draw_str_aligned(canvas, 18, 0, AlignLeft, AlignTop, count);
    }

    if(model->parse_ok) {
        const bool has_frequency = !furi_string_empty(model->frequency_str);
        if(has_frequency) {
            canvas_draw_str_aligned(
                canvas, 78, 0, AlignLeft, AlignTop, furi_string_get_cstr(model->frequency_str));
        }
        if(!furi_string_empty(model->modulation_str)) {
            canvas_draw_str_aligned(
                canvas, 113, 0, AlignLeft, AlignTop, furi_string_get_cstr(model->modulation_str));
        }
        subghz_view_receiver_info_draw_text(
            canvas, furi_string_get_cstr(model->text), has_frequency, has_history_controls);
        elements_button_left(canvas, model->has_gps ? "Geo" : "More");
        if(model->show_send) elements_button_center(canvas, "Send");
        if(model->show_save) elements_button_right(canvas, "Save");
    } else {
        canvas_draw_icon(canvas, 83, 22, &I_WarningDolphinFlip_45x42);
        canvas_draw_str_aligned(canvas, 13, 18, AlignLeft, AlignBottom, "Error history parse.");
    }
}

static bool subghz_view_receiver_info_input(InputEvent* event, void* context) {
    furi_assert(context);
    SubGhzViewReceiverInfo* instance = context;
    bool consumed = false;

    if(instance->callback == NULL) {
        return false;
    }

    if(event->key == InputKeyOk) {
        bool show_send = false;
        with_view_model(
            instance->view,
            SubGhzViewReceiverInfoModel * model,
            { show_send = model->parse_ok && model->show_send; },
            false);
        if(show_send) {
            if(event->type == InputTypePress) {
                instance->callback(SubGhzCustomEventSceneReceiverInfoTxStart, instance->context);
            } else if(event->type == InputTypeRelease) {
                instance->callback(SubGhzCustomEventSceneReceiverInfoTxStop, instance->context);
            }
            consumed = true;
        }
    } else if(event->key == InputKeyLeft) {
        bool available = false;
        bool has_gps = false;
        with_view_model(
            instance->view,
            SubGhzViewReceiverInfoModel * model,
            {
                available = model->parse_ok;
                has_gps = model->has_gps;
            },
            false);
        if(available && (event->type == InputTypeShort || event->type == InputTypeLong)) {
            instance->callback(
                event->type == InputTypeShort && has_gps ? SubGhzCustomEventSceneReceiverInfoSats :
                                                           SubGhzCustomEventSceneReceiverInfoMore,
                instance->context);
            consumed = true;
        }
    } else if(event->key == InputKeyRight) {
        bool show_save = false;
        with_view_model(
            instance->view,
            SubGhzViewReceiverInfoModel * model,
            { show_save = model->parse_ok && model->show_save; },
            false);
        if(show_save) {
            if(event->type == InputTypeShort) {
                instance->callback(SubGhzCustomEventSceneReceiverInfoSave, instance->context);
            }
            consumed = true;
        }
    } else if(
        event->key == InputKeyUp &&
        (event->type == InputTypeShort || event->type == InputTypeRepeat)) {
        instance->callback(SubGhzCustomEventSceneReceiverInfoPrev, instance->context);
        consumed = true;
    } else if(
        event->key == InputKeyDown &&
        (event->type == InputTypeShort || event->type == InputTypeRepeat)) {
        instance->callback(SubGhzCustomEventSceneReceiverInfoNext, instance->context);
        consumed = true;
    }

    return consumed;
}

SubGhzViewReceiverInfo* subghz_view_receiver_info_alloc(void) {
    SubGhzViewReceiverInfo* instance = malloc(sizeof(SubGhzViewReceiverInfo));

    instance->view = view_alloc();
    instance->callback = NULL;
    instance->context = NULL;

    view_allocate_model(instance->view, ViewModelTypeLocking, sizeof(SubGhzViewReceiverInfoModel));
    view_set_context(instance->view, instance);
    view_set_draw_callback(instance->view, (ViewDrawCallback)subghz_view_receiver_info_draw);
    view_set_input_callback(instance->view, subghz_view_receiver_info_input);

    with_view_model(
        instance->view,
        SubGhzViewReceiverInfoModel * model,
        {
            model->frequency_str = furi_string_alloc();
            model->modulation_str = furi_string_alloc();
            model->text = furi_string_alloc();
            model->parse_ok = false;
            model->show_save = false;
            model->show_send = false;
            model->history_idx = 0;
            model->history_total = 0;
        },
        false);

    return instance;
}

void subghz_view_receiver_info_free(SubGhzViewReceiverInfo* instance) {
    furi_assert(instance);

    with_view_model(
        instance->view,
        SubGhzViewReceiverInfoModel * model,
        {
            furi_string_free(model->frequency_str);
            furi_string_free(model->modulation_str);
            furi_string_free(model->text);
        },
        false);

    view_free(instance->view);
    free(instance);
}

View* subghz_view_receiver_info_get_view(SubGhzViewReceiverInfo* instance) {
    furi_assert(instance);
    return instance->view;
}
