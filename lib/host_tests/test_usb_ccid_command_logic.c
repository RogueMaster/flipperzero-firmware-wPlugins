#include "munit.h"

#include "usb_ccid_command_logic.h"

static MunitResult test_frame_boundaries(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    uint8_t frame[13] = {0x6FU, 0x03U, 0U, 0U, 0U, 0U, 7U, 0U, 0U, 0U, 1U, 2U, 3U};
    size_t length = 99U;

    munit_assert_int(
        seader_usb_ccid_frame_state(frame, 9U, sizeof(frame), &length),
        ==,
        SeaderUsbCcidFrameNeedMore);
    munit_assert_size(length, ==, 0U);
    munit_assert_int(
        seader_usb_ccid_frame_state(frame, 12U, sizeof(frame), &length),
        ==,
        SeaderUsbCcidFrameNeedMore);
    munit_assert_size(length, ==, sizeof(frame));
    munit_assert_int(
        seader_usb_ccid_frame_state(frame, sizeof(frame), sizeof(frame), &length),
        ==,
        SeaderUsbCcidFrameReady);

    frame[1] = 0xFFU;
    frame[2] = 0xFFU;
    munit_assert_int(
        seader_usb_ccid_frame_state(frame, sizeof(frame), sizeof(frame), &length),
        ==,
        SeaderUsbCcidFrameInvalidLength);
    return MUNIT_OK;
}

static MunitResult test_command_actions(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    static const struct {
        uint8_t type;
        SeaderUsbCcidAction action;
    } vectors[] = {
        {0x62U, SeaderUsbCcidActionGetAtr},
        {0x63U, SeaderUsbCcidActionSlotStatus},
        {0x65U, SeaderUsbCcidActionSlotStatus},
        {0x6FU, SeaderUsbCcidActionTransfer},
        {0x61U, SeaderUsbCcidActionSetParameters},
        {0x6CU, SeaderUsbCcidActionDefaultParameters},
        {0x6DU, SeaderUsbCcidActionDefaultParameters},
        {0x99U, SeaderUsbCcidActionSlotStatus},
    };

    for(size_t i = 0U; i < sizeof(vectors) / sizeof(vectors[0]); i++) {
        uint8_t frame[12] = {vectors[i].type, 2U, 0U, 0U, 0U, 3U, 9U, 1U, 0U, 0U, 0xAAU, 0xBBU};
        SeaderUsbCcidCommand command;
        munit_assert_true(seader_usb_ccid_decode(frame, sizeof(frame), &command));
        munit_assert_int(command.action, ==, vectors[i].action);
        munit_assert_uint8(command.slot, ==, 3U);
        munit_assert_uint8(command.sequence, ==, 9U);
        munit_assert_uint8(command.parameter, ==, 1U);
        munit_assert_size(command.payload_length, ==, 2U);
        munit_assert_ptr_equal(command.payload, frame + 10U);
    }
    return MUNIT_OK;
}

static MunitResult test_decode_rejects_malformed(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    uint8_t frame[10] = {0x62U, 1U};
    SeaderUsbCcidCommand command;
    munit_assert_false(seader_usb_ccid_decode(NULL, 0U, &command));
    munit_assert_false(seader_usb_ccid_decode(frame, sizeof(frame), &command));
    munit_assert_false(seader_usb_ccid_decode(frame, sizeof(frame), NULL));
    return MUNIT_OK;
}

static MunitTest tests[] = {
    {(char*)"/frame-boundaries", test_frame_boundaries, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/command-actions", test_command_actions, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/malformed", test_decode_rejects_malformed, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {NULL, NULL, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
};

MunitSuite test_usb_ccid_command_logic_suite = {
    "/usb-ccid-command", tests, NULL, 1, MUNIT_SUITE_OPTION_NONE};
