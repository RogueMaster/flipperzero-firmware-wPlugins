#include "sniffer_card_result_draw.h"

#include <string.h>

bool sniffer_card_result_scroll(SnifferCardResult* result, int32_t delta) {
    const int32_t last = result->row_count - INK_ROWS_KEYS;
    const int32_t offset = result->offset + delta;

    if(offset < 0 || offset > last) return false;

    result->offset = offset;
    return true;
}

static void sniffer_card_result_draw_rows(Canvas* canvas, const SnifferCardResult* result) {
    const bool scrollbar = result->row_count > INK_ROWS_KEYS;

    // No row is ever selected: they are there to be read, and no key acts on a single one.
    for(uint8_t slot = 0; slot < INK_ROWS_KEYS; slot++) {
        const uint8_t index = result->offset + slot;
        if(index >= result->row_count) break;

        const SnifferCardResultRow* row = &result->rows[index];
        ink_row(canvas, slot, false, row->glyph, row->label, row->value, scrollbar);
    }

    const InkList list = {.offset = result->offset};
    ink_scrollbar(canvas, &list, result->row_count, INK_ROWS_KEYS);
}

static void sniffer_card_result_draw_verdict(Canvas* canvas, const SnifferCardResult* result) {
    char line1[sizeof(result->detail)];
    strlcpy(line1, result->detail, sizeof(line1));

    char* line2 = strchr(line1, '\n');
    if(line2) *line2++ = '\0';

    ink_verdict(canvas, result->glyph, result->title, line1, line2);
}

void sniffer_card_result_draw(Canvas* canvas, const SnifferCardResult* result) {
    ink_header(canvas, result->header, result->info);

    if(result->row_count > 0) {
        sniffer_card_result_draw_rows(canvas, result);
    } else {
        sniffer_card_result_draw_verdict(canvas, result);
    }

    ink_keys(canvas, result->left.label, result->ok.label, result->right.label);
}
