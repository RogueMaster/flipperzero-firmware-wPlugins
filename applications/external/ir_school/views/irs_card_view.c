#include "irs_card_view.h"

#include <furi.h>
#include <gui/elements.h>

#include "../core/irs_compare.h"
#include "../core/irs_format.h"
#include "../core/irs_frame.h"
#include "../core/irs_guess.h"
#include "../core/irs_profiles.h"
#include "../core/irs_tv.h"
#include "irs_draw.h"

#define SENTENCE_MAX 80
#define HEX_MAX      12
#define TEXT_MAX     64
#define NOTE_MAX     16

#define TITLE_Y         9
#define TEXT_LINE_H     10
#define CONTENT_RIGHT   121 /* the layer scrollbar lives to the right of this */
#define CONTENT_WIDTH   120
#define FIRST_LINE_Y    20
#define WHY_FIRST_Y     21
#define LONG_FRAME_BITS 64 /* longer than any TV protocol: likely a whole AC state */

#define STRIP_HEIGHT       9
#define DIGIT_CELL_WIDTH   5 /* narrower cells draw a bar instead of a digit */
#define DIGIT_WIDTH        4
#define DIGIT_HEIGHT       7
#define DIFF_TICK_HEIGHT   2
#define BITS_STRIP_Y       13
#define BITS_BRACKET_Y     23
#define GROUP_STRIP_Y      28
#define GROUP_VALUE_Y      47
#define GROUP_ORDER_Y      57
#define BYTES_PER_LINE     6
#define BYTE_LINES         3
#define BYTES_PER_PAGE     (BYTES_PER_LINE * BYTE_LINES)
#define BYTES_FOOTER_Y     55
#define BITS_PER_BYTE      8
#define COMPARE_MARKED_Y   13
#define COMPARE_LATEST_Y   23
#define COMPARE_DIFF_Y     33
#define COMPARE_SENTENCE_Y 42

#define WAVE_US_PER_PX   100
#define WAVE_MAX_PX      40 /* long gaps carry no bits, so they are cut short */
#define WAVE_HIGH_Y      16
#define WAVE_LOW_Y       28
#define WAVE_LABEL_Y     39
#define WAVE_LABEL_INSET 3
#define WAVE_SCROLL_PX   32
#define PULSES_PER_BIT   2
#define HEADER_PULSES    2
#define LEGEND_HIGH_Y    48
#define LEGEND_LOW_Y     56
#define LEGEND_TEXT_Y    57
#define LEGEND_ZERO_X    1
#define LEGEND_ONE_X     44
#define LEGEND_SHAPE_GAP 6
#define LEGEND_HALF_MAX  20
#define SCALE_LEFT       92
#define SCALE_Y          52
#define SCALE_PX         (1000 / WAVE_US_PER_PX)
#define SCALE_TEXT_GAP   3
#define CUT_MARK_TEXT    "cut"
#define CUT_MARK_WIDTH   13 /* CUT_MARK_TEXT in FontSecondary */
#define CUT_MARK_GAP     2

typedef enum {
    IrsLayerSummary,
    IrsLayerBits,
    IrsLayerPulses,
    IrsLayerWhy,
    IrsLayerCompare,
    IrsLayerCount,
} IrsLayer;

struct IrsCardView {
    View* view;
    IrsCardViewCallback callback;
    void* context;
};

typedef struct {
    IrsCapture capture;
    const IrsProfile* profile;
    IrsGuess guess; /* unrecognized captures: what the pulses alone say */
    IrsLayer layer;
    uint8_t bits_page; /* decoded: the highlighted group; unrecognized: the byte page */
    uint8_t why_page;
    int32_t wave_scroll_px;
    bool is_marked; /* the capture on screen is the marked one */
    bool has_comparison;
    IrsComparison comparison;
    IrsCode marked_code;
    IrsWire marked_wire;
    char sentence[SENTENCE_MAX];
} IrsCardViewModel;

/* ---- Shared pieces ---- */

static uint8_t layer_count(const IrsCardViewModel* model) {
    return model->has_comparison ? IrsLayerCount : IrsLayerCompare;
}

/* Title on the left, optional note on the right. Leaves FontSecondary set. */
static void draw_header(Canvas* canvas, const char* title, const char* note) {
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 1, TITLE_Y, title);
    canvas_set_font(canvas, FontSecondary);
    if(note)
        canvas_draw_str_aligned(canvas, CONTENT_RIGHT, TITLE_Y, AlignRight, AlignBottom, note);
}

static void draw_page_header(Canvas* canvas, const char* title, uint8_t page, uint8_t count) {
    char note[NOTE_MAX];
    snprintf(note, sizeof(note), "< %u/%u >", (unsigned)page + 1, (unsigned)count);
    draw_header(canvas, title, count > 1 ? note : NULL);
}

static void hex_of(uint32_t value, uint8_t bits, char* out, size_t out_size) {
    irs_format_hex(value, bits, out, out_size);
}

static const char* coding_name(IrsCoding coding) {
    switch(coding) {
    case IrsCodingDistance:
        return "pulse distance";
    case IrsCodingWidth:
        return "pulse width";
    case IrsCodingManchester:
        return "Manchester";
    default:
        return "unknown coding";
    }
}

static bool has_frame(const IrsCardViewModel* model) {
    return model->capture.wire.bit_count > 0;
}

/* ---- Bit strips: hand-drawn digits, since the stock font's run together ---- */

static uint8_t cell_width(uint16_t bit_count) {
    if(bit_count == 0) return DIGIT_CELL_WIDTH;
    return MIN(CONTENT_WIDTH / bit_count, DIGIT_CELL_WIDTH);
}

static void draw_bit_digit(Canvas* canvas, int32_t x, int32_t y, bool is_set) {
    if(is_set) {
        canvas_draw_line(canvas, x + 2, y, x + 2, y + DIGIT_HEIGHT - 1);
        canvas_draw_dot(canvas, x + 1, y + 1);
    } else {
        canvas_draw_frame(canvas, x, y, DIGIT_WIDTH, DIGIT_HEIGHT);
    }
}

/* A bit that was sent but that the firmware does not report, like RC5's toggle. */
static void draw_unknown_digit(Canvas* canvas, int32_t x, int32_t y) {
    canvas_draw_line(canvas, x, y + 1, x + 1, y);
    canvas_draw_line(canvas, x + 2, y, x + 3, y + 1);
    canvas_draw_dot(canvas, x + 3, y + 2);
    canvas_draw_dot(canvas, x + 2, y + 3);
    canvas_draw_dot(canvas, x + 1, y + 4);
    canvas_draw_dot(canvas, x + 1, y + DIGIT_HEIGHT - 1);
}

/* Narrow cells: a full bar for 1, a floor line for 0, a dot for unknown. */
static void
    draw_bit_bar(Canvas* canvas, int32_t x, int32_t y, uint8_t cell, bool is_set, bool is_unknown) {
    const uint8_t width = cell > 1 ? cell - 1 : 1;
    if(is_unknown) {
        canvas_draw_dot(canvas, x, y + STRIP_HEIGHT / 2);
    } else if(is_set) {
        canvas_draw_box(canvas, x, y, width, STRIP_HEIGHT - 1);
    } else {
        canvas_draw_line(canvas, x, y + STRIP_HEIGHT - 2, x + width - 1, y + STRIP_HEIGHT - 2);
    }
}

static void draw_bit_cell(
    Canvas* canvas,
    int32_t x,
    int32_t y,
    uint8_t cell,
    bool is_set,
    bool is_unknown,
    bool is_highlighted) {
    if(cell < DIGIT_CELL_WIDTH) {
        draw_bit_bar(canvas, x, y, cell, is_set, is_unknown);
        return;
    }
    if(is_highlighted) {
        canvas_draw_box(canvas, x - 1, y, cell + 1, STRIP_HEIGHT);
        canvas_set_color(canvas, ColorWhite);
    }
    if(is_unknown) {
        draw_unknown_digit(canvas, x, y + 1);
    } else {
        draw_bit_digit(canvas, x, y + 1, is_set);
    }
    canvas_set_color(canvas, ColorBlack);
}

static bool is_unknown_bit(const IrsProfile* profile, uint16_t index) {
    for(uint8_t i = 0; i < profile->group_count; i++) {
        const IrsBitGroup* group = &profile->groups[i];
        if(group->is_unknown && index >= group->first_bit &&
           index < group->first_bit + group->length)
            return true;
    }
    return false;
}

/* Bits [first, first + length) of a wire in send order. Bits that differ from
 * other, when given, are inverted. */
typedef struct {
    const IrsWire* wire;
    const IrsWire* other;
    const IrsProfile* profile;
    uint16_t first;
    uint16_t length;
} StripSpec;

static void draw_strip(Canvas* canvas, int32_t y, const StripSpec* spec) {
    const uint8_t cell = cell_width(spec->length);
    for(uint16_t i = 0; i < spec->length; i++) {
        const uint16_t index = spec->first + i;
        const bool is_set = irs_wire_bit(spec->wire, index);
        const bool differs = spec->other && irs_wire_bit(spec->other, index) != is_set;
        draw_bit_cell(
            canvas, 1 + i * cell, y, cell, is_set, is_unknown_bit(spec->profile, index), differs);
    }
}

/* ---- Summary ---- */

static const char* mark_note(const IrsCardViewModel* model) {
    return model->is_marked ? "Marked" : "OK: mark";
}

static void draw_decoded_summary(Canvas* canvas, const IrsCardViewModel* model) {
    const IrsCapture* capture = &model->capture;
    char hex[HEX_MAX];
    char text[TEXT_MAX];

    hex_of(capture->address, capture->address_bits, hex, sizeof(hex));
    snprintf(text, sizeof(text), "Address: 0x%s", hex);
    canvas_draw_str(canvas, 1, FIRST_LINE_Y, text);
    hex_of(capture->command, capture->command_bits, hex, sizeof(hex));
    snprintf(text, sizeof(text), "Command: 0x%s", hex);
    canvas_draw_str(canvas, 1, FIRST_LINE_Y + TEXT_LINE_H, text);
    if(capture->repeat_count > 0) {
        snprintf(text, sizeof(text), "Held: %u repeats", (unsigned)capture->repeat_count);
        canvas_draw_str(canvas, 1, FIRST_LINE_Y + 2 * TEXT_LINE_H, text);
    }
}

static void draw_header_timing(Canvas* canvas, const IrsWire* wire, int32_t y) {
    char mark[HEX_MAX];
    char space[HEX_MAX];
    char text[TEXT_MAX];
    char compact[TEXT_MAX];
    if(wire->header_mark_us == 0) {
        canvas_draw_str(canvas, 1, y, "No header");
        return;
    }
    irs_format_duration(wire->header_mark_us, mark, sizeof(mark));
    irs_format_duration(wire->header_space_us, space, sizeof(space));
    snprintf(text, sizeof(text), "Header: %s on, %s off", mark, space);
    snprintf(compact, sizeof(compact), "Header: %s + %s", mark, space);
    irs_draw_fitting(canvas, 1, y, CONTENT_WIDTH, text, compact);
}

static void draw_unrecognized_summary(Canvas* canvas, const IrsCardViewModel* model) {
    const IrsWire* wire = &model->capture.wire;
    char text[TEXT_MAX];

    if(wire->bit_count == 0) {
        irs_draw_lines(
            canvas,
            1,
            FIRST_LINE_Y,
            TEXT_LINE_H,
            "No protocol matched, and\nthe bits could not be\nread from the pulses.");
        return;
    }
    snprintf(
        text,
        sizeof(text),
        "%u%s bits, %s",
        (unsigned)wire->bit_count,
        model->guess.is_cut_short ? "+" : "",
        coding_name(wire->coding));
    canvas_draw_str(canvas, 1, FIRST_LINE_Y, text);
    draw_header_timing(canvas, wire, FIRST_LINE_Y + TEXT_LINE_H);
    if(wire->bit_count > LONG_FRAME_BITS)
        irs_draw_lines(
            canvas,
            1,
            FIRST_LINE_Y + 2 * TEXT_LINE_H,
            TEXT_LINE_H,
            "Long frame: air\nconditioners send every\nsetting at once.");
}

static void draw_summary(Canvas* canvas, const IrsCardViewModel* model) {
    draw_header(canvas, model->capture.protocol, mark_note(model));
    if(model->capture.is_decoded) {
        draw_decoded_summary(canvas, model);
    } else {
        draw_unrecognized_summary(canvas, model);
    }
}

/* ---- Bits ---- */

static void draw_group_bracket(Canvas* canvas, uint16_t first, uint16_t length, uint8_t cell) {
    const int32_t left = 1 + first * cell;
    const int32_t right = left + length * cell - 2;
    canvas_draw_line(canvas, left, BITS_BRACKET_Y + 1, right, BITS_BRACKET_Y + 1);
    canvas_draw_dot(canvas, left, BITS_BRACKET_Y);
    canvas_draw_dot(canvas, right, BITS_BRACKET_Y);
}

static void draw_group_value(Canvas* canvas, const IrsCardViewModel* model, uint8_t index) {
    const IrsProfile* profile = model->profile;
    const IrsBitGroup* group = &profile->groups[index];
    const IrsWire* wire = &model->capture.wire;
    const uint16_t length = irs_group_length(group, wire);
    char hex[HEX_MAX];
    char text[TEXT_MAX];

    if(group->is_unknown) {
        snprintf(text, sizeof(text), "%s: ?", group->label);
    } else if(irs_group_fits(profile, wire, index)) {
        hex_of(irs_group_value(profile, wire, index), length, hex, sizeof(hex));
        snprintf(text, sizeof(text), "%s: 0x%s", group->label, hex);
    } else {
        snprintf(text, sizeof(text), "%s: %u bits", group->label, (unsigned)length);
    }
    canvas_draw_str(canvas, 1, GROUP_VALUE_Y, text);
}

static const char* group_order_note(const IrsProfile* profile, const IrsBitGroup* group) {
    if(group->is_unknown) return "Not reported: shown as ?";
    if(group->length == 1) return "A single bit";
    return profile->fields_lsb_first ? "Sent LSB first" : "Sent MSB first";
}

static void draw_decoded_bits(Canvas* canvas, const IrsCardViewModel* model) {
    const IrsProfile* profile = model->profile;
    const IrsWire* wire = &model->capture.wire;
    const uint8_t index = model->bits_page;
    const IrsBitGroup* group = &profile->groups[index];
    const uint16_t length = irs_group_length(group, wire);

    draw_page_header(canvas, "Bits", index, profile->group_count);
    const StripSpec whole = {wire, NULL, profile, 0, wire->bit_count};
    draw_strip(canvas, BITS_STRIP_Y, &whole);
    draw_group_bracket(canvas, group->first_bit, length, cell_width(wire->bit_count));
    const StripSpec part = {wire, NULL, profile, group->first_bit, length};
    draw_strip(canvas, GROUP_STRIP_Y, &part);
    draw_group_value(canvas, model, index);
    canvas_draw_str(canvas, 1, GROUP_ORDER_Y, group_order_note(profile, group));
}

/* Kaseikyo and the rest: the firmware's numbers, without a frame layout. */
static void draw_fields_only(Canvas* canvas, const IrsCardViewModel* model) {
    draw_header(canvas, "Bits", NULL);
    draw_decoded_summary(canvas, model);
    irs_draw_lines(
        canvas,
        1,
        FIRST_LINE_Y + 2 * TEXT_LINE_H,
        TEXT_LINE_H,
        "IR School does not know\nhow this protocol lays\nout its bits.");
}

static uint16_t wire_byte_count(const IrsWire* wire) {
    return (wire->bit_count + BITS_PER_BYTE - 1) / BITS_PER_BYTE;
}

static uint8_t byte_page_count(const IrsWire* wire) {
    return (wire_byte_count(wire) + BYTES_PER_PAGE - 1) / BYTES_PER_PAGE;
}

static void draw_unrecognized_bits(Canvas* canvas, const IrsCardViewModel* model) {
    const IrsWire* wire = &model->capture.wire;
    const uint16_t byte_count = wire_byte_count(wire);
    const uint16_t first_byte = model->bits_page * BYTES_PER_PAGE;
    char text[TEXT_MAX];

    draw_page_header(canvas, "Bits", model->bits_page, byte_page_count(wire));
    for(uint8_t line = 0; line < BYTE_LINES; line++) {
        const uint16_t line_start = first_byte + line * BYTES_PER_LINE;
        if(line_start >= byte_count) break;
        irs_format_wire_bytes(wire, line_start, BYTES_PER_LINE, text, sizeof(text));
        canvas_draw_str(canvas, 1, WHY_FIRST_Y + line * TEXT_LINE_H, text);
    }
    const uint16_t last_byte = MIN(first_byte + BYTES_PER_PAGE, byte_count);
    snprintf(
        text,
        sizeof(text),
        "Bytes %u-%u of %u%s, in hex",
        (unsigned)first_byte + 1,
        (unsigned)last_byte,
        (unsigned)byte_count,
        model->guess.is_cut_short ? "+" : "");
    canvas_draw_str(canvas, 1, BYTES_FOOTER_Y, text);
}

static void draw_bits(Canvas* canvas, const IrsCardViewModel* model) {
    if(!has_frame(model)) {
        if(model->capture.is_decoded) {
            draw_fields_only(canvas, model);
        } else {
            draw_header(canvas, "Bits", NULL);
            irs_draw_lines(
                canvas, 1, WHY_FIRST_Y, TEXT_LINE_H, "The pulses gave no\nreadable bits.");
        }
    } else if(model->capture.is_decoded) {
        draw_decoded_bits(canvas, model);
    } else {
        draw_unrecognized_bits(canvas, model);
    }
}

/* ---- Pulses ---- */

static int32_t pulse_width_px(int32_t pulse_us) {
    const int32_t duration = pulse_us < 0 ? -pulse_us : pulse_us;
    return CLAMP(duration / WAVE_US_PER_PX, WAVE_MAX_PX, 1);
}

static int32_t wave_width_px(const IrsCapture* capture) {
    int32_t width = 0;
    for(uint16_t i = 0; i < capture->pulse_count; i++)
        width += pulse_width_px(capture->pulses[i]);
    return width;
}

/* A cut recording ends in a mark that scrolling must reach too. */
static int32_t wave_scroll_max(const IrsCapture* capture) {
    const int32_t mark = capture->pulses_truncated ? CUT_MARK_GAP + CUT_MARK_WIDTH : 0;
    return MAX(wave_width_px(capture) + mark - CONTENT_RIGHT, 0);
}

/* Bit cells line up with pulses only when each bit is one mark and one space. */
static int32_t data_start(const IrsCardViewModel* model) {
    const IrsWire* wire = &model->capture.wire;
    if(wire->bit_count == 0) return -1;
    if(wire->coding != IrsCodingDistance && wire->coding != IrsCodingWidth) return -1;
    return wire->header_mark_us ? HEADER_PULSES : 0;
}

static void draw_wave_segment(Canvas* canvas, int32_t x, int32_t width, bool is_high) {
    const int32_t left = MAX(x, 0);
    const int32_t right = MIN(x + width, CONTENT_RIGHT);
    const int32_t y = is_high ? WAVE_HIGH_Y : WAVE_LOW_Y;
    if(left > right) return;
    canvas_draw_line(canvas, left, y, right, y);
    if(x >= 0 && x <= CONTENT_RIGHT) canvas_draw_line(canvas, x, WAVE_HIGH_Y, x, WAVE_LOW_Y);
}

static void draw_label(Canvas* canvas, int32_t center, const char* label) {
    if(center < WAVE_LABEL_INSET || center > CONTENT_RIGHT - WAVE_LABEL_INSET) return;
    canvas_draw_str_aligned(canvas, center, WAVE_LABEL_Y, AlignCenter, AlignBottom, label);
}

/* Header and bit cells are each one mark and one space; labels go under the
 * middle of the pair. */
static void
    draw_cell_label(Canvas* canvas, const IrsCardViewModel* model, int32_t pulse, int32_t x) {
    const IrsCapture* capture = &model->capture;
    const int32_t start = data_start(model);
    if(start < 0 || pulse + 1 >= capture->pulse_count) return;
    const int32_t pair_width =
        pulse_width_px(capture->pulses[pulse]) + pulse_width_px(capture->pulses[pulse + 1]);
    const int32_t center = x + pair_width / 2;

    if(start == HEADER_PULSES && pulse == 0) {
        draw_label(canvas, center, "header");
        return;
    }
    const int32_t offset = pulse - start;
    if(offset < 0 || offset % PULSES_PER_BIT != 0) return;
    const int32_t bit_index = offset / PULSES_PER_BIT;
    if(bit_index >= capture->wire.bit_count) return;
    draw_label(canvas, center, irs_wire_bit(&capture->wire, bit_index) ? "1" : "0");
}

/* The receiver kept only the first IRS_PULSE_MAX pulses: say so where they end. */
static void draw_cut_mark(Canvas* canvas, int32_t wave_end) {
    const int32_t left = wave_end + CUT_MARK_GAP;
    if(left < 0 || left + CUT_MARK_WIDTH > CONTENT_RIGHT) return;
    canvas_draw_str(canvas, left, WAVE_LOW_Y, CUT_MARK_TEXT);
}

static void draw_wave(Canvas* canvas, const IrsCardViewModel* model) {
    const IrsCapture* capture = &model->capture;
    int32_t x = -model->wave_scroll_px;
    for(uint16_t i = 0; i < capture->pulse_count && x <= CONTENT_RIGHT; i++) {
        const int32_t width = pulse_width_px(capture->pulses[i]);
        if(x + width >= 0) draw_wave_segment(canvas, x, width, capture->pulses[i] > 0);
        draw_cell_label(canvas, model, i, x);
        x += width;
    }
    if(capture->pulses_truncated) draw_cut_mark(canvas, x);
}

static int32_t legend_half_px(int16_t half_us) {
    return MIN(pulse_width_px(half_us), LEGEND_HALF_MAX);
}

static void draw_legend_half(Canvas* canvas, int32_t x, int32_t width, bool is_high) {
    const int32_t y = is_high ? LEGEND_HIGH_Y : LEGEND_LOW_Y;
    canvas_draw_line(canvas, x, y, x + width, y);
}

/* What one bit cell looks like for this coding, at the scale of the wave. */
static void draw_shape(Canvas* canvas, int32_t x, const char* label, IrsBitShape shape) {
    canvas_draw_str(canvas, x, LEGEND_TEXT_Y, label);
    const int32_t left = x + LEGEND_SHAPE_GAP;
    const int32_t first = legend_half_px(shape.first_us);
    const int32_t second = legend_half_px(shape.second_us);
    canvas_draw_line(canvas, left, LEGEND_HIGH_Y, left, LEGEND_LOW_Y);
    draw_legend_half(canvas, left, first, shape.first_us > 0);
    canvas_draw_line(canvas, left + first, LEGEND_HIGH_Y, left + first, LEGEND_LOW_Y);
    draw_legend_half(canvas, left + first, second, shape.second_us > 0);
}

static void draw_scale(Canvas* canvas) {
    const int32_t right = SCALE_LEFT + SCALE_PX;
    canvas_draw_line(canvas, SCALE_LEFT, SCALE_Y, right, SCALE_Y);
    canvas_draw_line(canvas, SCALE_LEFT, SCALE_Y - 2, SCALE_LEFT, SCALE_Y + 2);
    canvas_draw_line(canvas, right, SCALE_Y - 2, right, SCALE_Y + 2);
    canvas_draw_str(canvas, right + SCALE_TEXT_GAP, LEGEND_TEXT_Y, "1 ms");
}

static bool shape_is_known(IrsBitShape shape) {
    return shape.first_us != 0 && shape.second_us != 0;
}

static void draw_legend(Canvas* canvas, const IrsCardViewModel* model) {
    const bool from_profile = model->capture.is_decoded;
    const IrsBitShape zero = from_profile ? model->profile->zero : model->guess.zero;
    const IrsBitShape one = from_profile ? model->profile->one : model->guess.one;
    if(shape_is_known(zero) && shape_is_known(one)) {
        draw_shape(canvas, LEGEND_ZERO_X, "0", zero);
        draw_shape(canvas, LEGEND_ONE_X, "1", one);
    }
    draw_scale(canvas);
}

static void draw_pulses(Canvas* canvas, const IrsCardViewModel* model) {
    draw_header(canvas, "Pulses", "< scroll >");
    draw_wave(canvas, model);
    draw_legend(canvas, model);
}

/* ---- Why ---- */

static void draw_why(Canvas* canvas, const IrsCardViewModel* model) {
    const IrsProfile* profile = model->profile;
    draw_page_header(canvas, "Why", model->why_page, profile->why_count);
    irs_draw_lines(canvas, 1, WHY_FIRST_Y, TEXT_LINE_H, profile->why_pages[model->why_page]);
}

/* ---- Compare ---- */

static void describe_code(
    const IrsCode* code,
    uint16_t bit_count,
    const char* prefix,
    char* out,
    size_t out_size) {
    if(!code->is_decoded) {
        snprintf(out, out_size, "%s: %u bits", prefix, (unsigned)bit_count);
        return;
    }
    char address[HEX_MAX];
    char command[HEX_MAX];
    hex_of(code->address, code->address_bits, address, sizeof(address));
    hex_of(code->command, code->command_bits, command, sizeof(command));
    snprintf(out, out_size, "%s: %s 0x%s 0x%s", prefix, code->protocol, address, command);
}

static void draw_compare_line(
    Canvas* canvas,
    int32_t y,
    const IrsCode* code,
    uint16_t bit_count,
    const char* prefix) {
    char text[TEXT_MAX];
    char without_protocol[TEXT_MAX];
    IrsCode bare = *code;
    describe_code(code, bit_count, prefix, text, sizeof(text));
    bare.protocol[0] = '\0';
    describe_code(&bare, bit_count, prefix, without_protocol, sizeof(without_protocol));
    irs_draw_fitting(canvas, 1, y, CONTENT_WIDTH, text, without_protocol);
}

/* Side by side bits need two decoded frames of one layout that fit the width. */
static bool can_compare_strips(const IrsCardViewModel* model) {
    const IrsWire* latest = &model->capture.wire;
    return model->comparison.same_protocol && model->comparison.is_decoded &&
           latest->bit_count > 0 && latest->bit_count == model->marked_wire.bit_count &&
           latest->bit_count <= CONTENT_WIDTH;
}

static void draw_diff_ticks(Canvas* canvas, const IrsWire* a, const IrsWire* b) {
    const uint8_t cell = cell_width(a->bit_count);
    for(uint16_t i = 0; i < a->bit_count; i++) {
        if(irs_wire_bit(a, i) != irs_wire_bit(b, i))
            canvas_draw_box(
                canvas, 1 + i * cell, COMPARE_DIFF_Y, MAX(cell - 1, 1), DIFF_TICK_HEIGHT);
    }
}

static void draw_compare(Canvas* canvas, const IrsCardViewModel* model) {
    const IrsWire* latest = &model->capture.wire;
    const IrsWire* marked = &model->marked_wire;

    const bool has_strips = can_compare_strips(model);
    draw_header(canvas, "Compare", has_strips ? "top: marked" : NULL);
    if(has_strips) {
        const StripSpec marked_strip = {marked, latest, model->profile, 0, marked->bit_count};
        const StripSpec latest_strip = {latest, marked, model->profile, 0, latest->bit_count};
        draw_strip(canvas, COMPARE_MARKED_Y, &marked_strip);
        draw_strip(canvas, COMPARE_LATEST_Y, &latest_strip);
        draw_diff_ticks(canvas, marked, latest);
    } else {
        const IrsCode latest_code = irs_code_from_capture(&model->capture);
        draw_compare_line(canvas, FIRST_LINE_Y, &model->marked_code, marked->bit_count, "Marked");
        draw_compare_line(
            canvas, FIRST_LINE_Y + TEXT_LINE_H, &latest_code, latest->bit_count, "Latest");
    }
    irs_draw_lines(canvas, 1, COMPARE_SENTENCE_Y, TEXT_LINE_H, model->sentence);
}

/* ---- View ---- */

static void card_view_draw(Canvas* canvas, void* _model) {
    const IrsCardViewModel* model = _model;
    if(!model->profile) return;

    switch(model->layer) {
    case IrsLayerBits:
        draw_bits(canvas, model);
        break;
    case IrsLayerPulses:
        draw_pulses(canvas, model);
        break;
    case IrsLayerWhy:
        draw_why(canvas, model);
        break;
    case IrsLayerCompare:
        draw_compare(canvas, model);
        break;
    default:
        draw_summary(canvas, model);
        break;
    }
    elements_scrollbar(canvas, model->layer, layer_count(model));
}

static uint8_t bits_page_count(const IrsCardViewModel* model) {
    if(!has_frame(model)) return 1;
    if(model->capture.is_decoded) return model->profile->group_count;
    return byte_page_count(&model->capture.wire);
}

static uint8_t step(uint8_t value, uint8_t count, int8_t direction) {
    return count ? (value + count + direction) % count : 0;
}

static void change_layer(IrsCardViewModel* model, int8_t direction) {
    model->layer = step(model->layer, layer_count(model), direction);
}

static void move_within_layer(IrsCardViewModel* model, int8_t direction) {
    if(model->layer == IrsLayerPulses) {
        const int32_t scroll = model->wave_scroll_px + direction * WAVE_SCROLL_PX;
        model->wave_scroll_px = CLAMP(scroll, wave_scroll_max(&model->capture), 0);
    } else if(model->layer == IrsLayerWhy) {
        model->why_page = step(model->why_page, model->profile->why_count, direction);
    } else if(model->layer == IrsLayerBits) {
        model->bits_page = step(model->bits_page, bits_page_count(model), direction);
    }
}

static bool card_view_input(InputEvent* event, void* context) {
    IrsCardView* card_view = context;
    if(event->key == InputKeyBack) return false;
    if(event->key == InputKeyOk) {
        if(event->type == InputTypeShort)
            card_view->callback(IrsEventToggleMark, card_view->context);
        return true;
    }
    if(event->type != InputTypeShort && event->type != InputTypeRepeat) return false;

    const int8_t direction = (event->key == InputKeyDown || event->key == InputKeyRight) ? 1 : -1;
    const bool is_vertical = event->key == InputKeyUp || event->key == InputKeyDown;
    with_view_model(
        card_view->view,
        IrsCardViewModel * model,
        {
            if(is_vertical) {
                change_layer(model, direction);
            } else {
                move_within_layer(model, direction);
            }
        },
        true);
    return true;
}

IrsCardView* irs_card_view_alloc(IrsCardViewCallback callback, void* context) {
    IrsCardView* card_view = malloc(sizeof(IrsCardView));
    card_view->callback = callback;
    card_view->context = context;
    card_view->view = view_alloc();
    view_allocate_model(card_view->view, ViewModelTypeLocking, sizeof(IrsCardViewModel));
    view_set_context(card_view->view, card_view);
    view_set_draw_callback(card_view->view, card_view_draw);
    view_set_input_callback(card_view->view, card_view_input);
    return card_view;
}

void irs_card_view_free(IrsCardView* card_view) {
    view_free(card_view->view);
    free(card_view);
}

View* irs_card_view_get_view(IrsCardView* card_view) {
    return card_view->view;
}

void irs_card_view_show_summary(IrsCardView* card_view) {
    with_view_model(
        card_view->view, IrsCardViewModel * model, { model->layer = IrsLayerSummary; }, true);
}

static void set_comparison(IrsCardViewModel* model, const IrsCapture* marked) {
    irs_compare(marked, &model->capture, &model->comparison);
    irs_compare_sentence(&model->comparison, model->sentence, sizeof(model->sentence));
    model->marked_code = irs_code_from_capture(marked);
    model->marked_wire = marked->wire;
    model->has_comparison = true;
    if(model->comparison.same_protocol) model->layer = IrsLayerCompare;
}

static void clear_comparison(IrsCardViewModel* model) {
    model->has_comparison = false;
    if(model->layer == IrsLayerCompare) model->layer = IrsLayerSummary;
}

/* Copies the capture and what is derived from it alone. */
static void take_capture(IrsCardViewModel* model, const IrsCapture* capture) {
    model->capture = *capture;
    model->profile = irs_profile_find(capture->protocol);
    if(capture->is_decoded) {
        memset(&model->guess, 0, sizeof(model->guess));
    } else {
        irs_guess(capture, &model->guess);
    }
}

void irs_card_view_set_capture(
    IrsCardView* card_view,
    const IrsCapture* capture,
    const IrsCapture* marked) {
    with_view_model(
        card_view->view,
        IrsCardViewModel * model,
        {
            take_capture(model, capture);
            model->bits_page = 0;
            model->why_page = 0;
            model->wave_scroll_px = 0;
            model->is_marked = false;
            if(marked) {
                set_comparison(model, marked);
            } else {
                clear_comparison(model);
            }
        },
        true);
}

void irs_card_view_update_capture(IrsCardView* card_view, const IrsCapture* capture) {
    with_view_model(
        card_view->view,
        IrsCardViewModel * model,
        {
            take_capture(model, capture);
            model->wave_scroll_px = MIN(model->wave_scroll_px, wave_scroll_max(capture));
        },
        true);
}

bool irs_card_view_toggle_mark(IrsCardView* card_view, IrsCapture* marked) {
    bool is_marked = false;
    with_view_model(
        card_view->view,
        IrsCardViewModel * model,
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
