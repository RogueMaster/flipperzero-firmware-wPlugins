#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef enum {
    FwInfoUnknown,
    FwInfoBusy,
    FwInfoWaiting,
    FwInfoReady,
    FwInfoUnsupported,
    FwInfoTimeout,
    FwInfoInvalid
} FwInfoState;
typedef struct {
    FwInfoState state;
    bool valid, pending;
    uint32_t requested_at;
    char version[32], git[41], source[8], profile[12], idf[32], built[17], elf[17];
} FwBoardInfo;
bool fw_board_info_request(FwBoardInfo*, uint32_t now, bool available,
                           bool (*send)(void*, const char*), void* context);
void fw_board_info_line(FwBoardInfo*, const char*);
void fw_board_info_prompt(FwBoardInfo*);
void fw_board_info_tick(FwBoardInfo*, uint32_t now);
