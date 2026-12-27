#include <string.h>

#include "action_list.h"
#include "layout_choice.h"
#include "layout_folder_fake.h"
#include "layout_notice.h"
#include "test.h"

static const Layout layout_choice_test_fallback = {0};
static const Layout layout_choice_test_first = {0};
static const Layout layout_choice_test_second = {0};
static const Layout layout_choice_test_third = {0};

static const LayoutRejection layout_choice_test_rejected = {LayoutRejectionReasonType, 1};

static void assert_read(const LayoutFolder* layout_folder, size_t index, const char* name) {
    assert(strcmp(layout_folder_fake_read_name(layout_folder, index), name) == 0);
}

static void assert_chooses_second(const char* first, const char* second) {
    const LayoutFolderFakeFile files[] = {
        {first, &layout_choice_test_first, {0}},
        {second, &layout_choice_test_second, {0}},
    };
    LayoutFolder* layout_folder = layout_folder_fake_alloc(files, test_count(files));
    LayoutChoice* layout_choice = layout_choice_alloc(layout_folder);
    LayoutNotice notice;
    assert(
        layout_choice_first(layout_choice, "", &layout_choice_test_fallback, &notice) ==
        &layout_choice_test_second);
    layout_choice_free(layout_choice);
    layout_folder_fake_free(layout_folder);
}

static void test_the_first_by_name(void) {
    const LayoutFolderFakeFile files[] = {
        {"20-b", &layout_choice_test_second, {0}},
        {"10-a", &layout_choice_test_first, {0}},
        {"30-c", &layout_choice_test_third, {0}},
    };
    LayoutFolder* layout_folder = layout_folder_fake_alloc(files, test_count(files));
    LayoutChoice* layout_choice = layout_choice_alloc(layout_folder);
    LayoutNotice notice;
    assert(
        layout_choice_first(layout_choice, "", &layout_choice_test_fallback, &notice) ==
        &layout_choice_test_first);
    assert(layout_folder_fake_read_count(layout_folder) == 3);
    assert_read(layout_folder, 0, "30-c");
    assert_read(layout_folder, 1, "20-b");
    assert_read(layout_folder, 2, "10-a");
    layout_choice_free(layout_choice);
    layout_folder_fake_free(layout_folder);
}

static void test_the_order_of_names(void) {
    assert_chooses_second("a", "B");
    assert_chooses_second("B", "9-b");
    assert_chooses_second("9-b", "10-a");
}

static void test_a_rejected_file(void) {
    const LayoutFolderFakeFile files[] = {
        {"30-c", &layout_choice_test_third, {0}},
        {"10-a", NULL, {LayoutRejectionReasonType, 1}},
        {"20-b", &layout_choice_test_second, {0}},
    };
    LayoutFolder* layout_folder = layout_folder_fake_alloc(files, test_count(files));
    LayoutChoice* layout_choice = layout_choice_alloc(layout_folder);
    LayoutNotice notice;
    assert(
        layout_choice_first(layout_choice, "", &layout_choice_test_fallback, &notice) ==
        &layout_choice_test_second);
    assert(layout_folder_fake_read_count(layout_folder) == 3);
    assert_read(layout_folder, 0, "30-c");
    assert_read(layout_folder, 1, "20-b");
    assert_read(layout_folder, 2, "10-a");
    layout_choice_free(layout_choice);
    layout_folder_fake_free(layout_folder);
}

static void test_no_file(void) {
    LayoutFolder* empty = layout_folder_fake_alloc(NULL, 0);
    LayoutChoice* empty_choice = layout_choice_alloc(empty);
    LayoutNotice notice;
    assert(
        layout_choice_first(empty_choice, "", &layout_choice_test_fallback, &notice) ==
        &layout_choice_test_fallback);
    assert(layout_folder_fake_read_count(empty) == 0);
    layout_choice_free(empty_choice);
    layout_folder_fake_free(empty);

    const LayoutFolderFakeFile files[] = {
        {"30-c", NULL, {LayoutRejectionReasonType, 1}},
        {"10-a", NULL, {LayoutRejectionReasonVersion, 2}},
        {"20-b", NULL, {LayoutRejectionReasonName, 3}},
    };
    LayoutFolder* rejected = layout_folder_fake_alloc(files, test_count(files));
    LayoutChoice* rejected_choice = layout_choice_alloc(rejected);
    assert(
        layout_choice_first(rejected_choice, "", &layout_choice_test_fallback, &notice) ==
        &layout_choice_test_fallback);
    assert(layout_folder_fake_read_count(rejected) == 3);
    assert_read(rejected, 0, "30-c");
    assert_read(rejected, 1, "20-b");
    assert_read(rejected, 2, "10-a");
    layout_choice_free(rejected_choice);
    layout_folder_fake_free(rejected);
}

static void test_a_name_too_long(void) {
    char too_long[LAYOUT_FOLDER_NAME_SIZE + 1];
    memset(too_long, 'a', LAYOUT_FOLDER_NAME_SIZE);
    too_long[LAYOUT_FOLDER_NAME_SIZE] = '\0';

    char longest[LAYOUT_FOLDER_NAME_SIZE];
    memset(longest, 'b', LAYOUT_FOLDER_NAME_SIZE - 1);
    longest[LAYOUT_FOLDER_NAME_SIZE - 1] = '\0';

    const LayoutFolderFakeFile files[] = {
        {too_long, &layout_choice_test_first, {0}},
        {longest, &layout_choice_test_second, {0}},
    };
    LayoutFolder* layout_folder = layout_folder_fake_alloc(files, test_count(files));
    LayoutChoice* layout_choice = layout_choice_alloc(layout_folder);
    LayoutNotice notice;
    assert(
        layout_choice_first(layout_choice, "", &layout_choice_test_fallback, &notice) ==
        &layout_choice_test_second);
    assert(layout_folder_fake_read_count(layout_folder) == 1);
    assert(strcmp(layout_folder_fake_read_name(layout_folder, 0), longest) == 0);
    layout_choice_free(layout_choice);
    layout_folder_fake_free(layout_folder);
}

static void test_a_rejected_file_named(void) {
    const LayoutFolderFakeFile files[] = {
        {"10-a", &layout_choice_test_first, {0}},
        {"20-b", NULL, {LayoutRejectionReasonVersion, 2}},
        {"30-c", NULL, {LayoutRejectionReasonField, 6}},
    };
    LayoutFolder* layout_folder = layout_folder_fake_alloc(files, test_count(files));
    LayoutChoice* layout_choice = layout_choice_alloc(layout_folder);
    LayoutNotice notice;
    assert(
        layout_choice_first(layout_choice, "", &layout_choice_test_fallback, &notice) ==
        &layout_choice_test_first);
    assert(strcmp(notice.file, "20-b") == 0);
    assert(notice.rejection.reason == LayoutRejectionReasonVersion);
    assert(notice.rejection.line == 2);
    assert(!notice.loaded);
    layout_choice_free(layout_choice);
    layout_folder_fake_free(layout_folder);

    char longest[LAYOUT_FOLDER_NAME_SIZE];
    memset(longest, 'a', LAYOUT_FOLDER_NAME_SIZE - 1);
    longest[LAYOUT_FOLDER_NAME_SIZE - 1] = '\0';

    const LayoutFolderFakeFile longest_files[] = {
        {longest, NULL, {LayoutRejectionReasonSize, 0}},
    };
    LayoutFolder* longest_folder =
        layout_folder_fake_alloc(longest_files, test_count(longest_files));
    LayoutChoice* longest_choice = layout_choice_alloc(longest_folder);
    assert(
        layout_choice_first(longest_choice, "", &layout_choice_test_fallback, &notice) ==
        &layout_choice_test_fallback);
    assert(strcmp(notice.file, longest) == 0);
    assert(notice.rejection.reason == LayoutRejectionReasonSize);
    assert(notice.rejection.line == 0);
    assert(!notice.loaded);
    layout_choice_free(longest_choice);
    layout_folder_fake_free(longest_folder);
}

static void test_a_block_named(void) {
    const LayoutFolderFakeFile files[] = {
        {"20-b", NULL, {LayoutRejectionReasonField, 6}},
        {"10-a", &layout_choice_test_first, {LayoutRejectionReasonKey, 12}},
    };
    LayoutFolder* layout_folder = layout_folder_fake_alloc(files, test_count(files));
    LayoutChoice* layout_choice = layout_choice_alloc(layout_folder);
    LayoutNotice notice;
    assert(
        layout_choice_first(layout_choice, "", &layout_choice_test_fallback, &notice) ==
        &layout_choice_test_first);
    assert(strcmp(notice.file, "10-a") == 0);
    assert(notice.rejection.reason == LayoutRejectionReasonKey);
    assert(notice.rejection.line == 12);
    assert(notice.loaded);
    layout_choice_free(layout_choice);
    layout_folder_fake_free(layout_folder);

    const LayoutFolderFakeFile after_files[] = {
        {"20-b", NULL, {LayoutRejectionReasonField, 6}},
        {"10-a", &layout_choice_test_first, {LayoutRejectionReasonKey, 12}},
        {"05-x", NULL, {LayoutRejectionReasonField, 6}},
    };
    LayoutFolder* after_folder = layout_folder_fake_alloc(after_files, test_count(after_files));
    LayoutChoice* after_choice = layout_choice_alloc(after_folder);
    assert(
        layout_choice_first(after_choice, "", &layout_choice_test_fallback, &notice) ==
        &layout_choice_test_first);
    assert(strcmp(notice.file, "05-x") == 0);
    assert(notice.rejection.reason == LayoutRejectionReasonField);
    assert(notice.rejection.line == 6);
    assert(!notice.loaded);
    layout_choice_free(after_choice);
    layout_folder_fake_free(after_folder);

    const LayoutFolderFakeFile loaded_files[] = {
        {"20-b", NULL, {LayoutRejectionReasonField, 6}},
        {"10-a", &layout_choice_test_first, {LayoutRejectionReasonKey, 12}},
        {"05-x", &layout_choice_test_second, {0}},
    };
    LayoutFolder* loaded_folder = layout_folder_fake_alloc(loaded_files, test_count(loaded_files));
    LayoutChoice* loaded_choice = layout_choice_alloc(loaded_folder);
    assert(
        layout_choice_first(loaded_choice, "", &layout_choice_test_fallback, &notice) ==
        &layout_choice_test_second);
    assert(strcmp(notice.file, "10-a") == 0);
    assert(notice.rejection.reason == LayoutRejectionReasonKey);
    assert(notice.rejection.line == 12);
    assert(notice.loaded);
    layout_choice_free(loaded_choice);
    layout_folder_fake_free(loaded_folder);
}

static void test_none_named(void) {
    LayoutNotice notice = {.file = "05-old"};
    LayoutFolder* empty = layout_folder_fake_alloc(NULL, 0);
    LayoutChoice* empty_choice = layout_choice_alloc(empty);
    assert(
        layout_choice_first(empty_choice, "", &layout_choice_test_fallback, &notice) ==
        &layout_choice_test_fallback);
    assert(notice.file[0] == '\0');
    layout_choice_free(empty_choice);
    layout_folder_fake_free(empty);

    const LayoutFolderFakeFile files[] = {
        {"20-b", &layout_choice_test_second, {0}},
        {"10-a", &layout_choice_test_first, {0}},
    };

    strcpy(notice.file, "05-old");

    LayoutFolder* layout_folder = layout_folder_fake_alloc(files, test_count(files));
    LayoutChoice* layout_choice = layout_choice_alloc(layout_folder);
    assert(
        layout_choice_first(layout_choice, "", &layout_choice_test_fallback, &notice) ==
        &layout_choice_test_first);
    assert(notice.file[0] == '\0');
    layout_choice_free(layout_choice);
    layout_folder_fake_free(layout_folder);
}

static void test_a_hidden_file(void) {
    const LayoutFolderFakeFile files[] = {
        {".DS_Store", NULL, {0}},
        {"._10-a", NULL, {0}},
        {"10-a", &layout_choice_test_first, {0}},
    };
    LayoutFolder* layout_folder = layout_folder_fake_alloc(files, test_count(files));
    LayoutChoice* layout_choice = layout_choice_alloc(layout_folder);
    LayoutNotice notice;
    assert(
        layout_choice_first(layout_choice, "", &layout_choice_test_fallback, &notice) ==
        &layout_choice_test_first);
    assert(layout_folder_fake_read_count(layout_folder) == 1);
    assert(strcmp(layout_folder_fake_read_name(layout_folder, 0), "10-a") == 0);
    assert(notice.file[0] == '\0');
    layout_choice_free(layout_choice);
    layout_folder_fake_free(layout_folder);

    const LayoutFolderFakeFile hidden_files[] = {
        {".DS_Store", NULL, {0}},
    };
    LayoutFolder* hidden_folder = layout_folder_fake_alloc(hidden_files, test_count(hidden_files));
    LayoutChoice* hidden_choice = layout_choice_alloc(hidden_folder);
    assert(
        layout_choice_first(hidden_choice, "", &layout_choice_test_fallback, &notice) ==
        &layout_choice_test_fallback);
    assert(layout_folder_fake_read_count(hidden_folder) == 0);
    assert(notice.file[0] == '\0');
    layout_choice_free(hidden_choice);
    layout_folder_fake_free(hidden_folder);
}

static void test_the_next_by_name(void) {
    const LayoutFolderFakeFile files[] = {
        {"20-b", &layout_choice_test_second, {0}},
        {"10-a", &layout_choice_test_first, {0}},
        {"30-c", &layout_choice_test_third, {0}},
    };
    LayoutFolder* layout_folder = layout_folder_fake_alloc(files, test_count(files));
    LayoutChoice* layout_choice = layout_choice_alloc(layout_folder);
    LayoutNotice notice;
    assert(
        layout_choice_first(layout_choice, "", &layout_choice_test_fallback, &notice) ==
        &layout_choice_test_first);

    size_t opening = layout_folder_fake_read_count(layout_folder);

    assert(layout_choice_next(layout_choice, ActionNextLayout) == &layout_choice_test_second);
    assert(layout_folder_fake_read_count(layout_folder) == opening + 1);
    assert_read(layout_folder, opening, "20-b");
    assert(layout_choice_next(layout_choice, ActionNextLayout) == &layout_choice_test_third);
    assert(layout_folder_fake_read_count(layout_folder) == opening + 2);
    assert_read(layout_folder, opening + 1, "30-c");
    assert(layout_choice_next(layout_choice, ActionNextLayout) == &layout_choice_test_first);
    assert(layout_folder_fake_read_count(layout_folder) == opening + 3);
    assert_read(layout_folder, opening + 2, "10-a");
    layout_choice_free(layout_choice);
    layout_folder_fake_free(layout_folder);
}

static void test_a_rejected_file_passed_over(void) {
    const LayoutFolderFakeFile files[] = {
        {"10-a", &layout_choice_test_first, {0}},
        {"20-b", NULL, layout_choice_test_rejected},
        {"30-c", &layout_choice_test_third, {LayoutRejectionReasonKey, 12}},
    };
    LayoutFolder* layout_folder = layout_folder_fake_alloc(files, test_count(files));
    LayoutChoice* layout_choice = layout_choice_alloc(layout_folder);
    LayoutNotice notice;
    layout_choice_first(layout_choice, "", &layout_choice_test_fallback, &notice);

    size_t opening = layout_folder_fake_read_count(layout_folder);

    assert(layout_choice_next(layout_choice, ActionNextLayout) == &layout_choice_test_third);
    assert(layout_folder_fake_read_count(layout_folder) == opening + 2);
    assert_read(layout_folder, opening, "20-b");
    assert_read(layout_folder, opening + 1, "30-c");
    layout_choice_free(layout_choice);
    layout_folder_fake_free(layout_folder);
}

static void test_no_other_layout(void) {
    const LayoutFolderFakeFile alone_files[] = {
        {"10-a", &layout_choice_test_first, {0}},
    };
    LayoutFolder* alone_folder = layout_folder_fake_alloc(alone_files, test_count(alone_files));
    LayoutChoice* alone_choice = layout_choice_alloc(alone_folder);
    LayoutNotice notice;
    layout_choice_first(alone_choice, "", &layout_choice_test_fallback, &notice);

    size_t alone_opening = layout_folder_fake_read_count(alone_folder);

    assert(layout_choice_next(alone_choice, ActionNextLayout) == NULL);
    assert(layout_choice_next(alone_choice, ActionNextLayout) == NULL);
    assert(layout_folder_fake_read_count(alone_folder) == alone_opening);
    layout_choice_free(alone_choice);
    layout_folder_fake_free(alone_folder);

    const LayoutFolderFakeFile files[] = {
        {"10-a", &layout_choice_test_first, {0}},
        {"20-b", NULL, layout_choice_test_rejected},
        {"30-c", NULL, layout_choice_test_rejected},
    };
    LayoutFolder* layout_folder = layout_folder_fake_alloc(files, test_count(files));
    LayoutChoice* layout_choice = layout_choice_alloc(layout_folder);
    layout_choice_first(layout_choice, "", &layout_choice_test_fallback, &notice);

    size_t opening = layout_folder_fake_read_count(layout_folder);

    assert(layout_choice_next(layout_choice, ActionNextLayout) == NULL);
    assert(layout_choice_next(layout_choice, ActionNextLayout) == NULL);
    assert(layout_folder_fake_read_count(layout_folder) == opening + 4);
    assert_read(layout_folder, opening, "20-b");
    assert_read(layout_folder, opening + 1, "30-c");
    assert_read(layout_folder, opening + 2, "20-b");
    assert_read(layout_folder, opening + 3, "30-c");
    layout_choice_free(layout_choice);
    layout_folder_fake_free(layout_folder);
}

static void test_the_file_in_use_renamed(void) {
    LayoutFolderFakeFile files[] = {
        {"20-b", &layout_choice_test_second, {0}},
        {"10-a", NULL, layout_choice_test_rejected},
        {"30-c", NULL, layout_choice_test_rejected},
    };
    LayoutFolder* layout_folder = layout_folder_fake_alloc(files, test_count(files));
    LayoutChoice* layout_choice = layout_choice_alloc(layout_folder);
    LayoutNotice notice;
    assert(
        layout_choice_first(layout_choice, "", &layout_choice_test_fallback, &notice) ==
        &layout_choice_test_second);
    files[0].name = "05-b";
    files[1] = (LayoutFolderFakeFile){"10-a", &layout_choice_test_first, {0}};
    files[2] = (LayoutFolderFakeFile){"30-c", &layout_choice_test_third, {0}};

    assert(layout_choice_next(layout_choice, ActionNextLayout) == &layout_choice_test_third);
    assert(layout_choice_next(layout_choice, ActionNextLayout) == &layout_choice_test_second);
    assert(layout_choice_next(layout_choice, ActionNextLayout) == &layout_choice_test_first);
    layout_choice_free(layout_choice);
    layout_folder_fake_free(layout_folder);
}

static void test_from_the_fallback(void) {
    LayoutFolderFakeFile files[] = {
        {"10-a", NULL, layout_choice_test_rejected},
        {"20-b", NULL, layout_choice_test_rejected},
    };
    LayoutFolder* layout_folder = layout_folder_fake_alloc(files, test_count(files));
    LayoutChoice* layout_choice = layout_choice_alloc(layout_folder);
    LayoutNotice notice;
    assert(
        layout_choice_first(layout_choice, "", &layout_choice_test_fallback, &notice) ==
        &layout_choice_test_fallback);

    size_t opening = layout_folder_fake_read_count(layout_folder);

    assert(layout_choice_next(layout_choice, ActionNextLayout) == NULL);
    assert(layout_folder_fake_read_count(layout_folder) == opening + 2);
    assert_read(layout_folder, opening, "10-a");
    assert_read(layout_folder, opening + 1, "20-b");
    files[1] = (LayoutFolderFakeFile){"20-b", &layout_choice_test_second, {0}};
    assert(layout_choice_next(layout_choice, ActionNextLayout) == &layout_choice_test_second);
    layout_choice_free(layout_choice);
    layout_folder_fake_free(layout_folder);
}

static void test_any_other_action(void) {
    const LayoutFolderFakeFile files[] = {
        {"10-a", &layout_choice_test_first, {0}},
        {"20-b", &layout_choice_test_second, {0}},
    };
    LayoutFolder* layout_folder = layout_folder_fake_alloc(files, test_count(files));
    LayoutChoice* layout_choice = layout_choice_alloc(layout_folder);
    LayoutNotice notice;
    layout_choice_first(layout_choice, "", &layout_choice_test_fallback, &notice);

    size_t opening = layout_folder_fake_read_count(layout_folder);

    for(size_t i = 0; i < test_count(action_list); i++) {
        Action action = action_list[i];

        if(action == ActionNextLayout || action == ActionPreviousLayout) {
            continue;
        }

        assert(layout_choice_next(layout_choice, action) == NULL);
    }

    assert(layout_folder_fake_read_count(layout_folder) == opening);
    layout_choice_free(layout_choice);
    layout_folder_fake_free(layout_folder);
}

static void test_the_kept_file(void) {
    const LayoutFolderFakeFile files[] = {
        {"20-b", &layout_choice_test_second, {0}},
        {"10-a", &layout_choice_test_first, {0}},
        {"30-c", &layout_choice_test_third, {0}},
    };
    LayoutFolder* layout_folder = layout_folder_fake_alloc(files, test_count(files));
    LayoutChoice* layout_choice = layout_choice_alloc(layout_folder);
    LayoutNotice notice;
    assert(
        layout_choice_first(layout_choice, "20-b", &layout_choice_test_fallback, &notice) ==
        &layout_choice_test_second);
    assert(layout_folder_fake_read_count(layout_folder) == 3);
    assert_read(layout_folder, 0, "30-c");
    assert_read(layout_folder, 1, "10-a");
    assert_read(layout_folder, 2, "20-b");
    assert(strcmp(layout_choice_in_use(layout_choice), "20-b") == 0);
    layout_choice_free(layout_choice);
    layout_folder_fake_free(layout_folder);
}

static void test_the_kept_file_gone(void) {
    const LayoutFolderFakeFile files[] = {
        {"10-a", &layout_choice_test_first, {0}},
        {"20-b", &layout_choice_test_second, {0}},
    };
    LayoutFolder* layout_folder = layout_folder_fake_alloc(files, test_count(files));
    LayoutChoice* layout_choice = layout_choice_alloc(layout_folder);
    LayoutNotice notice;
    assert(
        layout_choice_first(layout_choice, "30-c", &layout_choice_test_fallback, &notice) ==
        &layout_choice_test_first);
    assert(layout_folder_fake_read_count(layout_folder) == 2);
    assert_read(layout_folder, 0, "20-b");
    assert_read(layout_folder, 1, "10-a");
    assert(strcmp(layout_choice_in_use(layout_choice), "10-a") == 0);
    assert(notice.file[0] == '\0');
    layout_choice_free(layout_choice);
    layout_folder_fake_free(layout_folder);

    LayoutFolder* empty = layout_folder_fake_alloc(NULL, 0);
    LayoutChoice* empty_choice = layout_choice_alloc(empty);
    assert(
        layout_choice_first(empty_choice, "30-c", &layout_choice_test_fallback, &notice) ==
        &layout_choice_test_fallback);
    assert(layout_folder_fake_read_count(empty) == 0);
    assert(layout_choice_in_use(empty_choice)[0] == '\0');
    layout_choice_free(empty_choice);
    layout_folder_fake_free(empty);
}

static void test_the_kept_file_rejected(void) {
    const LayoutFolderFakeFile files[] = {
        {"10-a", &layout_choice_test_first, {0}},
        {"20-b", NULL, {LayoutRejectionReasonVersion, 2}},
        {"30-c", &layout_choice_test_third, {0}},
    };
    LayoutFolder* layout_folder = layout_folder_fake_alloc(files, test_count(files));
    LayoutChoice* layout_choice = layout_choice_alloc(layout_folder);
    LayoutNotice notice;
    assert(
        layout_choice_first(layout_choice, "20-b", &layout_choice_test_fallback, &notice) ==
        &layout_choice_test_first);
    assert(layout_folder_fake_read_count(layout_folder) == 3);
    assert_read(layout_folder, 0, "30-c");
    assert_read(layout_folder, 1, "10-a");
    assert_read(layout_folder, 2, "20-b");
    assert(strcmp(notice.file, "20-b") == 0);
    assert(notice.rejection.reason == LayoutRejectionReasonVersion);
    assert(notice.rejection.line == 2);
    assert(!notice.loaded);
    layout_choice_free(layout_choice);
    layout_folder_fake_free(layout_folder);
}

static void test_the_first_mistake_by_name(void) {
    const LayoutFolderFakeFile files[] = {
        {"10-a", &layout_choice_test_first, {LayoutRejectionReasonKey, 12}},
        {"20-b", &layout_choice_test_second, {LayoutRejectionReasonKey, 7}},
    };
    LayoutFolder* layout_folder = layout_folder_fake_alloc(files, test_count(files));
    LayoutChoice* layout_choice = layout_choice_alloc(layout_folder);
    LayoutNotice notice;
    assert(
        layout_choice_first(layout_choice, "20-b", &layout_choice_test_fallback, &notice) ==
        &layout_choice_test_second);
    assert(strcmp(notice.file, "10-a") == 0);
    assert(notice.rejection.reason == LayoutRejectionReasonKey);
    assert(notice.rejection.line == 12);
    assert(notice.loaded);
    layout_choice_free(layout_choice);
    layout_folder_fake_free(layout_folder);
}

static void test_next_from_the_kept_file(void) {
    const LayoutFolderFakeFile files[] = {
        {"10-a", &layout_choice_test_first, {0}},
        {"20-b", &layout_choice_test_second, {0}},
        {"30-c", &layout_choice_test_third, {0}},
    };
    LayoutFolder* layout_folder = layout_folder_fake_alloc(files, test_count(files));
    LayoutChoice* layout_choice = layout_choice_alloc(layout_folder);
    LayoutNotice notice;
    layout_choice_first(layout_choice, "20-b", &layout_choice_test_fallback, &notice);

    assert(layout_choice_next(layout_choice, ActionNextLayout) == &layout_choice_test_third);
    assert(strcmp(layout_choice_in_use(layout_choice), "30-c") == 0);
    assert(layout_choice_next(layout_choice, ActionNextLayout) == &layout_choice_test_first);
    assert(strcmp(layout_choice_in_use(layout_choice), "10-a") == 0);
    layout_choice_free(layout_choice);
    layout_folder_fake_free(layout_folder);
}

static void test_the_one_before_by_name(void) {
    const LayoutFolderFakeFile files[] = {
        {"20-b", &layout_choice_test_second, {0}},
        {"10-a", &layout_choice_test_first, {0}},
        {"30-c", &layout_choice_test_third, {0}},
    };
    LayoutFolder* layout_folder = layout_folder_fake_alloc(files, test_count(files));
    LayoutChoice* layout_choice = layout_choice_alloc(layout_folder);
    LayoutNotice notice;
    assert(
        layout_choice_first(layout_choice, "", &layout_choice_test_fallback, &notice) ==
        &layout_choice_test_first);

    size_t opening = layout_folder_fake_read_count(layout_folder);

    assert(layout_choice_next(layout_choice, ActionPreviousLayout) == &layout_choice_test_third);
    assert(layout_folder_fake_read_count(layout_folder) == opening + 1);
    assert_read(layout_folder, opening, "30-c");
    assert(layout_choice_next(layout_choice, ActionPreviousLayout) == &layout_choice_test_second);
    assert(layout_folder_fake_read_count(layout_folder) == opening + 2);
    assert_read(layout_folder, opening + 1, "20-b");
    assert(layout_choice_next(layout_choice, ActionPreviousLayout) == &layout_choice_test_first);
    assert(layout_folder_fake_read_count(layout_folder) == opening + 3);
    assert_read(layout_folder, opening + 2, "10-a");
    layout_choice_free(layout_choice);
    layout_folder_fake_free(layout_folder);
}

static void test_a_rejected_file_passed_over_before(void) {
    const LayoutFolderFakeFile files[] = {
        {"10-a", &layout_choice_test_first, {LayoutRejectionReasonKey, 12}},
        {"20-b", NULL, layout_choice_test_rejected},
        {"30-c", &layout_choice_test_third, {0}},
    };
    LayoutFolder* layout_folder = layout_folder_fake_alloc(files, test_count(files));
    LayoutChoice* layout_choice = layout_choice_alloc(layout_folder);
    LayoutNotice notice;
    assert(
        layout_choice_first(layout_choice, "30-c", &layout_choice_test_fallback, &notice) ==
        &layout_choice_test_third);

    size_t opening = layout_folder_fake_read_count(layout_folder);

    assert(layout_choice_next(layout_choice, ActionPreviousLayout) == &layout_choice_test_first);
    assert(layout_folder_fake_read_count(layout_folder) == opening + 2);
    assert_read(layout_folder, opening, "20-b");
    assert_read(layout_folder, opening + 1, "10-a");
    layout_choice_free(layout_choice);
    layout_folder_fake_free(layout_folder);
}

static void test_no_layout_before(void) {
    const LayoutFolderFakeFile alone_files[] = {
        {"10-a", &layout_choice_test_first, {0}},
    };
    LayoutFolder* alone_folder = layout_folder_fake_alloc(alone_files, test_count(alone_files));
    LayoutChoice* alone_choice = layout_choice_alloc(alone_folder);
    LayoutNotice notice;
    layout_choice_first(alone_choice, "", &layout_choice_test_fallback, &notice);

    size_t alone_opening = layout_folder_fake_read_count(alone_folder);

    assert(layout_choice_next(alone_choice, ActionPreviousLayout) == NULL);
    assert(layout_choice_next(alone_choice, ActionPreviousLayout) == NULL);
    assert(layout_folder_fake_read_count(alone_folder) == alone_opening);
    layout_choice_free(alone_choice);
    layout_folder_fake_free(alone_folder);

    const LayoutFolderFakeFile files[] = {
        {"10-a", &layout_choice_test_first, {0}},
        {"20-b", NULL, layout_choice_test_rejected},
        {"30-c", NULL, layout_choice_test_rejected},
    };
    LayoutFolder* layout_folder = layout_folder_fake_alloc(files, test_count(files));
    LayoutChoice* layout_choice = layout_choice_alloc(layout_folder);
    layout_choice_first(layout_choice, "", &layout_choice_test_fallback, &notice);

    size_t opening = layout_folder_fake_read_count(layout_folder);

    assert(layout_choice_next(layout_choice, ActionPreviousLayout) == NULL);
    assert(layout_choice_next(layout_choice, ActionPreviousLayout) == NULL);
    assert(layout_folder_fake_read_count(layout_folder) == opening + 4);
    assert_read(layout_folder, opening, "30-c");
    assert_read(layout_folder, opening + 1, "20-b");
    assert_read(layout_folder, opening + 2, "30-c");
    assert_read(layout_folder, opening + 3, "20-b");
    layout_choice_free(layout_choice);
    layout_folder_fake_free(layout_folder);
}

static void test_both_ways(void) {
    const LayoutFolderFakeFile files[] = {
        {"10-a", &layout_choice_test_first, {0}},
        {"20-b", &layout_choice_test_second, {0}},
        {"30-c", &layout_choice_test_third, {0}},
    };
    LayoutFolder* layout_folder = layout_folder_fake_alloc(files, test_count(files));
    LayoutChoice* layout_choice = layout_choice_alloc(layout_folder);
    LayoutNotice notice;
    assert(
        layout_choice_first(layout_choice, "", &layout_choice_test_fallback, &notice) ==
        &layout_choice_test_first);

    assert(layout_choice_next(layout_choice, ActionNextLayout) == &layout_choice_test_second);
    assert(layout_choice_next(layout_choice, ActionPreviousLayout) == &layout_choice_test_first);
    assert(layout_choice_next(layout_choice, ActionPreviousLayout) == &layout_choice_test_third);
    layout_choice_free(layout_choice);
    layout_folder_fake_free(layout_folder);
}

int main(void) {
    test_run(test_the_first_by_name);
    test_run(test_the_order_of_names);
    test_run(test_a_rejected_file);
    test_run(test_no_file);
    test_run(test_a_name_too_long);
    test_run(test_a_rejected_file_named);
    test_run(test_a_block_named);
    test_run(test_none_named);
    test_run(test_a_hidden_file);
    test_run(test_the_next_by_name);
    test_run(test_a_rejected_file_passed_over);
    test_run(test_no_other_layout);
    test_run(test_the_file_in_use_renamed);
    test_run(test_from_the_fallback);
    test_run(test_any_other_action);
    test_run(test_the_kept_file);
    test_run(test_the_kept_file_gone);
    test_run(test_the_kept_file_rejected);
    test_run(test_the_first_mistake_by_name);
    test_run(test_next_from_the_kept_file);
    test_run(test_the_one_before_by_name);
    test_run(test_a_rejected_file_passed_over_before);
    test_run(test_no_layout_before);
    test_run(test_both_ways);

    return 0;
}
