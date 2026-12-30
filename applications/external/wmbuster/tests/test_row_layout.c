/* Host tests for the rows of the Data and Encrypted pages, with the widths of
 * the Flipper's own fonts. The rows are those of public wmbusmeters telegrams. */

#include "../src/ui/row_layout.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

static int failures = 0;

#define CHECK(cond)                                                \
    do {                                                           \
        if(!(cond)) {                                              \
            printf("FAIL %s:%d: %s\n", __func__, __LINE__, #cond); \
            failures++;                                            \
        }                                                          \
    } while(0)

/* FontPrimary (helvB08) and FontSecondary (haxrcorp4089) of the firmware, from
 * ' ' to '~': the step to the next character, and the width of the last one. */
static const uint8_t bold_step[95] = {
    3, 4, 5, 6, 6, 8, 8, 3,  4,  4, 4, 6, 3, 5, 3, 4, 6, 6, 6, 6, 6, 6,  6, 6,
    6, 6, 3, 3, 5, 6, 5, 6,  11, 8, 7, 8, 7, 6, 6, 8, 7, 3, 6, 7, 6, 10, 8, 8,
    7, 8, 7, 7, 7, 7, 8, 11, 8,  9, 7, 4, 4, 4, 5, 6, 3, 6, 6, 5, 6, 6,  4, 6,
    6, 3, 3, 6, 3, 9, 6, 6,  6,  6, 4, 6, 4, 6, 6, 8, 7, 6, 6, 5, 3, 5,  6,
};
static const uint8_t bold_last[95] = {
    3, 3, 4, 6, 5, 7, 7, 2,  3,  3, 3, 6, 2, 4, 2, 4, 5, 4, 5, 5, 6, 5, 5, 5,
    5, 5, 2, 2, 4, 5, 4, 5,  10, 7, 6, 7, 6, 5, 5, 7, 6, 2, 5, 7, 5, 9, 7, 7,
    6, 7, 6, 6, 6, 6, 7, 10, 7,  8, 6, 3, 4, 3, 4, 6, 2, 6, 5, 4, 5, 5, 4, 5,
    5, 2, 2, 6, 2, 8, 5, 5,  5,  5, 4, 5, 3, 5, 5, 7, 6, 5, 5, 4, 2, 4, 5,
};
static const uint8_t thin_step[95] = {
    2, 2, 4, 6, 6, 8, 7, 2, 4, 4, 6, 6, 3, 6, 2, 8, 6, 3, 6, 6, 6, 6, 6, 6, 6, 6, 2, 3, 4, 6, 4, 6,
    9, 6, 6, 6, 6, 6, 6, 6, 6, 2, 6, 6, 6, 8, 6, 6, 6, 6, 6, 6, 6, 6, 6, 8, 6, 6, 6, 4, 8, 4, 6, 6,
    4, 5, 5, 5, 5, 5, 3, 5, 5, 2, 3, 5, 2, 8, 5, 5, 5, 5, 4, 4, 4, 5, 5, 8, 5, 5, 5, 4, 2, 4, 7,
};
static const uint8_t thin_last[95] = {
    2, 1, 3, 5, 5, 7, 6, 1, 3, 3, 5, 5, 2, 5, 1, 7, 5, 2, 5, 5, 5, 5, 5, 5, 5, 5, 1, 2, 3, 5, 3, 5,
    8, 5, 5, 5, 5, 5, 5, 5, 5, 1, 5, 5, 5, 7, 5, 5, 5, 5, 5, 5, 5, 5, 5, 7, 5, 5, 5, 3, 7, 3, 5, 5,
    3, 4, 4, 4, 4, 4, 2, 4, 4, 1, 2, 4, 1, 7, 4, 4, 4, 4, 3, 3, 3, 4, 4, 7, 4, 4, 4, 3, 1, 3, 6,
};

/* As u8g2_GetStrWidth, which canvas_string_width calls. */
static int measure(void* ctx, bool bold, const char* s) {
    (void)ctx;
    const uint8_t* step = bold ? bold_step : thin_step;
    const uint8_t* last = bold ? bold_last : thin_last;
    int w = 0;
    for(; *s; s++)
        w += s[1] ? step[*s - ' '] : last[*s - ' '];
    return w;
}

/* From x = 2 to the right edge: with a scrollbar and without one. */
#define WITH_BAR 120
#define NO_BAR   124

static DetailRow row(const char* label, const char* value) {
    DetailRow r;
    snprintf(r.label, sizeof(r.label), "%s", label);
    snprintf(r.value, sizeof(r.value), "%s", value);
    return r;
}

/* The style of a row, which must be worded `label`, `value` and fit. */
static RowStyle shown_as(
    const char* in_label,
    const char* in_value,
    const char* label,
    const char* value,
    int width) {
    DetailRow in = row(in_label, in_value);
    DetailRow r = row_shown(&in);
    if(strcmp(r.label, label) || strcmp(r.value, value)) {
        printf("FAIL %s  %s: shown as %s  %s\n", in_label, in_value, r.label, r.value);
        failures++;
    }
    RowStyle s = row_style(&r, width, measure, NULL);
    int lw = measure(NULL, s != RowThin, r.label), vw = measure(NULL, false, r.value);
    if(s == RowBold || s == RowThin)
        CHECK(lw + ROW_GAP + vw <= width);
    else
        CHECK(lw <= width && vw <= width);
    return s;
}

static RowStyle same(const char* label, const char* value) {
    return shown_as(label, value, label, value, WITH_BAR);
}

static void test_dates(void) {
    CHECK(
        shown_as("DateTime", "2026-02-09 08:59:59", "Time", "2026-02-09 08:59", WITH_BAR) ==
        RowBold);
    CHECK(
        shown_as("DateTime", "2026-02-09 09:41", "Time", "2026-02-09 09:41", WITH_BAR) == RowBold);
    CHECK(shown_as("Time", "2026-10-14 17:36", "Time", "2026-10-14 17:36", WITH_BAR) == RowBold);
    /* The marks stay. */
    CHECK(
        shown_as("DateTime#1", "2025-12-31 23:59", "Time#1", "2025-12-31 23:59", WITH_BAR) ==
        RowBold);
    CHECK(
        shown_as("DateTime#1", "2025-07-01 00:00", "Time#1", "2025-07-01 00:00", WITH_BAR) ==
        RowThin);
    CHECK(
        shown_as("DateTimeErr", "2000-01-01 00:00", "TimeErr", "2000-01-01 00:00", WITH_BAR) ==
        RowThin);
    shown_as("DateTime*", "2000-01-01 00:00", "Time*", "2000-01-01 00:00", WITH_BAR);
    /* Digits differ in width: the same label once beside, once above. */
    CHECK(
        shown_as("DateTime#2", "2022-12-31 23:59", "Time#2", "2022-12-31 23:59", WITH_BAR) ==
        RowThin);
    CHECK(
        shown_as("DateTime#2", "2022-04-30 23:59", "Time#2", "2022-04-30 23:59", WITH_BAR) ==
        RowSplit);
}

static void test_only_dates_are_reworded(void) {
    static const char* const values[] = {
        "2026-02-09",
        "08:59:59",
        "2026-02-09 08:59:5",
        "2026-02-09T08:59:59",
        "2026-02-09 08:59 59",
        "20.1 C 08:59:59 xyz",
        "1234567890123456789",
        ""};
    for(size_t i = 0; i < sizeof(values) / sizeof(values[0]); i++) {
        shown_as("Time", values[i], "Time", values[i], WITH_BAR);
        shown_as("", values[i], "", values[i], WITH_BAR);
    }
    same("Date", "2026-02-09");
    same("DateTim", "1");
    same("UpdateTime", "1");
}

static void test_labels_stay_whole(void) {
    CHECK(same("ExtTempMin", "20.91 C") == RowBold);
    CHECK(same("ExtTempMax", "20.98 C") == RowBold);
    CHECK(same("HumidityMin", "35.8 %RH") == RowBold);
    CHECK(same("VolFlowMax", "0.859 m^3/h") == RowThin);
    CHECK(same("Volume#1U1", "25441.75 m^3") == RowThin);
    CHECK(same("EnhancedID", "305757224596507001") == RowSplit);
    CHECK(same("EnMin#29T1", "4398046512.644 kJ") == RowSplit);
    CHECK(same("", "Waiting for packet") == RowNote);
}

/* Down to the last pixel, for every value length and both widths. */
static void test_edges(void) {
    static const char* const labels[] = {"Time#1", "VolFlowMax", "EnhancedID", "WWWWWWWWWWW"};
    char value[20];
    for(size_t l = 0; l < sizeof(labels) / sizeof(labels[0]); l++)
        for(size_t n = 1; n < sizeof(value); n++) {
            memset(value, '8', n);
            value[n] = 0;
            DetailRow in = row(labels[l], value), r = row_shown(&in);
            const int bold = measure(NULL, true, r.label) + ROW_GAP + measure(NULL, false, value);
            const int thin = measure(NULL, false, r.label) + ROW_GAP + measure(NULL, false, value);
            CHECK(row_style(&r, bold, measure, NULL) == RowBold);
            CHECK(row_style(&r, bold - 1, measure, NULL) == (thin < bold ? RowThin : RowSplit));
            CHECK(row_style(&r, (thin < bold ? thin : bold) - 1, measure, NULL) == RowSplit);
        }
}

/* On a line of its own the longest label fits whatever is in it, and the longest
 * value if it is a number, a date or hex. Only 19 wide letters would not. */
static void test_a_line_holds_the_longest(void) {
    static const char number[] = "0123456789ABCDEF+-.: ";
    char s[20];
    for(char ch = ' '; ch <= '~'; ch++) {
        memset(s, ch, sizeof(s));
        s[19] = 0;
        if(strchr(number, ch)) CHECK(measure(NULL, false, s) <= WITH_BAR);
        s[11] = 0;
        CHECK(measure(NULL, true, s) <= WITH_BAR);
    }
}

static void test_lines(void) {
    DetailRow rows[32];
    CHECK(row_lines(rows, 0, WITH_BAR, measure, NULL) == 0);
    for(size_t i = 0; i < 32; i++)
        rows[i] = row("Volume", "1.5 m^3");
    CHECK(row_lines(rows, 32, WITH_BAR, measure, NULL) == 32);
    rows[0] = row("", "Waiting for packet");
    rows[3] = row("EnhancedID", "305757224596507001");
    CHECK(row_lines(rows, 3, NO_BAR, measure, NULL) == 3);
    CHECK(row_lines(rows, 4, NO_BAR, measure, NULL) == 5);
    /* Measured as it is shown, not as the driver wrote it. */
    rows[1] = row("DateTime", "2026-02-09 08:59:59");
    CHECK(row_lines(rows, 32, WITH_BAR, measure, NULL) == 33);
    for(size_t i = 0; i < 32; i++)
        rows[i] = rows[3];
    CHECK(row_lines(rows, 32, WITH_BAR, measure, NULL) == 64);
}

/* A row that fits 124 px but not the 120 beside a scrollbar. */
static void test_the_scrollbar_can_add_a_line(void) {
    DetailRow r = row("Volume#1U1", "888888888888");
    CHECK(row_lines(&r, 1, NO_BAR, measure, NULL) == 1);
    CHECK(row_lines(&r, 1, WITH_BAR, measure, NULL) == 2);
}

int main(void) {
    test_dates();
    test_only_dates_are_reworded();
    test_labels_stay_whole();
    test_edges();
    test_a_line_holds_the_longest();
    test_lines();
    test_the_scrollbar_can_add_a_line();
    if(failures) {
        printf("row_layout: %d failures\n", failures);
        return 1;
    }
    printf("row_layout: all tests passed\n");
    return 0;
}
