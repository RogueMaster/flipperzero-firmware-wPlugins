#pragma once
#include "discovery.h"

typedef enum {
    FwMenuHome,
    FwMenuScanSetup,
    FwMenuAps,
    FwMenuAp,
    FwMenuSelected,
    FwMenuWatchClients,
    FwMenuClients,
    FwMenuClient,
    FwMenuTraffic,
    FwMenuTrafficClients,
    FwMenuTrafficConfirm,
    FwMenuTrafficRun,
    FwMenuAutoConfirm,
    FwMenuAutoRun,
    FwMenuBatchSelect,
    FwMenuBatchReview,
    FwMenuBatchRun,
    FwMenuBatchResults,
    FwMenuBatchDetail,
    FwMenuStatus,
    FwMenuAbout,
    FwMenuBusy,
    FwMenuMessage,
    FwMenuStartupError,
    FwMenuExiting
} FwMenuPage;
typedef enum { FwKeyUp, FwKeyDown, FwKeyOk, FwKeyBack, FwKeyRight, FwKeyLeft } FwMenuKey;
typedef enum {
    FwMenuNone,
    FwMenuBoardInfo,
    FwMenuScan,
    FwMenuSelect,
    FwMenuWatch,
    FwMenuStop,
    FwMenuExit,
    FwMenuCancel,
    FwMenuTrafficStart,
    FwMenuAutoStart,
    FwMenuTrafficStop,
    FwMenuAutoStop,
    FwMenuBatchStart,
    FwMenuBatchStop
} FwMenuAction;
typedef enum { FwMenuIdle, FwMenuActive, FwMenuStopping, FwMenuComplete } FwMenuOperation;

typedef struct {
    FwMenuPage page;
    /* Only page IDs are stacked. Lists and selections stay in the model. */
    uint8_t history[FwMenuExiting + 1], depth, previous_client;
    FwMenuOperation operation;
    unsigned home, ap, client, traffic_option, duration;
    unsigned batch_row, batch_option, batch_ap_limit, batch_limit, batch_result, batch_count;
    uint32_t batch_selection, batch_generation;
    bool traffic_deauth;
    bool auto_after_select;
    bool scan_active;
    bool board_info_pending;
    uint8_t about_page; /* 0: artwork; 1..4: version/build/hardware pages. */
    char traffic_client[18];
    /* Bind the details screen to the identities the user actually opened. */
    char detail_client[18], detail_bssid[18];
    char message[64];
} FwMenu;
typedef struct {
    char title[24], lines[4][33], left[24], center[24], right[24];
    int highlight;
    unsigned scroll_position, scroll_total;
    /* AP rows retain all 32 SSID bytes; numbers are drawn in separate columns. */
    bool ap_list;
    bool about_visible;
    uint8_t about_frame;
    uint8_t ap_rows, checkbox_rows, checked_rows, scroll_rows;
    uint8_t ap_channels[4];
    int8_t ap_rssi[4];
    uint32_t text_scroll;
    bool eapol_visible;
    uint8_t eapol_mask;
    /* Busy line occupies the unused fourth text row, above the soft buttons. */
    bool activity_visible;
    uint8_t activity_position;
    bool progress_visible;
    uint8_t progress_percent;
} FwMenuView;
FwMenuAction fw_menu_key(FwMenu* m, const FwDiscovery* d, FwMenuKey key);
void fw_menu_message(FwMenu* m, const char* text);
void fw_menu_started(FwMenu* m);
void fw_menu_result(FwMenu* m, FwDiscovery* d);
void fw_menu_view(const FwMenu* m, const FwDiscovery* d, uint32_t now, FwMenuView* view);

uint32_t fw_menu_seconds(const FwMenu*);
uint32_t fw_menu_batch_ap_limit(const FwMenu*);
uint32_t fw_menu_batch_limit(const FwMenu*);
unsigned fw_menu_batch_count(const FwMenu*, const FwDiscovery*);
bool fw_menu_traffic_client_valid(const FwMenu*, const FwDiscovery*);

/* Used by ordinary pages and runtime views; also drives key dispatch. */
void fw_menu_buttons(const FwMenu*, const FwDiscovery*, FwMenuView*);
