#pragma once

#include <stdbool.h>
#include <stddef.h>

#include "hf_read_lifecycle.h"
#include "sam_startup_ui.h"

typedef struct Seader Seader;
typedef struct SeaderPollerContainer SeaderPollerContainer;

typedef enum {
    SeaderHfSessionStateUnloaded,
    SeaderHfSessionStateLoaded,
    SeaderHfSessionStateActive,
    SeaderHfSessionStateTearingDown,
} SeaderHfSessionState;

typedef enum {
    SeaderModeRuntimeNone,
    SeaderModeRuntimeHF,
    SeaderModeRuntimeUHF,
    SeaderModeRuntimeUHFScan,
} SeaderModeRuntime;

typedef enum {
    SeaderHfTeardownActionNone,
    SeaderHfTeardownActionSamPresent,
    SeaderHfTeardownActionBoardMissing,
    SeaderHfTeardownActionAutoRecover,
    SeaderHfTeardownActionShowResult,
    SeaderHfTeardownActionShowConfigResult,
    SeaderHfTeardownActionPrepareSave,
    SeaderHfTeardownActionRestartRead,
    SeaderHfTeardownActionStopApp,
} SeaderHfTeardownAction;

bool seader_worker_acquire(Seader* seader);
void seader_worker_release(Seader* seader);
void seader_temp_strings_ensure(Seader* seader, size_t count);
void seader_temp_strings_release(Seader* seader, size_t count);
// On the worker thread before a SAM search: runs the requested board recovery, if any.
// False when the board could not be powered.
bool seader_board_prepare_sam_check(Seader* seader);
// Once per bring-up, after SAM start-up: is there a UHF module, and does PC3 switch it?
void seader_board_probe_uhf(Seader* seader);
// A UHF module answered after the last bring-up and the UHF plugin is switched on.
bool seader_board_has_uhf(const Seader* seader);
// No UHF feature is in use: the module is disabled where PC3 can do that.
void seader_board_uhf_idle(Seader* seader);
void seader_start_popup_set_stage(Seader* seader, SeaderStartupStage stage);
bool seader_wiegand_plugin_acquire(Seader* seader);
void seader_wiegand_plugin_release(Seader* seader);
bool seader_hf_plugin_acquire(Seader* seader);
void seader_hf_plugin_release(Seader* seader);
// Opens the M100 module session for the Read UHF scenes; true when the module answers
bool seader_uhf_session_begin(Seader* seader);
void seader_uhf_session_end(Seader* seader);
bool seader_uhf_scan_session_begin(Seader* seader);
void seader_uhf_scan_session_end(Seader* seader);
// RF-off was not confirmed: remove board power without waiting for the scan to be left.
void seader_uhf_scan_power_cut(Seader* seader);
bool seader_hf_request_teardown(Seader* seader, SeaderHfTeardownAction action);
bool seader_hf_finish_teardown_action(Seader* seader);
