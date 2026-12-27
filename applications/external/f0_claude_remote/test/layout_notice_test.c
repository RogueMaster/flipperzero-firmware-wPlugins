#include "layout_notice.h"
#include "test.h"

static void test_a_notice_with_a_name_names_a_file(void) {
    LayoutNotice notice = {.file = "05-broken"};
    assert(layout_notice_names_file(&notice) == true);
}

static void test_a_notice_with_an_empty_name_names_none(void) {
    LayoutNotice notice = {.file = ""};
    assert(layout_notice_names_file(&notice) == false);
}

int main(void) {
    test_run(test_a_notice_with_a_name_names_a_file);
    test_run(test_a_notice_with_an_empty_name_names_none);

    return 0;
}
