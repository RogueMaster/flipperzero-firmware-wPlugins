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
} ScoutFrameType;

/** One frame as the NFC thread hands it over: fixed size, no pointers. */
typedef struct {
    uint8_t type; /**< ScoutFrameType. */
    uint8_t len; /**< Bytes kept in data, at most SCOUT_FRAME_DATA_MAX. */
    uint16_t bits; /**< Length on air, CRC included. */
    uint8_t data[SCOUT_FRAME_DATA_MAX];
} ScoutFrame;

typedef enum {
    ScoutFilterVersion, /**< GET_VERSION vendor byte must match UID[0]. */
    ScoutFilterOtp, /**< Writes zeros to the OTP page and reads it back. */
    ScoutFilterCount,
} ScoutFilter;

#define SCOUT_FILTER_BIT(filter) (1UL << (filter))
#define SCOUT_FILTERS_ALL        (SCOUT_FILTER_BIT(ScoutFilterCount) - 1UL)

/** Distinct unknown commands remembered; more are only counted. */
#define SCOUT_OTHER_MAX (8U)

typedef struct {
    uint8_t cmd;
    bool short_frame; /**< Under 8 bits on air, e.g. 40(7). */
    uint16_t count;
} ScoutOther;

typedef enum {
    ScoutVerdictNoReader, /**< No poll at all. */
    ScoutVerdictAuthFailed, /**< The reader sent PWD_AUTH and never got a PACK. */
    ScoutVerdictDumpFailsVersion, /**< The reader checks the version and the dump fails it. */
    ScoutVerdictNoRead, /**< The reader polled but never read the tag. */
    ScoutVerdictOk, /**< The reader got through: a filter not seen was not run. */
} ScoutVerdict;

typedef struct {
    bool version_ok; /**< The dump's GET_VERSION vendor byte equals its UID[0]. */

    uint16_t hits[ScoutFilterCount];
    uint16_t polls;
    uint32_t frames;
    uint16_t reads;
    uint16_t auth_ok;
    uint16_t auth_failed;

    ScoutOther other[SCOUT_OTHER_MAX];
    uint8_t other_count;
    uint16_t other_dropped; /**< Distinct commands past SCOUT_OTHER_MAX. */

    bool auth_pending; /**< The last reader frame was PWD_AUTH. */
} ScoutRules;

void scout_rules_reset(ScoutRules* rules, bool version_ok);

/** Feed one frame, in the order they happened. @return filters seen for the first time. */
uint32_t scout_rules_feed(ScoutRules* rules, const ScoutFrame* frame);

/** @return every filter seen so far, as SCOUT_FILTER_BIT flags. */
uint32_t scout_rules_found(const ScoutRules* rules);

ScoutVerdict scout_rules_verdict(const ScoutRules* rules);

/** @return the Ultralight name of a command byte, NULL when unknown. */
const char* scout_rules_command_name(uint8_t cmd);

#ifdef __cplusplus
}
#endif
