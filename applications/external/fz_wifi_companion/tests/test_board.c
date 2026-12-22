/* Runs the companion receiver against fz-wifi's production command/service code.
 * Only the radio and output sink are simulated; no COM port is opened. */
#include "recorder.h"
#include "line_reader.h"
#include "commands.h"
#include "wifi_service.h"
#include "fake_radio.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static FwRecorder receiver;
static FwLines lines;
static char board_output[16384], pending[64];
static uint8_t saved[4096];
static size_t saved_size;
static unsigned writes, finalized, abandoned, checks;
static bool lose_data, lose_ack, write_fail;
#define CHECK(x)                                                                                   \
    do {                                                                                           \
        ++checks;                                                                                  \
        if(!(x)) {                                                                                 \
            fprintf(stderr, "line %d: %s\n", __LINE__, #x);                                        \
            exit(1);                                                                               \
        }                                                                                          \
    } while(0)
_Noreturn void esp_restart(void) { abort(); }
static void board_write(const char* s) {
    CHECK(strlen(board_output) + strlen(s) < sizeof(board_output));
    strcat(board_output, s);
}
static void board_flush(void) {}
static const console_output_t output = {board_write, board_flush};
static bool send_command(void* ctx, const char* s) {
    (void)ctx;
    CHECK(!pending[0]);
    strcpy(pending, s);
    if(!*s)
        strcpy(pending, " ");
    return true;
}
static bool save(void* ctx, const uint8_t* p, size_t n) {
    (void)ctx;
    ++writes;
    if(write_fail)
        return false;
    CHECK(saved_size + n <= sizeof(saved));
    memcpy(saved + saved_size, p, n);
    saved_size += n;
    return true;
}
static bool finish(void* ctx, const FwCaptureInfo* info) {
    (void)ctx;
    CHECK(info->bytes == saved_size && info->records == 1 && info->channel == 1);
    ++finalized;
    return true;
}
static void abandon(void* ctx, const char* reason) {
    (void)ctx;
    CHECK(*reason);
    ++abandoned;
}
static void tell(void* ctx, const char* s) {
    (void)ctx;
    (void)s;
}
static void got_line(void* ctx, const char* s) {
    (void)ctx;
    fw_recorder_line(&receiver, s);
}
static void got_prompt(void* ctx) {
    (void)ctx;
    fw_recorder_prompt(&receiver);
}
static void overflow(void* ctx) {
    (void)ctx;
    CHECK(false);
}
static void scenario(bool drop_data, bool drop_ack, bool failed_write, bool stop_early,
                     const char* fixture) {
    wifi_service_shutdown();
    memset(&lines, 0, sizeof(lines));
    pending[0] = board_output[0] = 0;
    saved_size = writes = finalized = abandoned = 0;
    fake_now = 1000000;
    lose_data = drop_data;
    lose_ack = drop_ack;
    write_fail = failed_write;
    commands_execute("target set 02:00:00:00:00:01 1", &output);
    board_output[0] = 0;
    fw_recorder_init(&receiver, (FwRecorderIo){NULL, send_command, save, finish, abandon, tell});
    CHECK(fw_recorder_start(&receiver, 1, 0, 0));
    bool ingested = false, stopped = false;
    unsigned starts = fake_capture_starts;
    for(uint32_t now = 0; now < 20000 && fw_recorder_active(&receiver); ++now) {
        fake_now = 1000000 + (uint64_t)now * 1000;
        wifi_service_poll();
        fw_recorder_tick(&receiver, now);
        if(pending[0]) {
            char cmd[64];
            strcpy(cmd, pending);
            pending[0] = 0;
            board_output[0] = 0;
            if(strcmp(cmd, " "))
                commands_execute(cmd, &output);
            if(!ingested && fake_capture_starts > starts) {
                uint8_t beacon[42] = {0x80};
                const uint8_t ap[] = {2, 0, 0, 0, 0, 1};
                memcpy(beacon + 16, ap, 6);
                beacon[37] = 4;
                memcpy(beacon + 38, "test", 4);
                fake_receive(beacon, sizeof(beacon), 1, -42);
                ingested = true;
            }
            bool omit = (lose_data && !strncmp(board_output, "DATA ", 5)) ||
                        (lose_ack && !strncmp(board_output, "ACK ", 4));
            if(omit) {
                if(!strncmp(board_output, "DATA ", 5))
                    lose_data = false;
                else
                    lose_ack = false;
            } else {
                /* Deliberately split every byte, including CRLF and prompt. */
                for(size_t i = 0; i < strlen(board_output); ++i)
                    fw_lines_feed(&lines, (const uint8_t*)board_output + i, 1, NULL, got_line,
                                  got_prompt, overflow);
            }
            fw_lines_feed(&lines, (const uint8_t*)"> ", 2, NULL, got_line, got_prompt, overflow);
        }
        if(stop_early && receiver.info.sequence && !stopped) {
            fw_recorder_stop(&receiver, true);
            stopped = true;
        }
    }
    if(failed_write)
        CHECK(receiver.phase == FwFailed && abandoned == 1 && !finalized);
    else {
        CHECK(receiver.phase == FwDone && finalized == 1 && !abandoned);
        CHECK(saved_size == 97 && writes == 2);
        if(fixture) {
            FILE* file = fopen(fixture, "wb");
            CHECK(file);
            CHECK(fwrite(saved, 1, saved_size, file) == saved_size);
            CHECK(fclose(file) == 0);
        }
    }
}
int main(int argc, char** argv) {
    scenario(false, false, false, false, argc > 1 ? argv[1] : NULL);
    scenario(true, false, false, false, NULL);
    scenario(false, true, false, false, NULL);
    scenario(true, true, false, false, NULL);
    scenario(false, false, false, true, NULL);
    scenario(false, false, true, false, NULL);
    printf("PASS: %u checks across 6 production-firmware integration scenarios\n", checks);
    return 0;
}
