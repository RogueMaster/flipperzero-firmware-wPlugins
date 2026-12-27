#include "scrollbar.h"
#include "test.h"

static void test_three_rows_shown_of_four_place_a_thumb(void) {
    ScrollbarThumb thumb = scrollbar_thumb(0, 4, 3, 43);
    assert(thumb.length == 32);
    assert(thumb.offset == 0);

    thumb = scrollbar_thumb(1, 4, 3, 43);
    assert(thumb.length == 32);
    assert(thumb.offset == 11);
}

static void test_a_list_that_fits_places_none(void) {
    assert(scrollbar_thumb(0, 2, 3, 43).length == 0);
    assert(scrollbar_thumb(0, 3, 3, 43).length == 0);
}

static void test_many_rows_place_a_thumb_of_a_pixel(void) {
    ScrollbarThumb thumb = scrollbar_thumb(0, 200, 3, 43);
    assert(thumb.length == 1);
    assert(thumb.offset == 0);

    thumb = scrollbar_thumb(197, 200, 3, 43);
    assert(thumb.length == 1);
    assert(thumb.offset == 42);
}

int main(void) {
    test_run(test_three_rows_shown_of_four_place_a_thumb);
    test_run(test_a_list_that_fits_places_none);
    test_run(test_many_rows_place_a_thumb_of_a_pixel);

    return 0;
}
