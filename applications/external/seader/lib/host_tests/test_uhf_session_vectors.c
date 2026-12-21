#include "munit.h"
#include "uhf_frame.h"
#include "uhf_logic.h"
#include "vector_hex.h"

#include <stdio.h>
#include <string.h>

typedef struct {
    FILE* stream;
    bool valid;
    uint16_t control;
    size_t steps;
} UhfReplay;

static bool replay_next(UhfReplay* replay, const char* operation, uint8_t command,
                        uint8_t* payload, size_t capacity, size_t* length) {
    char line[512];
    if(!fgets(line, sizeof(line), replay->stream)) {
        replay->valid = false;
        return false;
    }
    const size_t op_len = strlen(operation);
    if(strncmp(line, operation, op_len) != 0 || line[op_len] != ' ') {
        replay->valid = false;
        return false;
    }
    ++replay->steps;
    const char* hex = line + op_len + 1U;
    if(strncmp(hex, "TIMEOUT", 7U) == 0) return false;
    const size_t digits = strcspn(hex, "\r\n");
    uint8_t frame[128];
    size_t frame_len = 0U;
    if(!seader_test_vector_hex_bytes(hex, digits, frame, sizeof(frame), &frame_len)) {
        replay->valid = false;
        return false;
    }
    if(!seader_uhf_try_parse_frame(
           frame, frame_len, 0x01U, command, payload, capacity, length)) {
        replay->valid = false;
        return false;
    }
    return true;
}

static bool replay_control(void* context, uint16_t* control) {
    UhfReplay* replay = context;
    uint8_t payload[32];
    size_t length = 0U;
    if(!replay_next(replay, "READ_CONTROL", 0xE5U, payload, sizeof(payload), &length) ||
       length != 17U) return false;
    replay->control = (uint16_t)((payload[15] << 8U) | payload[16]);
    *control = replay->control;
    return true;
}

static bool replay_private_write(void* context, uint16_t control) {
    UhfReplay* replay = context;
    if(control != (replay->control & ~0x4000U)) replay->valid = false;
    uint8_t payload[32];
    size_t length = 0U;
    return replay_next(replay, "WRITE_PRIVATE", 0xE6U, payload, sizeof(payload), &length) &&
           length == 16U && payload[15] == 0U;
}

static bool replay_private_verify(void* context) {
    UhfReplay* replay = context;
    uint8_t payload[32];
    size_t length = 0U;
    return replay_next(replay, "VERIFY_PRIVATE", 0xE5U, payload, sizeof(payload), &length) &&
           length == 17U && (payload[15] & 0x40U) == 0U;
}

static bool replay_read(void* context, const char* name,
                        uint8_t* out, size_t capacity, size_t* length) {
    UhfReplay* replay = context;
    uint8_t payload[96];
    size_t payload_len = 0U;
    if(!replay_next(replay, name, 0x39U, payload, sizeof(payload), &payload_len) ||
       payload_len <= 15U || payload_len - 15U > capacity) return false;
    memcpy(out, payload + 15U, payload_len - 15U);
    *length = payload_len - 15U;
    return true;
}

static bool replay_tid(void* context, uint8_t* out, size_t cap, size_t* len) {
    return replay_read(context, "READ_TID", out, cap, len);
}

static bool replay_user(void* context, uint8_t* out, size_t cap, size_t* len) {
    return replay_read(context, "READ_USER", out, cap, len);
}

static bool replay_public_verify(void* context, uint16_t control) {
    UhfReplay* replay = context;
    if(control != (replay->control | 0x4000U)) replay->valid = false;
    uint8_t payload[32];
    size_t length = 0U;
    if(!replay_next(replay, "VERIFY_PUBLIC", 0xE5U, payload, sizeof(payload), &length) ||
       length != 17U) return false;
    return ((uint16_t)(payload[15] << 8U) | payload[16]) == control;
}

static bool replay_public_write(void* context, uint16_t control) {
    UhfReplay* replay = context;
    if(control != (replay->control | 0x4000U)) replay->valid = false;
    uint8_t payload[32];
    size_t length = 0U;
    return replay_next(replay, "WRITE_PUBLIC", 0xE6U, payload, sizeof(payload), &length) &&
           length == 16U && payload[15] == 0U;
}

static bool replay_rf_idle(void* context) {
    UhfReplay* replay = context;
    uint8_t payload[8];
    size_t length = 0U;
    return replay_next(replay, "RF_IDLE", 0xB0U, payload, sizeof(payload), &length) &&
           length == 1U && payload[0] == 0U;
}

static bool run_vector(const char* path, bool* confirmed_out) {
    FILE* stream = seader_test_vector_open(path);
    if(!stream) return false;
    char header[80];
    if(!fgets(header, sizeof(header), stream) || strncmp(header, "UHFV1 ", 6U) != 0) {
        fclose(stream);
        return false;
    }
    UhfReplay replay = {.stream = stream, .valid = true};
    const long first_step = ftell(stream);
    uint8_t control_payload[32];
    size_t control_len = 0U;
    if(first_step < 0L || !replay_next(&replay, "READ_CONTROL", 0xE5U,
                                     control_payload, sizeof(control_payload), &control_len) ||
       control_len != 17U || fseek(stream, first_step, SEEK_SET) != 0) {
        fclose(stream);
        return false;
    }
    replay.steps = 0U;
    const bool initially_private = (control_payload[15] & 0x40U) == 0U;
    const SeaderUhfTransactionOps ops = {
        replay_control, replay_private_write, replay_private_verify, replay_tid, replay_user,
        replay_public_verify, replay_public_write, replay_rf_idle, NULL};
    uint8_t tid[32] = {0};
    uint8_t user[96] = {0};
    size_t tid_len = 0U;
    size_t user_len = 0U;
    bool confirmed = false;
    const bool read_ok = seader_uhf_run_private_transaction(
        &replay, &ops, initially_private, true, tid, sizeof(tid), &tid_len,
        user, sizeof(user), &user_len, &confirmed);
    char expected[80];
    unsigned expected_read = 0U;
    unsigned expected_public = 0U;
    const bool complete = fgets(expected, sizeof(expected), stream) &&
                          sscanf(expected, "EXPECT %u %u", &expected_read, &expected_public) == 2 &&
                          read_ok == (expected_read != 0U) && confirmed == (expected_public != 0U) &&
                          tid_len == 12U && user_len == 62U && tid[0] == 0xE2U && user[0] == 0x30U &&
                          replay.steps >= 8U && replay.valid && !fgets(expected, sizeof(expected), stream);
    if(complete) {
        uint8_t sam_tid[SEADER_UHF_TRACE_TID_LEN] = {0};
        uint8_t sam_user[SEADER_UHF_SAM_USER_DATA_LEN] = {0};
        size_t sam_tid_len = 0U;
        size_t sam_user_len = 0U;
        if(!seader_uhf_normalize_private_data_for_sam(
               tid, tid_len, user, user_len, sam_tid, sizeof(sam_tid), &sam_tid_len,
               sam_user, sizeof(sam_user), &sam_user_len) ||
           sam_tid_len != SEADER_UHF_TRACE_TID_LEN ||
           sam_user_len != SEADER_UHF_SAM_USER_DATA_LEN ||
           memcmp(sam_tid, tid, sam_tid_len) != 0 ||
           memcmp(sam_user, user, user_len) != 0) {
            fclose(stream);
            return false;
        }
    }
    fclose(stream);
    *confirmed_out = confirmed;
    return complete;
}

static MunitResult test_public_start(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    bool confirmed = false;
    munit_assert_true(run_vector("lib/host_tests/vectors/monza_public_read.uhfvec", &confirmed));
    munit_assert_true(confirmed);
    return MUNIT_OK;
}

static MunitResult test_private_start(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    bool confirmed = false;
    munit_assert_true(run_vector("lib/host_tests/vectors/monza_private_read.uhfvec", &confirmed));
    munit_assert_true(confirmed);
    return MUNIT_OK;
}

static MunitResult test_unconfirmed_relock_keeps_data(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    bool confirmed = true;
    munit_assert_true(run_vector("lib/host_tests/vectors/monza_relock_unconfirmed.uhfvec", &confirmed));
    munit_assert_false(confirmed);
    return MUNIT_OK;
}

static MunitTest cases[] = {
    {(char*)"/public-start", test_public_start, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/private-start", test_private_start, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/relock-unconfirmed", test_unconfirmed_relock_keeps_data, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {NULL, NULL, NULL, NULL, 0, NULL},
};

MunitSuite test_uhf_session_vectors_suite = {"", cases, NULL, 1, MUNIT_SUITE_OPTION_NONE};
