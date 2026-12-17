/* SPDX-License-Identifier: GPL-2.0-only */
#pragma once
#include <stdbool.h>
#include <stddef.h>

typedef enum {
    ZfActionNone = -1,
    ZfActionDetect,
    ZfActionBackup,
    ZfActionOpen,
    ZfActionReview,
    ZfActionUartKernel,
    ZfActionUartSmc,
    ZfActionUartBoth,
    ZfActionUsbRecover,
    ZfActionGpio,
    ZfActionSpi,
    ZfActionRetest,
    ZfActionGuide,
    ZfActionAbout,
    ZfActionJrunnerRead,
    ZfActionJrunnerWrite,
    ZfActionSdWrite,
    ZfActionSdExport,
    ZfActionLibrary,
    ZfActionDiff,
    ZfActionRam,
    ZfActionCard,
    ZfActionUsbBench,
    ZfActionLinkTest,
    ZfActionLast,
    ZfActionPreferences,
    ZfActionPcReview,
    ZfActionCapture,
    ZfActionVerify,
    ZfActionAudit,
    ZfActionHealth,
    ZfActionWiring,
    ZfActionCount,
} ZfMenuAction;

typedef enum {
    ZfMenuHome,
    ZfMenuRead,
    ZfMenuWrite,
    ZfMenuInfo,
    ZfMenuTools,
    ZfMenuConnection,
    ZfMenuRecovery,
    ZfMenuUart,
    ZfMenuDiagnostics,
    ZfMenuVerify,
    ZfMenuCount,
} ZfMenuId;

typedef struct {
    const char* label;
    const char* hint;
    ZfMenuAction action;
    ZfMenuId submenu;
} ZfMenuItem;

typedef struct {
    const char* title;
    const ZfMenuItem* items;
    size_t count;
    ZfMenuId parent;
} ZfMenuPage;

typedef struct {
    ZfMenuId page;
    unsigned selected;
} ZfMenuState;

enum {
    ZfMenuRows = 4
};
#define ZF_ACTION(label, hint, action) {label, hint, action, ZfMenuHome}
#define ZF_SUBMENU(label, hint, menu)  {label, hint, ZfActionNone, menu}
#define ZF_PAGE(title, items, parent)  {title, items, sizeof(items) / sizeof((items)[0]), parent}
static const ZfMenuItem zf_home_items[] = {
    ZF_SUBMENU("Read", "Save to SD or J-Runner", ZfMenuRead),
    ZF_SUBMENU("Write", "From SD or J-Runner", ZfMenuWrite),
    ZF_SUBMENU("Verify", "Compare, health, audit", ZfMenuVerify),
    ZF_SUBMENU("Console info", "Live console or SD file", ZfMenuInfo),
    ZF_SUBMENU("Settings", "Wiring, recovery, help", ZfMenuTools),
};
static const ZfMenuItem zf_read_items[] = {
    ZF_ACTION("Console to SD", "Read twice and verify", ZfActionBackup),
    ZF_ACTION("Console to J-Runner", "Read only over USB", ZfActionJrunnerRead),
    ZF_ACTION("SD to J-Runner", "File only, no console", ZfActionSdExport),
};
static const ZfMenuItem zf_write_items[] = {
    ZF_ACTION("SD to console", "Pick a saved image", ZfActionSdWrite),
    ZF_ACTION("J-Runner to console", "Back up to SD first", ZfActionJrunnerWrite),
    ZF_ACTION("J-Runner to SD", "New BIN, no console", ZfActionCapture),
};
static const ZfMenuItem zf_info_items[] = {
    ZF_ACTION("Connected console", "Detect flash type", ZfActionDetect),
    ZF_ACTION("My consoles", "Backups and history", ZfActionLibrary),
    ZF_ACTION("Open SD image", "View files offline", ZfActionOpen),
};
static const ZfMenuItem zf_verify_items[] = {
    ZF_ACTION("Console vs SD", "Read only, no writes", ZfActionVerify),
    ZF_ACTION("Compare images", "Pick two SD images", ZfActionDiff),
    ZF_ACTION("Flash health", "Live or saved image", ZfActionHealth),
    ZF_ACTION("Audit backups", "Check saved images", ZfActionAudit),
};
static const ZfMenuItem zf_tool_items[] = {
    ZF_SUBMENU("Wiring & speed", "Change pins or retest", ZfMenuConnection),
    ZF_SUBMENU("Recovery", "Check SD or undo PC", ZfMenuRecovery),
    ZF_SUBMENU("Diagnostics", "Speed, memory, UART", ZfMenuDiagnostics),
    ZF_ACTION("Preferences", "Wiring, display, alerts", ZfActionPreferences),
    ZF_ACTION("Quick help", "Setup, backups, recovery", ZfActionGuide),
    ZF_ACTION("About", "Version and author", ZfActionAbout),
};
static const ZfMenuItem zf_diagnostics_items[] = {
    ZF_ACTION("Last transfer", "Result and timing", ZfActionLast),
    ZF_ACTION("SD speed test", "Test read and write", ZfActionCard),
    ZF_ACTION("USB speed test", "SD to computer", ZfActionUsbBench),
    ZF_ACTION("Console speed test", "SPI1 or GPIO read", ZfActionLinkTest),
    ZF_ACTION("Memory", "Free and largest block", ZfActionRam),
    ZF_SUBMENU("Debug UART", "Serial logs to PC", ZfMenuUart),
};
static const ZfMenuItem zf_connection_items[] = {
    ZF_ACTION("SPI1 - recommended", "Clock on pin 5", ZfActionSpi),
    ZF_ACTION("GPIO", "Clock on pin 7", ZfActionGpio),
    ZF_ACTION("Retest speed", "After a wiring change", ZfActionRetest),
    ZF_ACTION("Wiring diagrams", "Board and pin guide", ZfActionWiring),
};
static const ZfMenuItem zf_recovery_items[] = {
    ZF_ACTION("Check SD write", "Check backup file only", ZfActionReview),
    ZF_ACTION("Check PC write", "Review interrupted USB", ZfActionPcReview),
    ZF_ACTION("Undo PC writes", "Writes back to Xbox", ZfActionUsbRecover),
};
static const ZfMenuItem zf_uart_items[] = {
    ZF_ACTION("Kernel UART", "Pins 13/14 to USB 2", ZfActionUartKernel),
    ZF_ACTION("SMC UART", "Pins 13/14 to USB 2", ZfActionUartSmc),
    ZF_ACTION("Both UARTs", "Unplug SPI and SMBus", ZfActionUartBoth),
};
static const ZfMenuPage zf_menu_pages[] = {
    [ZfMenuHome] = ZF_PAGE("ZeroFlasher360", zf_home_items, ZfMenuHome),
    [ZfMenuRead] = ZF_PAGE("Read", zf_read_items, ZfMenuHome),
    [ZfMenuWrite] = ZF_PAGE("Write", zf_write_items, ZfMenuHome),
    [ZfMenuVerify] = ZF_PAGE("Verify", zf_verify_items, ZfMenuHome),
    [ZfMenuInfo] = ZF_PAGE("Console info", zf_info_items, ZfMenuHome),
    [ZfMenuTools] = ZF_PAGE("Settings", zf_tool_items, ZfMenuHome),
    [ZfMenuConnection] = ZF_PAGE("Wiring & speed", zf_connection_items, ZfMenuTools),
    [ZfMenuRecovery] = ZF_PAGE("Recovery", zf_recovery_items, ZfMenuTools),
    [ZfMenuUart] = ZF_PAGE("Debug UART", zf_uart_items, ZfMenuDiagnostics),
    [ZfMenuDiagnostics] = ZF_PAGE("Diagnostics", zf_diagnostics_items, ZfMenuTools),
};
#undef ZF_ACTION
#undef ZF_SUBMENU
#undef ZF_PAGE

static inline const ZfMenuPage* zf_menu_page(const ZfMenuState* state) {
    return &zf_menu_pages[state->page];
}
static inline const ZfMenuItem* zf_menu_current(const ZfMenuState* state) {
    return &zf_menu_page(state)->items[state->selected];
}
static inline void zf_menu_move(ZfMenuState* state, bool previous) {
    size_t count = zf_menu_page(state)->count;
    state->selected = (state->selected + (previous ? count - 1 : 1)) % count;
}
static inline unsigned zf_menu_first_visible(const ZfMenuState* state) {
    return state->selected >= ZfMenuRows ? state->selected - ZfMenuRows + 1 : 0;
}
static inline ZfMenuAction zf_menu_choose(ZfMenuState* state) {
    const ZfMenuItem* item = zf_menu_current(state);
    if(item->action == ZfActionNone) {
        state->page = item->submenu;
        state->selected = 0;
    }
    return item->action;
}
static inline bool zf_menu_back(ZfMenuState* state) {
    if(state->page == ZfMenuHome) return false;
    ZfMenuId child = state->page;
    state->page = zf_menu_page(state)->parent;
    const ZfMenuPage* parent = zf_menu_page(state);
    state->selected = 0;
    for(unsigned i = 0; i < parent->count; ++i) {
        if(parent->items[i].submenu == child) {
            state->selected = i;
            break;
        }
    }
    return true;
}
