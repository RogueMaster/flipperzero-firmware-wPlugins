#pragma once

// Pure C: no Flipper headers, so the rules build and run on a PC (see test/).

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Bytes of a frame kept for the rules: every reader command they match fits. */
#define SCOUT_FRAME_DATA_MAX (12U)

typedef enum {
    ScoutFrameTypeRx, /**< Reader to Flipper. */
    ScoutFrameTypeTx, /**< Flipper to reader. */
    ScoutFrameTypeActivated, /**< The chip answered anticollision: the reader polled again. */
    ScoutFrameTypeRxUnanswered, /**< Reader to Flipper while the tag was halted or idle. */
} ScoutFrameType;

/** One frame as the NFC thread hands it over: fixed size, no pointers. */
typedef struct {
    uint8_t type; /**< ScoutFrameType. */
    uint8_t len; /**< Bytes kept in data, at most SCOUT_FRAME_DATA_MAX. */
    uint16_t bits; /**< Length on air, CRC included. */
    uint8_t data[SCOUT_FRAME_DATA_MAX];
} ScoutFrame;

// The engine's queue is sized from this: 128 frames = 2 KB
_Static_assert(sizeof(ScoutFrame) == 16, "ScoutFrame is a 16-byte queue item");

typedef enum {
    ScoutFilterGen1, /**< Sends 40(7), the Gen1 backdoor wake-up: any answer means a clone. */
    ScoutFilterVersion, /**< GET_VERSION vendor byte must match UID[0]. */
    ScoutFilterOtp, /**< Writes the OTP page and reads it back. */
    ScoutFilterCount,
} ScoutFilter;

_Static_assert(ScoutFilterCount < 32, "filters are bits of a uint32_t");

#define SCOUT_FILTER_BIT(filter) (1UL << (filter))
#define SCOUT_FILTERS_ALL        (SCOUT_FILTER_BIT(ScoutFilterCount) - 1UL)

/** Distinct unknown commands remembered; more are only counted. */
#define SCOUT_OTHER_MAX (8U)

typedef struct {
    uint8_t cmd;
    bool short_frame; /**< Under 8 bits on air, e.g. 50(7). */
    uint16_t count;
} ScoutOther;

typedef enum {
    ScoutVerdictNoReader, /**< No poll at all. */
    ScoutVerdictAuthFailed, /**< PWD_AUTH got a NAK, never a PACK. */
    ScoutVerdictDumpFailsVersion, /**< The reader checks the version and the dump fails it. */
    ScoutVerdictIncomplete, /**< No poll went from PACK to its end: the reader may not have finished. */
    ScoutVerdictMissedFrames, /**< Frames were lost while a watched filter was unseen. */
    ScoutVerdictOk, /**< The reader finished, nothing was lost: a watched filter not seen was not run. */
} ScoutVerdict;

typedef struct {
    bool version_ok; /**< The dump's GET_VERSION vendor byte equals its UID[0]. */
    bool sees_unanswered; /**< The firmware traces frames sent to a halted tag, like Gen1's. */

    uint16_t hits[ScoutFilterCount];
    uint16_t polls;
    uint16_t checks; /**< Polls that got a PACK, then a HALT or a NAK: the reader finished. */
    uint32_t frames;
    uint16_t auth_ok;
    uint16_t auth_failed;
    uint16_t garbled; /**< Reader frames with a bad CRC or a broken length, never matched. */
    uint32_t dropped; /**< Frames lost before they reached the rules: set by whoever feeds them. */

    ScoutOther other[SCOUT_OTHER_MAX];
    uint8_t other_count;
    uint16_t other_dropped; /**< Distinct commands past SCOUT_OTHER_MAX. */
    uint8_t other_seen[256U * 2U / 8U]; /**< Bit per command and frame kind ever seen. */

    uint8_t last_cmd; /**< The previous reader command with a good CRC, 0 after anything else. */
    bool poll_authed; /**< This poll got a PACK. */
} ScoutRules;

void scout_rules_reset(ScoutRules* rules, bool version_ok, bool sees_unanswered);

/** Feed one frame, in the order they happened. @return filters seen for the first time. */
uint32_t scout_rules_feed(ScoutRules* rules, const ScoutFrame* frame);

/** @return every filter seen so far, as SCOUT_FILTER_BIT flags. */
uint32_t scout_rules_found(const ScoutRules* rules);

/** @return the filters this firmware can see, so "not seen" can mean "not run". */
uint32_t scout_rules_watched(const ScoutRules* rules);

/** @return distinct commands outside the known flow, kept or not. */
uint32_t scout_rules_others(const ScoutRules* rules);

/** ScoutVerdictOk means the filters found are the whole story, so tags can be advised. */
ScoutVerdict scout_rules_verdict(const ScoutRules* rules);

/** @return the Ultralight name of a command byte, NULL when unknown. */
const char* scout_rules_command_name(uint8_t cmd);

#ifdef __cplusplus
}
#endif
