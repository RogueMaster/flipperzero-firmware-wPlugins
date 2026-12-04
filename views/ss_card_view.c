#include "ss_card_view.h"

#include <furi.h>
#include <gui/elements.h>

#include "../core/ss_compare.h"
#include "../core/ss_format.h"
#include "../core/ss_profiles.h"
#include "ss_draw.h"

#define SENTENCE_MAX 80
#define HEX_MAX      20
#define TEXT_MAX     40

#define TITLE_Y         9
#define TEXT_LINE_H     10
#define CONTENT_RIGHT   121 /* the layer scrollbar lives to the right of this */
#define SUMMARY_FACTS_Y 20
#define SUMMARY_KIND_Y  32

#define KEY_STRIP_WIDTH    120
#define KEY_STRIP_HEIGHT   8
#define DIGIT_CELL_WIDTH   5 /* narrower cells draw a bar instead of a digit */
#define DIGIT_WIDTH        4
#define DIGIT_HEIGHT       7
#define DIFF_TICK_HEIGHT   2
#define BITS_STRIP_Y       13
#define BITS_BRACKET_Y     23
#define BITS_FIRST_ROW_Y   36
#define COMPARE_MARKED_Y   13
#define COMPARE_LATEST_Y   23
#define COMPARE_DIFF_Y     33
#define COMPARE_SENTENCE_Y 47

#define WAVE_US_PER_PX   100
#define WAVE_MAX_PX      40 /* long gaps carry no bits, so they are cut short */
#define WAVE_HIGH_Y      18
#define WAVE_LOW_Y       32
#define WAVE_LABEL_Y     43
#define WAVE_LABEL_INSET 3
#define WAVE_SCROLL_PX   32
#define WAVE_LEAD_IN_PX  8
#define WAVE_SCALE_Y     56
#define WAVE_SCALE_PX    (1000 / WAVE_US_PER_PX)
#define PULSES_PER_BIT   2
#define WHY_FIRST_LINE_Y 21

typedef enum {
    SsLayerSummary,
    SsLayerBits,
    SsLayerPulses,
    SsLayerWhy,
    SsLayerCompare,
    SsLayerCount,
} SsLayer;

struct SsCardView {
    View* view;
    SsCardViewCallback callback;
    void* context;
};

typedef struct {
    SsCapture capture;
    const SsProfile* profile;
    SsLayer layer;
    uint8_t why_page;
    int32_t wave_scroll_px;
    bool is_marked; /* the capture on screen is the marked one */
    bool has_comparison;
    uint64_t marked_key;
    SsComparison comparison;
    char sentence[SENTENCE_MAX];
} SsCardViewModel;

static uint8_t layer_count(const SsCardViewModel* model) {
    return model->has_comparison ? SsLayerCount : SsLayerCompare;
}

/* Title on the left, optional note on the right. Leaves FontSecondary set. */
static void draw_header(Canvas* canvas, const char* title, const char* note) {
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 1, TITLE_Y, title);
    canvas_set_font(canvas, FontSecondary);
    if(note)
        canvas_draw_str_aligned(canvas, CONTENT_RIGHT, TITLE_Y, AlignRight, AlignBottom, note);
}

static const char* kind_text(const SsCapture* capture) {
    if(capture->bit_count == 0) return "Flipper didn't recognize\nthis protocol.";
    switch(capture->kind) {
    case SsKindFixed:
        return "Fixed code. This signal\ncan be copied.";
    case SsKindRolling:
        return "Rolling code. It changes\nwith every press.";
    default:
        return "Neither a fixed nor a\nrolling remote code.";
    }
}

static void draw_summary(Canvas* canvas, const SsCardViewModel* model) {
    const SsCapture* capture = &model->capture;
    char frequency[16];
    char text[TEXT_MAX];

    draw_header(canvas, capture->protocol, NULL);
    ss_format_frequency(capture->frequency_hz, frequency, sizeof(frequency));
    if(capture->bit_count) {
        snprintf(text, sizeof(text), "%s, %u bits", frequency, capture->reported_bits);
    } else {
        strlcpy(text, frequency, sizeof(text));
    }
    canvas_draw_str(canvas, 1, SUMMARY_FACTS_Y, text);
    ss_draw_lines(canvas, 1, SUMMARY_KIND_Y, TEXT_LINE_H, kind_text(capture));
    elements_button_center(canvas, model->is_marked ? "Unmark" : "Mark to compare");
}

static uint8_t strip_cell_width(uint8_t bit_count) {
    return MIN(KEY_STRIP_WIDTH / bit_count, DIGIT_CELL_WIDTH);
}

/* The stock font's digits are as wide as a cell and would run together. */
static void draw_bit_digit(Canvas* canvas, uint8_t x, uint8_t y, bool is_set) {
    if(is_set) {
        canvas_draw_line(canvas, x + 2, y, x + 2, y + DIGIT_HEIGHT - 1);
        canvas_draw_dot(canvas, x + 1, y + 1);
    } else {
        canvas_draw_frame(canvas, x, y, DIGIT_WIDTH, DIGIT_HEIGHT);
    }
}

/* One cell per bit. Changed bits are inverted when there is room for digits. */
static void draw_key_strip(
    Canvas* canvas,
    uint8_t y,
    uint64_t display_key,
    uint8_t bit_count,
    uint64_t highlight) {
    const uint8_t cell = strip_cell_width(bit_count);
    for(uint8_t i = 0; i < bit_count; i++) {
        const uint8_t x = 1 + i * cell;
        const uint64_t bit = 1ULL << (bit_count - 1 - i);
        const bool is_set = display_key & bit;
        if(cell < DIGIT_CELL_WIDTH) {
            if(is_set) canvas_draw_box(canvas, x, y, cell, KEY_STRIP_HEIGHT);
            continue;
        }
        if(highlight & bit) {
            canvas_draw_box(canvas, x - 1, y, cell + 1, DIGIT_HEIGHT + 2);
            canvas_set_color(canvas, ColorWhite);
        }
        draw_bit_digit(canvas, x, y + 1, is_set);
        canvas_set_color(canvas, ColorBlack);
    }
}

/* Underlines a run of bits, leaving a gap before the next run. */
static void draw_group_bracket(Canvas* canvas, const SsBitGroup* group, uint8_t cell) {
    const uint8_t left = 1 + group->first_bit * cell;
    const uint8_t right = left + group->length * cell - 2;
    canvas_draw_line(canvas, left, BITS_BRACKET_Y + 1, right, BITS_BRACKET_Y + 1);
    canvas_draw_dot(canvas, left, BITS_BRACKET_Y);
    canvas_draw_dot(canvas, right, BITS_BRACKET_Y);
}

static void draw_group_row(Canvas* canvas, const SsCardViewModel* model, uint8_t index) {
    const SsCapture* capture = &model->capture;
    const SsBitGroup* group = &model->profile->groups[index];
    const uint8_t length = group->length ? group->length : capture->bit_count;
    char hex[HEX_MAX];
    char text[TEXT_MAX];

    ss_format_hex(
        ss_group_value(model->profile, capture->key, capture->bit_count, index),
        length,
        hex,
        sizeof(hex));
    snprintf(text, sizeof(text), "%s: %s", group->label, hex);
    canvas_draw_str(canvas, 1, BITS_FIRST_ROW_Y + index * TEXT_LINE_H, text);
}

static void draw_bits(Canvas* canvas, const SsCardViewModel* model) {
    const SsCapture* capture = &model->capture;
    const SsProfile* profile = model->profile;

    draw_header(canvas, "Bits", NULL);
    if(capture->bit_count == 0) {
        ss_draw_lines(
            canvas,
            1,
            WHY_FIRST_LINE_Y,
            TEXT_LINE_H,
            "Nothing was decoded, so\nthere are no bits.");
        return;
    }

    draw_key_strip(
        canvas,
        BITS_STRIP_Y,
        ss_display_key(profile, capture->key, capture->bit_count),
        capture->bit_count,
        0);
    for(uint8_t i = 0; i < profile->group_count; i++) {
        if(ss_group_mask(profile, capture->bit_count, i) == 0) continue;
        if(profile->groups[i].length)
            draw_group_bracket(
                canvas, &profile->groups[i], strip_cell_width(capture->bit_count));
        draw_group_row(canvas, model, i);
    }
    if(capture->key_is_partial)
        canvas_draw_str(
            canvas,
            1,
            BITS_FIRST_ROW_Y + profile->group_count * TEXT_LINE_H,
            "Only part of the code.");
}

static int32_t pulse_width_px(int32_t pulse_us) {
    const int32_t duration = pulse_us < 0 ? -pulse_us : pulse_us;
    return CLAMP(duration / WAVE_US_PER_PX, WAVE_MAX_PX, 1);
}

static int32_t wave_width_px(const SsCapture* capture, int32_t pulse_count) {
    int32_t width = 0;
    for(int32_t i = 0; i < pulse_count; i++)
        width += pulse_width_px(capture->pulses[i]);
    return width;
}

static int32_t wave_scroll_max(const SsCapture* capture) {
    const int32_t overflow = wave_width_px(capture, capture->pulse_count) - CONTENT_RIGHT;
    return MAX(overflow, 0);
}

/* Starts on the first data bit when the frame start is known. */
static int32_t wave_scroll_start(const SsProfile* profile, const SsCapture* capture) {
    const int32_t data_start = ss_data_start(profile, capture);
    if(data_start < 0) return 0;
    const int32_t scroll = wave_width_px(capture, data_start) - WAVE_LEAD_IN_PX;
    const int32_t scroll_max = wave_scroll_max(capture);
    return CLAMP(scroll, scroll_max, 0);
}

static void draw_wave_segment(Canvas* canvas, int32_t x, int32_t width, bool is_high) {
    const int32_t left = MAX(x, 0);
    const int32_t right = MIN(x + width, CONTENT_RIGHT);
    const uint8_t y = is_high ? WAVE_HIGH_Y : WAVE_LOW_Y;
    if(left > right) return;
    canvas_draw_line(canvas, left, y, right, y);
    if(x >= 0) canvas_draw_line(canvas, x, WAVE_HIGH_Y, x, WAVE_LOW_Y);
}

/* A bit is one high and one low pulse; its value goes under the middle. */
static void draw_bit_label(
    Canvas* canvas,
    const SsCapture* capture,
    int32_t data_start,
    int32_t pulse,
    int32_t x) {
    const int32_t offset = pulse - data_start;
    if(data_start < 0 || offset < 0 || offset % PULSES_PER_BIT != 0) return;
    const int32_t bit_index = offset / PULSES_PER_BIT;
    if(bit_index >= capture->bit_count || pulse + 1 >= capture->pulse_count) return;

    const int32_t bit_width = pulse_width_px(capture->pulses[pulse]) +
                              pulse_width_px(capture->pulses[pulse + 1]);
    const int32_t center = x + bit_width / 2;
    if(center < WAVE_LABEL_INSET || center > CONTENT_RIGHT - WAVE_LABEL_INSET) return;
    const bool is_set = (capture->key >> (capture->bit_count - 1 - bit_index)) & 1;
    canvas_draw_str_aligned(
        canvas, center, WAVE_LABEL_Y, AlignCenter, AlignBottom, is_set ? "1" : "0");
}

static void draw_wave_scale(Canvas* canvas) {
    const uint8_t right = 1 + WAVE_SCALE_PX;
    canvas_draw_line(canvas, 1, WAVE_SCALE_Y, right, WAVE_SCALE_Y);
    canvas_draw_line(canvas, 1, WAVE_SCALE_Y - 2, 1, WAVE_SCALE_Y + 2);
    canvas_draw_line(canvas, right, WAVE_SCALE_Y - 2, right, WAVE_SCALE_Y + 2);
    canvas_draw_str(canvas, right + 4, WAVE_SCALE_Y + 4, "1 ms");
}

static void draw_pulses(Canvas* canvas, const SsCardViewModel* model) {
    const SsCapture* capture = &model->capture;
    const int32_t data_start = ss_data_start(model->profile, capture);
    int32_t x = -model->wave_scroll_px;

    draw_header(canvas, "Pulses", "< scroll >");
    for(int32_t i = 0; i < capture->pulse_count && x <= CONTENT_RIGHT; i++) {
        const int32_t width = pulse_width_px(capture->pulses[i]);
        if(x + width >= 0) draw_wave_segment(canvas, x, width, capture->pulses[i] > 0);
        draw_bit_label(canvas, capture, data_start, i, x);
        x += width;
    }

    draw_wave_scale(canvas);
    /* Only worth saying when the missing part could matter to the reader. */
    if(capture->pulses_truncated && data_start < 0)
        canvas_draw_str_aligned(
            canvas, CONTENT_RIGHT, WAVE_SCALE_Y + 4, AlignRight, AlignBottom, "pulses truncated");
}

static void draw_why(Canvas* canvas, const SsCardViewModel* model) {
    const SsProfile* profile = model->profile;
    char note[16];
    snprintf(note, sizeof(note), "< %u/%u >", model->why_page + 1, profile->why_count);
    draw_header(canvas, "Why", profile->why_count > 1 ? note : NULL);
    ss_draw_lines(
        canvas, 1, WHY_FIRST_LINE_Y, TEXT_LINE_H, profile->why_pages[model->why_page]);
}

static void draw_diff_ticks(Canvas* canvas, uint64_t diff_mask, uint8_t bit_count) {
    const uint8_t cell = strip_cell_width(bit_count);
    for(uint8_t i = 0; i < bit_count; i++) {
        if(diff_mask & (1ULL << (bit_count - 1 - i)))
            canvas_draw_box(canvas, 1 + i * cell, COMPARE_DIFF_Y, cell, DIFF_TICK_HEIGHT);
    }
}

static void draw_compare(Canvas* canvas, const SsCardViewModel* model) {
    const SsCapture* capture = &model->capture;
    const SsProfile* profile = model->profile;
    const uint8_t bits = capture->bit_count;
    const uint64_t diff = model->comparison.diff_mask;

    draw_header(canvas, "Compare", NULL);
    ss_draw_lines(canvas, 1, COMPARE_SENTENCE_Y, TEXT_LINE_H, model->sentence);
    if(!model->comparison.same_protocol || bits == 0) return;

    const uint64_t marked_key = ss_display_key(profile, model->marked_key, bits);
    const uint64_t latest_key = ss_display_key(profile, capture->key, bits);
    draw_key_strip(canvas, COMPARE_MARKED_Y, marked_key, bits, diff);
    draw_key_strip(canvas, COMPARE_LATEST_Y, latest_key, bits, diff);
    draw_diff_ticks(canvas, diff, bits);
}

static void card_view_draw(Canvas* canvas, void* _model) {
    const SsCardViewModel* model = _model;
    if(!model->profile) return;

    switch(model->layer) {
    case SsLayerBits:
        draw_bits(canvas, model);
        break;
    case SsLayerPulses:
        draw_pulses(canvas, model);
        break;
    case SsLayerWhy:
        draw_why(canvas, model);
        break;
    case SsLayerCompare:
        draw_compare(canvas, model);
        break;
    default:
        draw_summary(canvas, model);
        break;
    }
    elements_scrollbar(canvas, model->layer, layer_count(model));
}

static void change_layer(SsCardViewModel* model, int8_t step) {
    const uint8_t count = layer_count(model);
    model->layer = (model->layer + count + step) % count;
}

static void move_within_layer(SsCardViewModel* model, int8_t step) {
    if(model->layer == SsLayerPulses) {
        const int32_t scroll = model->wave_scroll_px + step * WAVE_SCROLL_PX;
        const int32_t scroll_max = wave_scroll_max(&model->capture);
        model->wave_scroll_px = CLAMP(scroll, scroll_max, 0);
    } else if(model->layer == SsLayerWhy) {
        const uint8_t count = model->profile->why_count;
        model->why_page = (model->why_page + count + step) % count;
    }
}

/* Marking is offered only where its button is drawn. */
static void request_mark(SsCardView* card_view) {
    bool on_summary = false;
    with_view_model(
        card_view->view,
        SsCardViewModel * model,
        { on_summary = model->layer == SsLayerSummary; },
        false);
    if(on_summary) card_view->callback(SsEventToggleMark, card_view->context);
}

static bool card_view_input(InputEvent* event, void* context) {
    SsCardView* card_view = context;
    if(event->key == InputKeyBack) return false;
    if(event->key == InputKeyOk) {
        if(event->type == InputTypeShort) request_mark(card_view);
        return true;
    }
    if(event->type != InputTypeShort && event->type != InputTypeRepeat) return false;

    const int8_t step = (event->key == InputKeyDown || event->key == InputKeyRight) ? 1 : -1;
    const bool is_vertical = event->key == InputKeyUp || event->key == InputKeyDown;
    with_view_model(
        card_view->view,
        SsCardViewModel * model,
        {
            if(is_vertical) {
                change_layer(model, step);
            } else {
                move_within_layer(model, step);
            }
        },
        true);
    return true;
}

SsCardView* ss_card_view_alloc(SsCardViewCallback callback, void* context) {
    SsCardView* card_view = malloc(sizeof(SsCardView));
    card_view->callback = callback;
    card_view->context = context;
    card_view->view = view_alloc();
    view_allocate_model(card_view->view, ViewModelTypeLocking, sizeof(SsCardViewModel));
    view_set_context(card_view->view, card_view);
    view_set_draw_callback(card_view->view, card_view_draw);
    view_set_input_callback(card_view->view, card_view_input);
    return card_view;
}

void ss_card_view_free(SsCardView* card_view) {
    view_free(card_view->view);
    free(card_view);
}

View* ss_card_view_get_view(SsCardView* card_view) {
    return card_view->view;
}

void ss_card_view_show_summary(SsCardView* card_view) {
    with_view_model(
        card_view->view, SsCardViewModel * model, { model->layer = SsLayerSummary; }, true);
}

static void set_comparison(SsCardViewModel* model, const SsCapture* marked) {
    model->marked_key = marked->key;
    model->comparison = ss_compare(marked, &model->capture);
    ss_compare_sentence(
        &model->comparison, &model->capture, model->sentence, sizeof(model->sentence));
    model->has_comparison = true;
    if(model->comparison.same_protocol && model->capture.bit_count) model->layer = SsLayerCompare;
}

static void clear_comparison(SsCardViewModel* model) {
    model->has_comparison = false;
    if(model->layer == SsLayerCompare) model->layer = SsLayerSummary;
}

void ss_card_view_set_capture(
    SsCardView* card_view,
    const SsCapture* capture,
    const SsCapture* marked) {
    with_view_model(
        card_view->view,
        SsCardViewModel * model,
        {
            model->capture = *capture;
            model->profile = ss_profile_find(capture->protocol);
            model->why_page = 0;
            model->wave_scroll_px = wave_scroll_start(model->profile, capture);
            model->is_marked = false;
            if(marked) {
                set_comparison(model, marked);
            } else {
                clear_comparison(model);
            }
        },
        true);
}

bool ss_card_view_toggle_mark(SsCardView* card_view, SsCapture* marked) {
    bool is_marked = false;
    with_view_model(
        card_view->view,
        SsCardViewModel * model,
        {
            model->is_marked = !model->is_marked;
            is_marked = model->is_marked;
            if(is_marked) *marked = model->capture;
            /* Comparing a capture with itself would say nothing. */
            clear_comparison(model);
        },
        true);
    return is_marked;
}
