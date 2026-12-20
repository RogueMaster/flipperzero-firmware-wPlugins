#include "munit.h"

#include "sam_response_policy.h"

static MunitResult test_response_actions(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    static const struct {
        SeaderSamState state;
        SeaderSamIntent intent;
        SeaderSamResponseAction action;
    } vectors[] = {
        {SeaderSamStateIdle, SeaderSamIntentNone, SeaderSamResponseActionIgnore},
        {SeaderSamStateConversation, SeaderSamIntentConfig, SeaderSamResponseActionFinishConfig},
        {SeaderSamStateFinishing, SeaderSamIntentConfig, SeaderSamResponseActionFinishConfig},
        {SeaderSamStateConversation, SeaderSamIntentReadPacs2, SeaderSamResponseActionAbort},
        {SeaderSamStateVersionPending, SeaderSamIntentNone, SeaderSamResponseActionParseVersion},
        {SeaderSamStateSerialPending, SeaderSamIntentNone, SeaderSamResponseActionParseSerial},
        {SeaderSamStateCapabilityPending, SeaderSamIntentNone, SeaderSamResponseActionConsumeCapability},
        {SeaderSamStateDetectPending, SeaderSamIntentConfig, SeaderSamResponseActionProcessConfigCard},
        {SeaderSamStateDetectPending, SeaderSamIntentReadPacs2, SeaderSamResponseActionRequestPacs},
        {SeaderSamStateDetectPending, SeaderSamIntentNone, SeaderSamResponseActionAbort},
        {SeaderSamStateClearPending, SeaderSamIntentNone, SeaderSamResponseActionClearCard},
    };
    for(size_t i = 0U; i < sizeof(vectors) / sizeof(vectors[0]); i++) {
        munit_assert_int(
            seader_sam_response_action(vectors[i].state, vectors[i].intent),
            ==,
            vectors[i].action);
    }
    munit_assert_int(
        seader_sam_response_action((SeaderSamState)99, SeaderSamIntentNone),
        ==,
        SeaderSamResponseActionAbort);
    return MUNIT_OK;
}

static MunitResult test_pacs_and_lifecycle_policy(
    const MunitParameter params[],
    void* fixture) {
    (void)params;
    (void)fixture;
    munit_assert_true(seader_sam_pacs_response_allowed(
        SeaderSamStateConversation, SeaderSamIntentReadPacs2, true));
    munit_assert_true(seader_sam_pacs_response_allowed(
        SeaderSamStateFinishing, SeaderSamIntentReadPacs2, true));
    munit_assert_false(seader_sam_pacs_response_allowed(
        SeaderSamStateIdle, SeaderSamIntentReadPacs2, true));
    munit_assert_false(seader_sam_pacs_response_allowed(
        SeaderSamStateConversation, SeaderSamIntentConfig, true));
    munit_assert_false(seader_sam_pacs_response_allowed(
        SeaderSamStateConversation, SeaderSamIntentReadPacs2, false));

    for(int state = SeaderSamStateIdle; state <= SeaderSamStateCapabilityPending; state++) {
        const bool active = state == SeaderSamStateDetectPending ||
                            state == SeaderSamStateConversation || state == SeaderSamStateFinishing;
        const bool starting = state == SeaderSamStateVersionPending ||
                              state == SeaderSamStateSerialPending ||
                              state == SeaderSamStateCapabilityPending;
        munit_assert_int(seader_sam_state_can_accept_card((SeaderSamState)state), ==, state == 0);
        munit_assert_int(seader_sam_state_has_active_card((SeaderSamState)state), ==, active);
        munit_assert_int(seader_sam_state_is_starting_up(true, (SeaderSamState)state), ==, starting);
        munit_assert_false(seader_sam_state_is_starting_up(false, (SeaderSamState)state));
    }
    return MUNIT_OK;
}

static MunitTest tests[] = {
    {(char*)"/actions", test_response_actions, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/pacs-lifecycle", test_pacs_and_lifecycle_policy, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {NULL, NULL, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
};

MunitSuite test_sam_response_policy_suite = {
    "/sam-response-policy", tests, NULL, 1, MUNIT_SUITE_OPTION_NONE};
