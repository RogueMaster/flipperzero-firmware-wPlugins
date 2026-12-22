/* Query the production board command through the companion's UART line parser. */
#include "board_info.h"
#include "line_reader.h"
#include "commands.h"
#include "fake_radio.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static FwBoardInfo info;
static char output[2048];
static unsigned checks;
#define CHECK(x)                                                                                   \
    do {                                                                                           \
        ++checks;                                                                                  \
        if(!(x)) {                                                                                 \
            fprintf(stderr, "%d: %s\n", __LINE__, #x);                                             \
            exit(1);                                                                               \
        }                                                                                          \
    } while(0)
_Noreturn void esp_restart(void) { abort(); }
static void write_text(const char* s) {
    CHECK(strlen(output) + strlen(s) < sizeof(output));
    strcat(output, s);
}
static void flush(void) {}
static bool send_command(void* ctx, const char* command) {
    (void)ctx;
    const console_output_t sink = {write_text, flush};
    CHECK(!strcmp(command, "version"));
    commands_execute(command, &sink);
    write_text("> ");
    return true;
}
static void line(void* ctx, const char* text) { fw_board_info_line(ctx, text); }
static void prompt(void* ctx) { fw_board_info_prompt(ctx); }
static void overflow(void* ctx) {
    (void)ctx;
    CHECK(false);
}
int main(void) {
    const size_t chunk_sizes[] = {1, 7, 2048};
    for(unsigned profile = 0; profile < 2; ++profile)
        for(unsigned split = 0; split < 3; ++split) {
            fake_deauth_supported = profile != 0;
            info = (FwBoardInfo){0};
            output[0] = 0;
            FwLines reader = {0};
            CHECK(fw_board_info_request(&info, 123, true, send_command, NULL));
            CHECK(info.pending && !info.valid);
            for(size_t at = 0, n = strlen(output); at < n;) {
                size_t len = n - at < chunk_sizes[split] ? n - at : chunk_sizes[split];
                fw_lines_feed(&reader, (const uint8_t*)output + at, len, &info, line, prompt,
                              overflow);
                at += len;
            }
            CHECK(info.valid && !info.pending && info.state == FwInfoReady);
            CHECK(!strcmp(info.profile, profile ? "wifi" : "wifi_legacy"));
            CHECK(!strcmp(info.idf, "v5.4.1-test") && !strcmp(info.elf, "0123456789abcdef"));
            CHECK(!fake_scan_starts && !fake_capture_starts && !fake_tx_calls);
        }
    printf("Production board version/UART integration: 6 scenarios, %u checks passed\n", checks);
    return 0;
}
