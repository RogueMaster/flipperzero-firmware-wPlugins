#pragma once

// Test tag: waits for a tag on the Flipper's back, then runs a reader's filters on it, in a
// thread of its own: the NFC HAL belongs to the thread that acquired it.

#include "scout_tag.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    ScoutTesterWaiting, /**< No tag yet. */
    ScoutTesterTesting,
    ScoutTesterDone,
    ScoutTesterBusy, /**< Another app or the CLI holds the NFC chip. */
    ScoutTesterError, /**< The NFC chip didn't start, or kept failing while waiting for a tag. */
} ScoutTesterState;

typedef struct ScoutTester ScoutTester;

ScoutTester* scout_tester_alloc(void);

/** Stops the test and waits for the thread. Vizit's OTP write test and its restore run to the
 *  end first: up to about 5 s. */
void scout_tester_free(ScoutTester* tester);

/** Wait for a tag, then run the reader's filters on it into test. test is the tester's until
 *  free() returns, running() is false, or the state is Done, Busy or Error; meanwhile read only
 *  test->reader, test->card (from Testing on) and scout_tag_score() of the filters in tested. */
void scout_tester_start(ScoutTester* tester, ScoutTagTest* test, ScoutReader reader);

/** Stop between two runs, without waiting, for a screen that must keep taking input: poll
 *  running(). Vizit's OTP write test and its restore run to the end first. */
void scout_tester_cancel(ScoutTester* tester);

/** The thread hasn't ended: test is still the tester's. */
bool scout_tester_running(ScoutTester* tester);

/** @param tested set to the filters whose runs are all in test: those can be read. */
ScoutTesterState scout_tester_state(ScoutTester* tester, uint32_t* tested);

#ifdef __cplusplus
}
#endif
