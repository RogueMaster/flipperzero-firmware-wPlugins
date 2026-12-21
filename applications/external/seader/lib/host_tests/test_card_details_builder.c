#include "munit.h"
#include "card_details_builder.h"

static MunitResult test_type4_borrows_fields(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    const uint8_t uid[] = {0x04, 1, 2, 3, 4, 5, 6};
    const uint8_t ats[] = {0x75, 0x77, 0x81, 0x02};
    SeaderCardDetailsView view;
    munit_assert_true(
        seader_card_details_view(&view, 0x20, uid, sizeof(uid), ats, sizeof(ats)));
    munit_assert_ptr_equal(view.details.csn.buf, uid);
    munit_assert_ptr_equal(view.details.atsOrAtqbOrAtr->buf, ats);
    munit_assert_ptr_equal(view.details.sak->buf, &view.sak_byte);
    munit_assert_uint8(view.sak_byte, ==, 0x20);
    munit_assert_uint8(view.protocol[1], ==, 2);
    return MUNIT_OK;
}

static MunitResult test_picopass_skips_optional(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    const uint8_t uid[] = {1, 2, 3, 4, 5, 6, 7, 8};
    SeaderCardDetailsView view;
    munit_assert_true(seader_card_details_view(&view, 0, uid, sizeof(uid), NULL, 0));
    munit_assert_ptr_equal(view.details.csn.buf, uid);
    munit_assert_ptr_null(view.details.sak);
    munit_assert_ptr_null(view.details.atsOrAtqbOrAtr);
    return MUNIT_OK;
}

static MunitResult test_mfc_borrows_sak(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    const uint8_t uid[] = {0xde, 0xad, 0xbe, 0xef};
    SeaderCardDetailsView view;
    munit_assert_true(seader_card_details_view(&view, 0x08, uid, sizeof(uid), NULL, 0));
    munit_assert_ptr_equal(view.details.sak->buf, &view.sak_byte);
    munit_assert_ptr_null(view.details.atsOrAtqbOrAtr);
    return MUNIT_OK;
}

static MunitResult test_invalid_input(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    SeaderCardDetailsView view;
    munit_assert_false(seader_card_details_view(&view, 0, NULL, 0, NULL, 0));
    return MUNIT_OK;
}

static MunitTest cases[] = {
    {(char*)"/type4-borrowed", test_type4_borrows_fields, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/picopass", test_picopass_skips_optional, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/mfc", test_mfc_borrows_sak, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/invalid", test_invalid_input, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {NULL, NULL, NULL, NULL, 0, NULL},
};

MunitSuite test_card_details_builder_suite = {"", cases, NULL, 1, MUNIT_SUITE_OPTION_NONE};
