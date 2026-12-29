#include "screens.h"

#include <furi.h>
#include <assets_icons.h>
#include <subghz_wardriving_icons.h>

#define TEXT_LINES  4
#define TEXT_PIECES (TEXT_LINES * 2)
#define TEXT_WIDTH  121 // the scrollbar is right of it
#define TEXT_GAP    6
#define NAME_CHARS  48 // more than fit into a line

void subghz_screen_draw_sending(Canvas* canvas) {
    ink_busy(canvas, 2, 55, 58, furi_get_tick() / 100);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 126, 61, AlignRight, AlignBottom, "Release to stop");
}

// A long name is worth more than bold type and a space before the modulation
static void draw_name_header(Canvas* canvas, const char* title, const char* info) {
    canvas_set_font(canvas, FontPrimary);
    const int32_t bold = canvas_string_width(canvas, title);
    canvas_set_font(canvas, FontSecondary);
    if(bold + canvas_string_width(canvas, info) <= INK_W - 8) {
        ink_header(canvas, title, info);
        return;
    }

    char tight[24];
    size_t length = 0;
    for(const char* c = info; *c && (length < sizeof(tight) - 1); c++) {
        if(*c != ' ') tight[length++] = *c;
    }
    tight[length] = '\0';
    if(canvas_string_width(canvas, title) + canvas_string_width(canvas, tight) > INK_W - 6) {
        tight[strcspn(info, " ")] = '\0';
    }
    ink_header(canvas, NULL, tight);
    canvas_set_font(canvas, FontSecondary);
    ink_str_fit(canvas, 1, 10, title, INK_W - 6 - canvas_string_width(canvas, tight));
}

// A stretch of text, not terminated
typedef struct {
    char* start;
    size_t length;
    bool joined; // to the one before, in the same line
} TextPiece;

static int32_t text_piece_width(Canvas* canvas, const TextPiece* piece) {
    const char next = piece->start[piece->length];
    piece->start[piece->length] = '\0';
    const int32_t width = canvas_string_width(canvas, piece->start);
    piece->start[piece->length] = next;
    return width;
}

// The same with single spaces and without "0x"
static void text_compact(char* line) {
    char* out = line;
    for(const char* in = line; *in; in++) {
        if((in[0] == ' ') && ((in[1] == ' ') || (in[1] == '\0'))) continue;
        if((in[0] == '0') && (in[1] == 'x')) {
            in++;
            continue;
        }
        *out++ = *in;
    }
    *out = '\0';
}

// What fits into one line, up to a space if there is one
static TextPiece text_piece_cut(Canvas* canvas, char* line) {
    // Letter by letter first: measuring a long key as a whole for every letter less takes too long
    TextPiece piece = {.start = line};
    for(size_t width = 0; line[piece.length] && (width <= TEXT_WIDTH + 2); piece.length++) {
        width += canvas_glyph_width(canvas, (uint8_t)line[piece.length]);
    }
    while(text_piece_width(canvas, &piece) > TEXT_WIDTH) {
        piece.length--;
    }
    if(!line[piece.length]) return piece;

    size_t space = piece.length;
    while(space && (line[space] != ' ')) {
        space--;
    }
    if(space) piece.length = space;
    return piece;
}

// Cuts the lines of text into pieces that fit. Returns how many there are
static size_t text_wrap(Canvas* canvas, char* text, TextPiece* pieces) {
    size_t count = 0;
    while(*text && (count < TEXT_PIECES)) {
        char* line = text;
        text += strcspn(text, "\r\n");
        if(*text) *text++ = '\0';
        if(canvas_string_width(canvas, line) > TEXT_WIDTH) text_compact(line);

        // A long key leaves the last line to what comes after it
        for(size_t i = 0; *line && (i < TEXT_LINES - 1) && (count < TEXT_PIECES); i++) {
            pieces[count] = text_piece_cut(canvas, line);
            line += pieces[count++].length;
            line += strspn(line, " ");
        }
    }
    return count;
}

// Lets short pieces share a line, from the last one up, until all fit. Returns the number of lines
static int32_t text_join(Canvas* canvas, TextPiece* pieces, size_t count) {
    int32_t lines = count;
    int32_t below = 0; // width of what is already joined to the piece below
    for(size_t i = count; (i > 1) && (lines > TEXT_LINES); i--) {
        TextPiece* piece = &pieces[i - 1];
        const int32_t width = text_piece_width(canvas, piece) + below;
        piece->joined = text_piece_width(canvas, piece - 1) + TEXT_GAP + width <= TEXT_WIDTH;
        below = piece->joined ? TEXT_GAP + width : 0;
        if(piece->joined) lines--;
    }
    return lines;
}

// The text of a decoder is made for its own screen: lines can be too wide for this one, and there
// can be more than fit. Wide ones are made shorter, then wrapped, and short ones share a line
static void draw_text(Canvas* canvas, const char* text) {
    char copy[sizeof(((SubGhzPanelModel*)NULL)->text)];
    TextPiece pieces[TEXT_PIECES];
    canvas_set_font(canvas, FontSecondary);
    strlcpy(copy, text, sizeof(copy));
    const size_t count = text_wrap(canvas, copy, pieces);
    const int32_t lines = text_join(canvas, pieces, count);

    // The first line is the raw key, and the ones after it say what is in it. So that is what goes
    // if there are still too many: the first rows are above the screen
    int32_t row = MIN(TEXT_LINES - lines, 0) - 1;
    int32_t x = 2;
    for(size_t i = 0; i < count; i++) {
        if(!pieces[i].joined) {
            x = 2;
            row++;
        }
        if(row < 0) continue;
        const int32_t width = text_piece_width(canvas, &pieces[i]);
        // The next piece may start right behind it, and it comes later
        char* end = &pieces[i].start[pieces[i].length];
        const char next_char = *end;
        *end = '\0';
        canvas_draw_str(canvas, x, 23 + row * 9, pieces[i].start);
        *end = next_char;
        x += width + TEXT_GAP;
    }
}

static void draw_menu_row(
    Canvas* canvas,
    const SubGhzPanelModel* model,
    uint8_t row,
    const Icon* icon,
    const char* label) {
    const int32_t y = INK_BODY_Y + row * INK_ROW_H;
    canvas_draw_icon(canvas, 3, y + 1, icon);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 17, y + 9, label);
    if(row == model->list.selected) ink_focus(canvas, 0, y, INK_W, INK_ROW_H);
}

void subghz_screen_start(Canvas* canvas, const SubGhzPanelModel* model) {
    ink_header_tab(canvas, "WarDriving", "GPS");
    draw_menu_row(canvas, model, 0, &I_sub1_10px, "Read");
    draw_menu_row(canvas, model, 1, &I_dir_10px, "Saved");
    draw_menu_row(canvas, model, 2, &I_settings_10px, "Radio Settings");

    const char* gps = subghz_gps_answer_title(model->gps.state);
    char footer[40];
    snprintf(footer, sizeof(footer), "%s%s", strncmp(gps, "GPS", 3) ? "GPS: " : "", gps);
    ink_footer(canvas, footer);
}

void subghz_screen_gps(Canvas* canvas, const SubGhzPanelModel* model) {
    const SubGhzGpsTime* time = &model->gps.time;
    const bool module = subghz_gps_is_wired(model->source.protocol);
    char info[24];
    if((model->gps.state == SubGhzGpsStateReady) && (time->hour >= 0)) {
        snprintf(
            info,
            sizeof(info),
            "%02d:%02d:%02d%s",
            time->hour,
            time->minute,
            time->second,
            module ? " UTC" : "");
    } else if(module) {
        snprintf(
            info,
            sizeof(info),
            "%s, %lu baud",
            (model->source.protocol == SubGhzGpsProtocolUbox) ? "Ubox" : "NMEA",
            model->source.baudrate);
    } else {
        strlcpy(
            info,
            (model->source.protocol == SubGhzGpsProtocolRpc) ? "Phone" : "Off",
            sizeof(info));
    }
    ink_header(canvas, "GPS", info);
    subghz_gps_answer_draw(canvas, &model->gps, &model->source);
    ink_keys(
        canvas,
        NULL,
        "Settings",
        (model->gps.state == SubGhzGpsStateUnreadable) ? "Next baud" : NULL);
}

void subghz_screen_signal(Canvas* canvas, const SubGhzPanelModel* model) {
    draw_name_header(canvas, model->title, model->info);
    draw_text(canvas, model->text);
    ink_scrollbar(canvas, &model->list, model->count, 1);
    if(model->sending) {
        subghz_screen_draw_sending(canvas);
    } else {
        ink_keys(canvas, "Geo", model->can_send ? "Send" : NULL, model->can_save ? "Save" : NULL);
    }
}

void subghz_screen_emulate(Canvas* canvas, const SubGhzPanelModel* model) {
    draw_name_header(canvas, model->title, model->info);
    draw_text(canvas, model->text);
    if(model->sending) {
        subghz_screen_draw_sending(canvas);
    } else if(model->can_send) {
        ink_keys(canvas, NULL, "Send", NULL);
        canvas_draw_str(canvas, 2, 61, model->external ? "Radio Ext" : "Radio Int");
    }
}

static void draw_dial(Canvas* canvas, int32_t x, int32_t y, SubGhzGeoDirection direction) {
    // North is up. Eight fixed arrows, as many as there are names
    static const int8_t arrows[][6] = {
        {0, -7, -4, 3, 4, 3},
        {5, -5, -5, 0, 0, 5},
        {7, 0, -3, -4, -3, 4},
        {5, 5, 0, -5, -5, 0},
        {0, 7, 4, -3, -4, -3},
        {-5, 5, 5, 0, 0, -5},
        {-7, 0, 3, 4, 3, -4},
        {-5, -5, 0, 5, 5, 0},
    };
    canvas_draw_circle(canvas, x, y, 10);
    canvas_draw_box(canvas, x, y - 12, 1, 4);
    if(direction >= SubGhzGeoDirectionNone) return;

    const int8_t* arrow = arrows[direction];
    for(int32_t i = 0; i <= 10; i++) {
        canvas_draw_line(
            canvas,
            x + arrow[0],
            y + arrow[1],
            x + arrow[2] + (arrow[4] - arrow[2]) * i / 10,
            y + arrow[3] + (arrow[5] - arrow[3]) * i / 10);
    }
}

typedef struct {
    SubGhzGeoDirection direction;
    char distance[8];
    char unit[8]; // and the direction, which is unknown when standing on the spot
} WayText;

static WayText format_way(const SubGhzPanelModel* model) {
    const SubGhzGeoWay way = subghz_geo_way(model->gps.here, model->heard);
    const char* name = subghz_geo_direction_name(way.direction);
    WayText text = {.direction = way.direction};
    const char* unit =
        subghz_geo_format_distance(text.distance, sizeof(text.distance), way.meters);
    snprintf(text.unit, sizeof(text.unit), "%s%s%s", unit, *name ? " " : "", name);
    return text;
}

void subghz_screen_geo(Canvas* canvas, const SubGhzPanelModel* model) {
    ink_header(canvas, "Geo", model->info);
    if(!subghz_geo_is_known(model->heard)) {
        ink_verdict(canvas, InkGlyphCross, "No position", "None was stored", "with this signal");
        return;
    }

    if(model->gps.state == SubGhzGpsStateReady) {
        const WayText way = format_way(model);
        // Five digits need its place
        if(strlen(way.distance) < 5) draw_dial(canvas, 15, 32, way.direction);
        ink_reading(canvas, 34, way.distance, way.unit);
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, 76, 46, AlignCenter, AlignBottom, "to where you heard it");
    } else if(model->gps.state == SubGhzGpsStateOff) {
        ink_verdict(canvas, InkGlyphNone, "GPS is off", "Turn it on to see", "how far away it is");
    } else {
        subghz_gps_answer_draw(canvas, &model->gps, &model->source);
    }

    char footer[32];
    snprintf(
        footer,
        sizeof(footer),
        "%.6f, %.6f",
        (double)model->heard.latitude,
        (double)model->heard.longitude);
    ink_footer(canvas, footer);
}

// The end of a name tells autosaved files apart, so it is the front that gives way
static void draw_file_header(Canvas* canvas, const char* name) {
    canvas_set_font(canvas, FontPrimary);
    if(canvas_string_width(canvas, name) <= INK_W - 4) {
        ink_header(canvas, name, NULL);
        return;
    }
    ink_header(canvas, NULL, NULL);
    canvas_set_font(canvas, FontSecondary);
    int32_t x = 2;
    int32_t width = canvas_string_width(canvas, name);
    if(width > INK_W - 4) {
        canvas_draw_str(canvas, x, 10, "..");
        x += 6;
        while(width > INK_W - 12) {
            width -= canvas_glyph_width(canvas, (uint8_t)*name++);
        }
    }
    canvas_draw_str(canvas, x, 10, name);
}

void subghz_screen_file(Canvas* canvas, const SubGhzPanelModel* model) {
    static const char* const rows[] = {"Emulate", "Rename", "Delete", "Geo"};
    char value[16] = "";
    if((model->gps.state == SubGhzGpsStateReady) && subghz_geo_is_known(model->heard)) {
        const WayText way = format_way(model);
        snprintf(value, sizeof(value), "%s %s", way.distance, way.unit);
    }

    draw_file_header(canvas, model->title);
    for(size_t i = 0; i < COUNT_OF(rows); i++) {
        const bool last = i == COUNT_OF(rows) - 1;
        ink_row(
            canvas,
            i,
            i == model->list.selected,
            InkGlyphNone,
            rows[i],
            last ? value : NULL,
            false);
    }
}

void subghz_screen_delete(Canvas* canvas, const SubGhzPanelModel* model) {
    // The room ink_verdict has for a line
    const int32_t width = INK_W - 28;
    char line1[NAME_CHARS];
    const char* line2 = model->info;
    strlcpy(line1, model->text, sizeof(line1));
    canvas_set_font(canvas, FontSecondary);
    size_t length = strlen(line1);
    while(length && (canvas_string_width(canvas, line1) > width)) {
        line1[--length] = '\0';
    }
    if(model->text[length]) {
        // All of it, over both lines, as a name can be all that tells two files apart
        const char* dash = strrchr(line1, '-');
        if(dash && (canvas_string_width(canvas, &model->text[dash - line1]) <= width)) {
            length = dash - line1;
            line1[length] = '\0';
        }
        line2 = &model->text[length];
    }

    ink_header(canvas, "Delete file?", NULL);
    ink_verdict(canvas, InkGlyphUnknown, model->title, line1, line2);
    ink_keys(canvas, "Cancel", NULL, "Delete");
}

void subghz_screen_lose(Canvas* canvas, const SubGhzPanelModel* model) {
    char text[24];
    snprintf(text, sizeof(text), "%u signal%s", model->count, (model->count == 1) ? "" : "s");
    ink_header(canvas, model->leaves ? "Leave Read?" : "Clear list?", text);

    snprintf(text, sizeof(text), "%u not saved", model->unsaved);
    if(model->saving) {
        ink_verdict(canvas, InkGlyphFile, "Saving...", text, NULL);
        return;
    }
    ink_verdict(
        canvas,
        InkGlyphUnknown,
        text,
        model->leaves ? "Hold Right to leave" : "Hold Right to clear",
        (model->unsaved == 1) ? "and lose it" : "and lose them");
    const char* right = model->leaves ? "Exit" : "Clear";
    if(model->hold.down) {
        ink_keys_hold(canvas, right, ink_hold_progress(&model->hold, furi_get_tick()));
    } else {
        // "Clear" leaves less room than "Exit"
        ink_keys(canvas, "Cancel", model->leaves ? "Save all" : "Save", right);
    }
}

void subghz_screen_not_sent(Canvas* canvas, const SubGhzPanelModel* model) {
    char line1[NAME_CHARS];
    const size_t length = strcspn(model->text, "\n");
    strlcpy(line1, model->text, MIN(length + 1, sizeof(line1)));
    ink_header(canvas, "Not sent", model->info);
    ink_verdict_text(
        canvas, 2, 80, model->title, line1, model->text[length] ? &model->text[length + 1] : NULL);
    canvas_draw_icon(canvas, 83, 15, &I_WarningDolphinFlip_45x42);
    ink_keys(canvas, "Back", NULL, NULL);
}

void subghz_screen_no_keys(Canvas* canvas, const SubGhzPanelModel* model) {
    UNUSED(model);
    // No header, the picture needs the height
    canvas_draw_icon(canvas, 1, 3, &I_SDQuestion_35x43);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 41, 12, "No key database");
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, 41, 24, "Check the SD card.");
    canvas_draw_str(canvas, 41, 34, "Some signals can't");
    canvas_draw_str(canvas, 41, 44, "be decoded.");
    ink_keys(canvas, "Exit", NULL, "Continue");
}
