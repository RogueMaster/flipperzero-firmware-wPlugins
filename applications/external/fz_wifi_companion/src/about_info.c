#include "about_info.h"
#include "version.h"
#include <stdio.h>
#include <string.h>
#ifdef FW_BUILD_METADATA
#include "fw_build_info.h"
#else
#define FW_BUILD_GIT   "unknown"
#define FW_BUILD_STATE "unknown"
#define FW_BUILD_UTC   "unknown"
#define FW_BUILD_API   "unknown"
#endif

static const char* source(const char* state) {
    return !strcmp(state, "dirty") ? "Source: uncommitted" :
           !strcmp(state, "clean") ? "Source: clean" :
                                     "Source: unknown";
}
void fw_about_info_view(unsigned page, const FwBoardInfo* info, FwMenuView* v) {
    /* Footer and art flags belong to the shared menu model. Only fill content. */
    memset(v->lines, 0, sizeof(v->lines));
    v->scroll_rows = 15;
    if(page == 1 || page == 2) {
        snprintf(
            v->title,
            sizeof(v->title),
            "%s %u/4",
            page == 1 ? "Wi-Fi firmware" : "Wi-Fi build",
            page);
        if(!info->valid) {
            const char* state = info->state == FwInfoWaiting ? "Reading board version..." :
                                info->state == FwInfoBusy    ? "Board busy / unavailable" :
                                info->state == FwInfoTimeout ? "Board did not respond" :
                                info->state == FwInfoInvalid ? "Invalid version response" :
                                                               "Version unavailable";
            snprintf(v->lines[0], sizeof(v->lines[0]), "%s", state);
            if(!info->pending)
                strcpy(
                    v->lines[1],
                    info->state == FwInfoUnsupported ? "Update Wi-Fi firmware" :
                                                       "OK: refresh when idle");
            return;
        }
        if(page == 1) {
            snprintf(v->lines[0], sizeof(v->lines[0]), "%s", info->version);
            snprintf(v->lines[1], sizeof(v->lines[1]), "Git: %.12s", info->git);
            snprintf(v->lines[2], sizeof(v->lines[2]), "%s", source(info->source));
            snprintf(v->lines[3], sizeof(v->lines[3]), "Profile: %s", info->profile);
        } else {
            snprintf(v->lines[0], sizeof(v->lines[0]), "IDF: %s", info->idf);
            if(!strcmp(info->built, "unknown"))
                strcpy(v->lines[1], "Build UTC: unknown");
            else {
                snprintf(
                    v->lines[1],
                    sizeof(v->lines[1]),
                    "UTC: %.4s-%.2s-%.2s",
                    info->built,
                    info->built + 4,
                    info->built + 6);
                snprintf(
                    v->lines[2],
                    sizeof(v->lines[2]),
                    "Time: %.2s:%.2s:%.2sZ",
                    info->built + 9,
                    info->built + 11,
                    info->built + 13);
            }
            snprintf(v->lines[3], sizeof(v->lines[3]), "ELF: %s", info->elf);
        }
    } else if(page == 3) {
        strcpy(v->title, "Companion build 3/4");
        strcpy(v->lines[0], "App: " FW_VERSION);
        snprintf(v->lines[1], sizeof(v->lines[1]), "Git: %.12s", FW_BUILD_GIT);
        snprintf(v->lines[2], sizeof(v->lines[2]), "%s", source(FW_BUILD_STATE));
        snprintf(v->lines[3], sizeof(v->lines[3]), "UTC: %s", FW_BUILD_UTC);
    } else {
        strcpy(v->title, "System details 4/4");
        strcpy(v->lines[0], "ESP32-S2 / 2.4 GHz");
        strcpy(v->lines[1], "UART: 115200 8N1");
        snprintf(v->lines[2], sizeof(v->lines[2]), "App SDK API: %s", FW_BUILD_API);
        strcpy(v->lines[3], "PCAPNG to Flipper SD");
    }
}
