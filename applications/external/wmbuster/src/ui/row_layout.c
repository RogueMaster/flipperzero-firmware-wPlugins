#include "row_layout.h"

#include <string.h>

/* "2026-02-09 08:59:59" */
static bool is_date_with_seconds(const char* s) {
    static const char form[] = "dddd-dd-dd dd:dd:dd";
    for(size_t i = 0; i < sizeof(form); i++) {
        if(form[i] == 'd' ? s[i] < '0' || s[i] > '9' : s[i] != form[i]) return false;
    }
    return true;
}

DetailRow row_shown(const DetailRow* row) {
    static const char date_time[] = "DateTime";
    DetailRow r = *row;
    if(!strncmp(r.label, date_time, sizeof(date_time) - 1))
        memmove(r.label, r.label + 4, strlen(r.label + 4) + 1);
    if(is_date_with_seconds(r.value)) r.value[16] = 0;
    return r;
}

RowStyle row_style(const DetailRow* shown, int width, RowWidth measure, void* ctx) {
    if(!shown->label[0]) return RowNote;
    const int label_room = width - ROW_GAP - measure(ctx, false, shown->value);
    if(measure(ctx, true, shown->label) <= label_room) return RowBold;
    if(measure(ctx, false, shown->label) <= label_room) return RowThin;
    return RowSplit;
}

size_t row_lines(const DetailRow* rows, size_t n, int width, RowWidth measure, void* ctx) {
    size_t lines = n;
    for(size_t i = 0; i < n; i++) {
        const DetailRow r = row_shown(&rows[i]);
        if(row_style(&r, width, measure, ctx) == RowSplit) lines++;
    }
    return lines;
}
