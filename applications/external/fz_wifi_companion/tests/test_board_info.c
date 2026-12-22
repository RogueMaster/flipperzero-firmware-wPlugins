#include "board_info.h"
#include "about_info.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static unsigned checks, sent;
#define CHECK(x)                                                                                   \
    do {                                                                                           \
        ++checks;                                                                                  \
        if(!(x)) {                                                                                 \
            fprintf(stderr, "%d: %s\n", __LINE__, #x);                                             \
            exit(1);                                                                               \
        }                                                                                          \
    } while(0)
static bool send(void* context, const char* text) {
    (void)context;
    CHECK(!strcmp(text, "version"));
    ++sent;
    return true;
}
static const char* response =
    "VERSION schema=1 app=fz-wifi version=build-123 git=0123456789ab state=dirty profile=wifi "
    "idf=v5.4.1 built=20261027T123456Z elf=0123456789abcdef";
static void reject(const char* old, const char* replacement) {
    char line[500];
    const char* at = strstr(response, old);
    CHECK(at);
    snprintf(line, sizeof(line), "%.*s%s%s", (int)(at - response), response, replacement,
             at + strlen(old));
    FwBoardInfo i = {0};
    CHECK(fw_board_info_request(&i, 0, true, send, NULL));
    fw_board_info_line(&i, line);
    CHECK(!i.valid && i.pending && i.state == FwInfoInvalid);
    fw_board_info_prompt(&i);
    CHECK(!i.pending && !i.valid && i.state == FwInfoInvalid);
}
int main(void) {
    FwBoardInfo i = {0};
    FwMenuView v = {0};
    CHECK(!fw_board_info_request(&i, 0, false, send, NULL) && !sent && i.state == FwInfoBusy);
    CHECK(fw_board_info_request(&i, 10, true, send, NULL));
    fw_about_info_view(1, &i, &v);
    CHECK(!strcmp(v.lines[0], "Reading board version...") && !v.lines[1][0]);
    CHECK(!fw_board_info_request(&i, 11, true, send, NULL) && sent == 1);
    fw_board_info_line(&i, "Next: help");
    CHECK(i.pending && !i.valid);
    fw_board_info_line(&i, response);
    CHECK(i.pending && i.valid && i.state == FwInfoReady);
    fw_board_info_prompt(&i);
    CHECK(!i.pending && !strcmp(i.git, "0123456789ab"));
    fw_about_info_view(1, &i, &v);
    CHECK(!strcmp(v.lines[2], "Source: uncommitted"));
    CHECK(!strcmp(v.lines[3], "Profile: wifi"));
    fw_about_info_view(2, &i, &v);
    CHECK(!strcmp(v.lines[1], "UTC: 2026-10-27"));
    CHECK(!strcmp(v.title, "Wi-Fi build 2/4") && !strcmp(v.lines[0], "IDF: v5.4.1"));
    CHECK(!strcmp(v.lines[2], "Time: 12:34:56Z") && strstr(v.lines[3], i.elf));
    fw_about_info_view(3, &i, &v);
    CHECK(!strcmp(v.lines[1], "Git: 123456789abc"));
    CHECK(!strcmp(v.lines[3], "UTC: 20261027T123456Z"));
    fw_about_info_view(4, &i, &v);
    CHECK(!strcmp(v.lines[2], "App SDK API: 88.2"));
    FILE* preview = fopen(".tools/tests/about-info-preview.jsonl", "w");
    CHECK(preview);
    for(unsigned page = 1; page <= 4; ++page) {
        fw_about_info_view(page, &i, &v);
        fprintf(preview, "{\"page\":%u,\"title\":\"%s\",\"lines\":[\"%s\",\"%s\",\"%s\",\"%s\"]}\n",
                page, v.title, v.lines[0], v.lines[1], v.lines[2], v.lines[3]);
        for(unsigned n = 0; n < 4; ++n)
            CHECK(!strstr(v.lines[n], "github") && strlen(v.lines[n]) < 33);
    }
    CHECK(!fclose(preview));
    fw_board_info_line(&i, "VERSION schema=1 app=fz-wifi version=build-123 git=0123456789ab "
                           "state=dirty profile=wifi idf=v5.4.1-abcdefghijklmnopqrstuvwx "
                           "built=20261027T123456Z elf=0123456789abcdef");
    CHECK(i.valid && strlen(i.idf) == 31);
    fw_about_info_view(2, &i, &v);
    CHECK(!strncmp(v.lines[0], "IDF: ", 5) && !strcmp(v.lines[0] + 5, i.idf) &&
          (v.scroll_rows & 1));
    CHECK(!strcmp(v.lines[1], "UTC: 2026-10-27") && !strcmp(v.lines[2], "Time: 12:34:56Z"));
    CHECK(strstr(v.lines[3], i.elf));
    fw_board_info_line(&i, "ready: show, version");
    CHECK(!i.valid && !i.pending);
    CHECK(fw_board_info_request(&i, 0, true, send, NULL));
    fw_board_info_line(&i, "error: unknown command; use help");
    fw_board_info_prompt(&i);
    CHECK(!i.valid && !i.pending && i.state == FwInfoUnsupported);
    fw_about_info_view(1, &i, &v);
    CHECK(!strcmp(v.lines[1], "Update Wi-Fi firmware"));
    CHECK(fw_board_info_request(&i, 0, true, send, NULL));
    fw_board_info_prompt(&i);
    CHECK(i.state == FwInfoUnsupported);
    CHECK(fw_board_info_request(&i, UINT32_MAX - 1000, true, send, NULL));
    fw_board_info_tick(&i, 998);
    CHECK(i.pending);
    fw_board_info_tick(&i, 999);
    CHECK(!i.pending && !i.valid && i.state == FwInfoTimeout);
    fw_about_info_view(2, &i, &v);
    CHECK(!strcmp(v.lines[0], "Board did not respond") &&
          !strcmp(v.lines[1], "OK: refresh when idle"));
    reject("schema=1", "schema=2");
    reject("app=fz-wifi", "app=other");
    reject("git=0123456789ab", "git=0123456789az");
    reject("state=dirty", "state=bad");
    reject("profile=wifi", "profile=other");
    reject("built=20261027T123456Z", "built=20261027T123456");
    reject("elf=0123456789abcdef", "elf=0123456789abcde");
    reject("idf=v5.4.1", "idf=v5.4.1 idf=v5.4.2");
    reject("version=build-123", "version=12345678901234567890123456789012345");
    reject("version=build-123", "version=bad/path");
    for(unsigned n = 0; n < strlen(response); ++n) {
        char truncated[300];
        memcpy(truncated, response, n);
        truncated[n] = 0;
        i = (FwBoardInfo){0};
        fw_board_info_line(&i, truncated);
        CHECK(!i.valid);
    }
    fw_board_info_line(&i, "VERSION schema=1 app=fz-wifi version=unknown git=unknown state=unknown "
                           "profile=wifi_legacy idf=v5.4.1 built=unknown elf=0123456789abcdef");
    CHECK(i.valid);
    fw_about_info_view(2, &i, &v);
    CHECK(!strcmp(v.lines[1], "Build UTC: unknown"));
    for(FwInfoState state = FwInfoUnknown; state <= FwInfoInvalid; ++state) {
        i = (FwBoardInfo){.state = state};
        fw_about_info_view(1, &i, &v);
        CHECK(v.lines[0][0] && !strstr(v.lines[0], "0123456789ab"));
    }
    printf("Board build query/parser/About: %u checks passed\n", checks);
    return 0;
}
