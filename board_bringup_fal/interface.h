#pragma once

#include "../board_bringup_logic.h"

#define BOARD_BRINGUP_PLUGIN_APP_ID      "plugin_board_bringup"
#define BOARD_BRINGUP_PLUGIN_API_VERSION 1U

typedef struct Power Power;

/* What the app lends the plugin for one run. */
typedef struct {
    Power* power;
    /* Floats or reconnects the SAM bridge UART lines. NULL while no UART holds them. */
    void (*set_sam_lines)(void* context, bool attached);
    /* The lines are held by something that cannot let go of them (the USB test bridge):
       PC1 and PC0 are then left alone and read as low. */
    bool sam_lines_locked;
    /* Optional diagnostics sink, see SeaderBoardBringupOps.note. */
    void (*note)(
        void* context,
        SeaderBoardBringupStep step,
        uint16_t detail,
        const SeaderBoardPowerSample* sample);
    void* context;
} SeaderBoardBringupHost;

typedef struct {
    const char* name;
    /* Loaded for one bring-up and unloaded again: see seader_board_bringup_run. */
    bool (*run)(const SeaderBoardBringupHost* host, bool recover, SeaderBoardBringupResult* result);
} PluginBoardBringup;
