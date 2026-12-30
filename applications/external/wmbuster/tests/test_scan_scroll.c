/* Host tests for the scrolling of the Scan list. */

#include "../src/ui/scan_scroll.h"

#include <stdio.h>

static int failures = 0;

#define CHECK(cond)                                                \
    do {                                                           \
        if(!(cond)) {                                              \
            printf("FAIL %s:%d: %s\n", __func__, __LINE__, #cond); \
            failures++;                                            \
        }                                                          \
    } while(0)

#define VISIBLE 4

/* As scan_canvas_fill_rows: the cursor is limited to the rows first. */
static size_t refill(size_t scroll, size_t cursor, size_t rows) {
    if(cursor >= rows) cursor = rows ? rows - 1 : 0;
    return scan_scroll_fit(scroll, cursor, rows, VISIBLE);
}

static void test_shortened_list(void) {
    /* 32 rows, scrolled to the end, then a filter: pinned meters come on
     * top of Top 5 and Top 3, hence 7 and 5 rows. */
    CHECK(refill(28, 31, 7) == 3);
    CHECK(refill(28, 31, 5) == 1);
    /* The cursor's row still exists, the window is past the end. */
    CHECK(refill(4, 4, 7) == 3);
    CHECK(refill(4, 4, 5) == 1);
}

static void test_short_and_empty_list(void) {
    for(size_t rows = 0; rows <= VISIBLE; rows++) {
        CHECK(refill(28, 31, rows) == 0);
        CHECK(refill(0, 0, rows) == 0);
        CHECK(refill(3, 3, rows) == 0);
    }
    CHECK(refill(0, 4, VISIBLE + 1) == 1);
}

static void test_moves_no_more_than_needed(void) {
    CHECK(scan_scroll_fit(5, 5, 32, VISIBLE) == 5); /* top line */
    CHECK(scan_scroll_fit(5, 8, 32, VISIBLE) == 5); /* bottom line */
    CHECK(scan_scroll_fit(5, 4, 32, VISIBLE) == 4); /* one up */
    CHECK(scan_scroll_fit(5, 9, 32, VISIBLE) == 6); /* one down */
    CHECK(scan_scroll_fit(28, 0, 32, VISIBLE) == 0); /* wrapped around */
    CHECK(scan_scroll_fit(0, 31, 32, VISIBLE) == 28);
}

/* Any old position in any list, as when Scan is opened again with another
 * filter: the cursor is on screen, the lines are filled, and a position that
 * was right stays. */
static void test_every_position(void) {
    for(size_t rows = 1; rows <= 33; rows++)
        for(size_t cursor = 0; cursor < rows; cursor++)
            for(size_t scroll = 0; scroll <= 40; scroll++) {
                size_t top = scan_scroll_fit(scroll, cursor, rows, VISIBLE);
                size_t shown = rows - top < VISIBLE ? rows - top : VISIBLE;
                CHECK(top <= cursor && cursor < top + VISIBLE);
                CHECK(shown == (rows < VISIBLE ? rows : VISIBLE));
                CHECK(scan_scroll_fit(top, cursor, rows, VISIBLE) == top);
                if(scroll <= cursor && cursor < scroll + VISIBLE && scroll + VISIBLE <= rows)
                    CHECK(top == scroll);
            }
}

int main(void) {
    test_shortened_list();
    test_short_and_empty_list();
    test_moves_no_more_than_needed();
    test_every_position();
    if(failures) {
        printf("scan_scroll: %d failures\n", failures);
        return 1;
    }
    printf("scan_scroll: all tests passed\n");
    return 0;
}
