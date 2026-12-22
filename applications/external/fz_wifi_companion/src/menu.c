#include "menu.h"
#include <stdio.h>
#include <string.h>

static const struct {
    const char* label;
    FwMenuPage page;
    int traffic_mode;
} home_items[] = {
    {"Scan APs", FwMenuScanSetup, -1},
    {"Access points", FwMenuAps, -1},
    {"Selected AP", FwMenuSelected, -1},
    {"Watch clients", FwMenuWatchClients, -1},
    {"List clients", FwMenuClients, -1},
    {"Traffic scan", FwMenuTraffic, 0},
    {"Deauth", FwMenuTraffic, 1},
    {"Terminal/SD status", FwMenuStatus, -1},
    {"Auto", FwMenuAutoConfirm, -1},
    {"About", FwMenuAbout, -1},
};
enum {
    HomeCount = sizeof(home_items) / sizeof(home_items[0])
};

static FwMenuPage parent(const FwMenu* m) {
    return m->depth ? (FwMenuPage)m->history[m->depth - 1] : FwMenuHome;
}
static void back(FwMenu* m) {
    m->page = parent(m);
    if(m->depth) --m->depth;
}
static void open_page(FwMenu* m, FwMenuPage page) {
    if(m->page == page) return;
    if(m->page == FwMenuHome) m->depth = 0;
    if(m->depth == sizeof(m->history)) {
        /* Keep the most recent callers even if a future route nests too deeply. */
        --m->depth;
        memmove(m->history, m->history + 1, m->depth);
    }
    m->history[m->depth++] = (uint8_t)m->page;
    m->page = page;
}
/* A refresh replaces the list and invalidates any details above it. */
static void show_aps(FwMenu* m) {
    for(unsigned i = 0; i < m->depth; ++i) {
        if(m->history[i] == FwMenuAps) {
            m->depth = i;
            m->page = FwMenuAps;
            return;
        }
    }
    if(m->page == FwMenuBatchRun)
        m->page = FwMenuAps;
    else
        open_page(m, FwMenuAps);
}
void fw_menu_message(FwMenu* m, const char* text) {
    if(m->page == FwMenuBusy) back(m);
    open_page(m, FwMenuMessage);
    snprintf(m->message, sizeof(m->message), "%.63s", text);
}
void fw_menu_started(FwMenu* m) {
    open_page(m, FwMenuBusy);
}
void fw_menu_result(FwMenu* m, FwDiscovery* d) {
    if(d->result == FwDiscoverNone) return;
    if(m->page == FwMenuBusy) back(m);
    switch(d->result) {
    case FwDiscoverApResult:
        m->batch_selection = 0;
        m->batch_generation = d->aps_generation;
        show_aps(m);
        m->ap = 0;
        break;
    case FwDiscoverTargetResult:
        open_page(m, m->auto_after_select ? FwMenuAutoConfirm : FwMenuSelected);
        m->auto_after_select = false;
        m->traffic_client[0] = 0;
        break;
    case FwDiscoverClientResult:
        if(m->page != FwMenuTrafficClients) open_page(m, FwMenuClients);
        m->client = 0;
        break;
    case FwDiscoverCancelled:
        m->auto_after_select = false;
        fw_menu_message(
            m, d->prompt ? "Cancelled. No new results saved." : "Cancelled. No board reply.");
        break;
    case FwDiscoverError:
        m->auto_after_select = false;
        fw_menu_message(m, d->error);
        break;
    default:
        return;
    }
    d->result = FwDiscoverNone;
}
static void move(unsigned* index, unsigned count, FwMenuKey key) {
    if(!count) {
        *index = 0;
        return;
    }
    if(*index >= count) *index = count - 1;
    if(key == FwKeyUp && *index) --*index;
    if(key == FwKeyDown && *index + 1 < count) ++*index;
}
uint32_t fw_menu_seconds(const FwMenu* m) {
    static const uint32_t seconds[] = {60, 30, 120};
    return seconds[m->duration % 3];
}
uint32_t fw_menu_batch_ap_limit(const FwMenu* m) {
    static const uint32_t minutes[] = {10, 5, 20};
    return minutes[m->batch_ap_limit % 3] * 60000u;
}
uint32_t fw_menu_batch_limit(const FwMenu* m) {
    static const uint32_t minutes[] = {120, 30, 60};
    return minutes[m->batch_limit % 3] * 60000u;
}
static bool batch_list_valid(const FwMenu* m, const FwDiscovery* d) {
    return d->aps_valid && d->ap_count <= FW_DISCOVERY_LIMIT &&
           m->batch_generation == d->aps_generation;
}
unsigned fw_menu_batch_count(const FwMenu* m, const FwDiscovery* d) {
    unsigned count = 0;
    if(batch_list_valid(m, d))
        for(unsigned i = 0; i < d->ap_count; ++i)
            count += (m->batch_selection >> i) & 1u;
    return count;
}
bool fw_menu_traffic_client_valid(const FwMenu* m, const FwDiscovery* d) {
    if(!d->target_valid || !d->clients_valid || !m->traffic_client[0] ||
       !strcmp(m->traffic_client, d->selected.mac))
        return false;
    for(unsigned i = 0; i < d->client_count; ++i)
        if(!strcmp(m->traffic_client, d->clients[i].mac)) return true;
    return false;
}
static void open_client(FwMenu* m, const FwDiscovery* d) {
    if(m->page == FwMenuTrafficClients) {
        /* Choosing a replacement retires the stale review and its details.
         * Cancelling the picker instead must leave that path intact. */
        while(parent(m) == FwMenuTrafficConfirm || parent(m) == FwMenuClient ||
              parent(m) == FwMenuTrafficClients)
            --m->depth;
        strcpy(m->traffic_client, d->clients[m->client].mac);
    }
    strcpy(m->detail_client, d->clients[m->client].mac);
    strcpy(m->detail_bssid, d->selected.mac);
    open_page(m, FwMenuClient);
}
static bool detail_valid(const FwMenu* m, const FwDiscovery* d) {
    return d->target_valid && d->clients_valid && m->client < d->client_count &&
           !strcmp(m->detail_client, d->clients[m->client].mac) &&
           !strcmp(m->detail_bssid, d->selected.mac);
}
/* Only labelled footer actions bind Left/OK/Right. Navigation uses the
 * dedicated Back key, which can also cancel or dismiss the current job. */
typedef enum {
    None,
    Back,
    Open,
    AboutDetails,
    BoardInfo,
    ScanSetup,
    Scan,
    Details,
    Select,
    AutoSelect,
    AutoReview,
    Watch,
    ViewClient,
    CaptureReview,
    ChangeMode,
    ChangeTime,
    ChooseClient,
    Review,
    StartTraffic,
    StartAuto,
    Cancel,
    Stop,
    Done,
    Exit,
    BatchOpen,
    BatchToggle,
    BatchSelectAll,
    BatchClear,
    BatchReview,
    BatchChange,
    StartBatch,
    BatchResults,
    BatchDetail
} Control;
typedef struct {
    const char* label;
    Control action;
} Button;
typedef struct {
    Button left, center, right;
    Control back;
} Controls;
#define BUTTON(text, action) ((Button){text, action})
static bool client_list_valid(const FwDiscovery* d) {
    return d->target_valid && d->clients_valid && d->client_count;
}
static Controls controls(const FwMenu* m, const FwDiscovery* d) {
    Controls c = {.back = Back};
    if(m->page == FwMenuExiting) return (Controls){0};
    if(m->page == FwMenuStartupError) {
        c.center = BUTTON("Exit", Exit);
        c.back = Exit;
        return c;
    }
    if(m->page == FwMenuTrafficRun || m->page == FwMenuAutoRun || m->page == FwMenuBatchRun) {
        c.back = None;
        if(m->operation == FwMenuActive) {
            c.left = BUTTON("Stop", Stop);
            c.back = Stop;
        } else if(m->operation == FwMenuComplete) {
            c.center = BUTTON("Done", Done);
            c.back = Done;
            if(m->page == FwMenuBatchRun) c.right = BUTTON("Results", BatchResults);
        }
        return c;
    }
    if(m->page == FwMenuBusy || fw_discovery_active(d)) {
        c.back = None;
        if(!fw_discovery_cancelling(d)) {
            c.left = BUTTON("Cancel", Cancel);
            c.back = Cancel;
        }
        return c;
    }
    switch(m->page) {
    case FwMenuHome:
        c.center = BUTTON("Open", Open);
        c.back = Exit;
        break;
    case FwMenuScanSetup:
        c.center = BUTTON("Start", Scan);
        break;
    case FwMenuAps:
        if(d->aps_valid && d->ap_count) {
            c.left = BUTTON("Batch", BatchOpen);
            c.center = BUTTON("Details", Details);
            c.right = BUTTON("Scan", ScanSetup);
        } else
            c.center = BUTTON("Scan", ScanSetup);
        break;
    case FwMenuBatchSelect:
        if(batch_list_valid(m, d)) {
            c.center =
                m->batch_row < d->ap_count ?
                    BUTTON("Toggle", BatchToggle) :
                    BUTTON("Apply", m->batch_row == d->ap_count ? BatchSelectAll : BatchClear);
            if(fw_menu_batch_count(m, d)) c.right = BUTTON("Review", BatchReview);
        }
        break;
    case FwMenuBatchReview:
        if(fw_menu_batch_count(m, d)) {
            if(m->batch_option == 1 || m->batch_option == 2)
                c.center = BUTTON("Change", BatchChange);
            else if(m->batch_option == 3)
                c.center = BUTTON("Start", StartBatch);
        }
        break;
    case FwMenuBatchResults:
        if(m->batch_result < m->batch_count) c.center = BUTTON("Details", BatchDetail);
        break;
    case FwMenuBatchDetail:
        break;
    case FwMenuAp:
        if(d->aps_valid && m->ap < d->ap_count) {
            c.center = BUTTON("Select", Select);
            c.right = BUTTON("Auto", AutoSelect);
        }
        break;
    case FwMenuSelected:
    case FwMenuWatchClients:
        c.center = d->target_valid ? BUTTON("Watch clients", Watch) :
                                     BUTTON("Scan APs", ScanSetup);
        if(m->page == FwMenuSelected && d->target_valid) c.right = BUTTON("Auto", AutoReview);
        break;
    case FwMenuClients:
    case FwMenuTrafficClients:
        if(client_list_valid(d)) {
            if(m->client < d->client_count) c.center = BUTTON("View", ViewClient);
            c.right = BUTTON("Watch clients", Watch);
        } else
            c.center = d->target_valid ? BUTTON("Watch clients", Watch) :
                                         BUTTON("Scan APs", ScanSetup);
        break;
    case FwMenuClient:
        if(detail_valid(m, d)) c.center = BUTTON("Capture + deauth", CaptureReview);
        break;
    case FwMenuTraffic:
        if(m->traffic_option == 0)
            c.center = BUTTON("Change", ChangeMode);
        else if(m->traffic_option == 1)
            c.center = BUTTON("Change", ChangeTime);
        else if(m->traffic_option == 2 && m->traffic_deauth)
            c.center = d->target_valid ? BUTTON("Choose client", ChooseClient) :
                                         BUTTON("Scan APs", ScanSetup);
        else if(m->traffic_option == 3) {
            if(!d->target_valid)
                c.center = BUTTON("Scan APs", ScanSetup);
            else if(m->traffic_deauth && !fw_menu_traffic_client_valid(m, d))
                c.center = BUTTON("Choose client", ChooseClient);
            else
                c.center = BUTTON("Review", Review);
        }
        break;
    case FwMenuTrafficConfirm:
        if(!d->target_valid)
            c.center = BUTTON("Scan APs", ScanSetup);
        else if(m->traffic_deauth && !fw_menu_traffic_client_valid(m, d))
            c.center = BUTTON("Choose client", ChooseClient);
        else
            c.center = BUTTON("Start", StartTraffic);
        break;
    case FwMenuAutoConfirm:
        c.center = d->target_valid ? BUTTON("Start", StartAuto) : BUTTON("Scan APs", ScanSetup);
        break;
    case FwMenuAbout:
        c.right = BUTTON(
            m->about_page == 4 ? "Artwork" :
            m->about_page      ? "Next" :
                                 "Details",
            AboutDetails);
        if(!m->board_info_pending && (m->about_page == 1 || m->about_page == 2))
            c.center = BUTTON("Refresh", BoardInfo);
        break;
    case FwMenuMessage:
        c.center = BUTTON("OK", Back);
        break;
    case FwMenuStatus:
        if(m->operation == FwMenuActive) c.left = BUTTON("Stop", Stop);
        break;
    default:
        break;
    }
    return c;
}
void fw_menu_buttons(const FwMenu* m, const FwDiscovery* d, FwMenuView* v) {
    Controls c = controls(m, d);
    v->bindings = (FwMenuBindings){m->page, c.left.action, c.center.action, c.right.action};
    snprintf(v->left, sizeof(v->left), "%s", c.left.label ? c.left.label : "");
    snprintf(v->center, sizeof(v->center), "%s", c.center.label ? c.center.label : "");
    snprintf(v->right, sizeof(v->right), "%s", c.right.label ? c.right.label : "");
}
FwMenuAction fw_menu_key(FwMenu* m, const FwDiscovery* d, FwMenuKey key) {
    return fw_menu_key_shown(m, d, key, NULL);
}
FwMenuAction
    fw_menu_key_shown(FwMenu* m, const FwDiscovery* d, FwMenuKey key, const FwMenuBindings* shown) {
    Controls c = controls(m, d);
    if(key == FwKeyUp || key == FwKeyDown) {
        if(m->page == FwMenuBusy || fw_discovery_active(d)) return FwMenuNone;
        switch(m->page) {
        case FwMenuHome:
            move(&m->home, HomeCount, key);
            break;
        case FwMenuScanSetup:
            m->scan_active = key == FwKeyDown;
            break;
        case FwMenuAps:
            move(&m->ap, d->aps_valid ? d->ap_count : 0, key);
            break;
        case FwMenuClients:
        case FwMenuTrafficClients:
            move(&m->client, client_list_valid(d) ? d->client_count : 0, key);
            break;
        case FwMenuTraffic:
            move(&m->traffic_option, 4, key);
            break;
        case FwMenuBatchSelect:
            move(&m->batch_row, batch_list_valid(m, d) ? d->ap_count + 2 : 0, key);
            break;
        case FwMenuBatchReview:
            move(&m->batch_option, 4, key);
            break;
        case FwMenuBatchResults:
            move(&m->batch_result, m->batch_count, key);
            break;
        default:
            break;
        }
        return FwMenuNone;
    }
    Control action = key == FwKeyBack  ? c.back :
                     key == FwKeyLeft  ? c.left.action :
                     key == FwKeyOk    ? c.center.action :
                     key == FwKeyRight ? c.right.action :
                                         None;
    if(shown && key != FwKeyBack) {
        unsigned visible = key == FwKeyLeft ? shown->left :
                           key == FwKeyOk   ? shown->center :
                                              shown->right;
        if(shown->page != m->page || visible != (unsigned)action) return FwMenuNone;
    }
    switch(action) {
    case None:
        break;
    case Back:
        if(m->page == FwMenuAbout && m->about_page) {
            --m->about_page;
        } else {
            if(m->page == FwMenuTrafficClients)
                m->client = m->previous_client < d->client_count ? m->previous_client : 0;
            back(m);
        }
        break;
    case Open:
        if(m->home >= HomeCount) break;
        open_page(m, home_items[m->home].page);
        if(m->page == FwMenuAbout) m->about_page = 0;
        if(m->page == FwMenuClients && m->client >= d->client_count) m->client = 0;
        if(m->page == FwMenuAps && m->ap >= d->ap_count) m->ap = 0;
        if(home_items[m->home].traffic_mode >= 0) {
            m->traffic_deauth = home_items[m->home].traffic_mode != 0;
            m->traffic_option = 0;
        }
        break;
    case AboutDetails:
        m->about_page = (m->about_page + 1) % 5;
        return m->about_page == 1 && !m->board_info_pending ? FwMenuBoardInfo : FwMenuNone;
    case BoardInfo:
        return FwMenuBoardInfo;
    case ScanSetup:
        open_page(m, FwMenuScanSetup);
        break;
    case Scan:
        return FwMenuScan;
    case Details:
        open_page(m, FwMenuAp);
        break;
    case BatchOpen:
        if(m->batch_generation != d->aps_generation) m->batch_selection = 0;
        m->batch_generation = d->aps_generation;
        m->batch_row = m->ap;
        open_page(m, FwMenuBatchSelect);
        break;
    case BatchToggle:
        m->batch_selection ^= 1u << m->batch_row;
        break;
    case BatchSelectAll:
        m->batch_selection = d->ap_count == 32 ? UINT32_MAX : (1u << d->ap_count) - 1u;
        break;
    case BatchClear:
        m->batch_selection = 0;
        break;
    case BatchReview:
        open_page(m, FwMenuBatchReview);
        m->batch_option = 3;
        break;
    case BatchChange:
        if(m->batch_option == 1)
            m->batch_ap_limit = (m->batch_ap_limit + 1) % 3;
        else
            m->batch_limit = (m->batch_limit + 1) % 3;
        break;
    case StartBatch:
        return FwMenuBatchStart;
    case BatchResults:
        open_page(m, FwMenuBatchResults);
        break;
    case BatchDetail:
        open_page(m, FwMenuBatchDetail);
        break;
    case Select:
    case AutoSelect:
        m->auto_after_select = action == AutoSelect;
        return FwMenuSelect;
    case AutoReview:
        open_page(m, FwMenuAutoConfirm);
        break;
    case Watch:
        return FwMenuWatch;
    case ViewClient:
        open_client(m, d);
        break;
    case CaptureReview:
        strcpy(m->traffic_client, m->detail_client);
        m->traffic_deauth = true;
        open_page(m, FwMenuTrafficConfirm);
        break;
    case ChangeMode:
        m->traffic_deauth = !m->traffic_deauth;
        break;
    case ChangeTime:
        m->duration = (m->duration + 1) % 3;
        break;
    case ChooseClient:
        m->previous_client = m->client;
        m->client = 0;
        open_page(m, FwMenuTrafficClients);
        break;
    case Review:
        open_page(m, FwMenuTrafficConfirm);
        break;
    case StartTraffic:
        return FwMenuTrafficStart;
    case StartAuto:
        return FwMenuAutoStart;
    case Cancel:
        return FwMenuCancel;
    case Stop:
        /* Suppress a second queued key even before the controller next ticks. */
        m->operation = FwMenuStopping;
        return m->page == FwMenuAutoRun    ? FwMenuAutoStop :
               m->page == FwMenuBatchRun   ? FwMenuBatchStop :
               m->page == FwMenuTrafficRun ? FwMenuTrafficStop :
                                             FwMenuStop;
    case Done:
        if(m->page == FwMenuBatchRun) {
            m->ap = 0;
            m->client = 0;
            m->batch_selection = 0;
            show_aps(m);
        } else {
            if(m->page == FwMenuAutoRun && m->client >= d->client_count) m->client = 0;
            m->page = m->page == FwMenuAutoRun ? FwMenuAutoConfirm : FwMenuTrafficConfirm;
        }
        break;
    case Exit:
        return FwMenuExit;
    }
    return FwMenuNone;
}
void fw_menu_filename(FwMenuView* v, unsigned row, const char* name) {
    if(row >= 4) return;
    snprintf(v->lines[row], sizeof(v->lines[row]), "%s", name);
    if(name[0]) v->scroll_rows |= 1u << row;
}
void fw_menu_scroll(FwMenuView* v, const FwMenuView* previous, uint32_t now, uint32_t* started_at) {
    /* Only a change of focus or scrolling content restarts the reading pause. */
    if(!v->ap_list && !v->scroll_rows) return;
    if(v->bindings.page != previous->bindings.page || v->highlight != previous->highlight ||
       v->scroll_position != previous->scroll_position ||
       v->scroll_rows != previous->scroll_rows || v->ap_rows != previous->ap_rows)
        *started_at = now;
    for(unsigned i = 0; i < 4; ++i) {
        if(((v->scroll_rows | v->ap_rows) & (1u << i)) && strcmp(v->lines[i], previous->lines[i]))
            *started_at = now;
    }
    uint32_t elapsed = now - *started_at;
    v->text_scroll = elapsed < 1000 ? 0 : 1 + (elapsed - 1000) / 250;
}
static void client_rows(const FwMenu* m, const FwDiscovery* d, FwMenuView* v) {
    unsigned first = (m->client / 4) * 4;
    for(unsigned i = 0; i < 4 && first + i < d->client_count; ++i) {
        const FwClient* c = &d->clients[first + i];
        char rssi[8] = "?";
        if(c->have_rssi) snprintf(rssi, sizeof(rssi), "%d", c->rssi);
        snprintf(v->lines[i], sizeof(v->lines[i]), "%s %s", c->mac, rssi);
    }
    v->highlight = (int)(m->client % 4);
}
static void ap_view(const FwAp* ap, FwMenuView* v) {
    const char* ssid = ap->ssid[0] ? ap->ssid : "(hidden SSID)";
    /* Even 16 wide glyphs can exceed the row. The renderer leaves short rows still. */
    v->scroll_rows = 3;
    snprintf(v->lines[0], sizeof(v->lines[0]), "%.16s", ssid);
    if(strlen(ssid) > 16) snprintf(v->lines[1], sizeof(v->lines[1]), "%.16s", ssid + 16);
    snprintf(v->lines[2], sizeof(v->lines[2]), "%s", ap->mac);
    snprintf(v->lines[3], sizeof(v->lines[3]), "ch%u %d %.10s", ap->channel, ap->rssi, ap->auth);
}
static void notice_rows(const char* text, FwMenuView* v) {
    enum {
        Columns = 21,
        Rows = 4
    };
    for(unsigned row = 0; row < Rows && *text; ++row) {
        size_t left = strlen(text);
        size_t take = left;
        if(left > Columns) {
            take = Columns;
            while(take && text[take] != ' ')
                --take;
            /* Hard wrap long tokens and keep room for the entire message. */
            if(!take || left - take - 1 > (Rows - row - 1) * Columns) take = Columns;
        }
        memcpy(v->lines[row], text, take);
        v->lines[row][take] = 0;
        v->scroll_rows |= 1u << row;
        text += take;
        while(*text == ' ')
            ++text;
    }
}
void fw_menu_view(const FwMenu* m, const FwDiscovery* d, uint32_t now, FwMenuView* v) {
    memset(v, 0, sizeof(*v));
    v->highlight = -1;
    switch(m->page) {
    case FwMenuHome: {
        strcpy(v->title, "FZ WiFi Companion");
        unsigned first = m->home < 4 ? 0 : m->home - 3;
        for(unsigned i = 0; i < 4 && first + i < HomeCount; ++i)
            strcpy(v->lines[i], home_items[first + i].label);
        v->highlight = (int)(m->home - first);
        v->scroll_position = m->home;
        v->scroll_total = HomeCount;
        break;
    }
    case FwMenuScanSetup:
        strcpy(v->title, "Scan APs");
        strcpy(v->lines[0], "Passive scan");
        strcpy(v->lines[1], "Active scan");
        strcpy(v->lines[2], m->scan_active ? "Sends probe requests" : "Listen for beacons");
        v->highlight = m->scan_active ? 1 : 0;
        break;
    case FwMenuAps:
        snprintf(
            v->title,
            sizeof(v->title),
            "APs %u/%lu",
            d->aps_valid ? d->ap_count : 0,
            (unsigned long)(d->aps_valid ? d->ap_total : 0));
        if(!d->aps_valid || !d->ap_count) {
            strcpy(v->lines[0], d->aps_valid ? "No APs found" : "Scan for APs first");
        } else {
            unsigned first = (m->ap / 4) * 4;
            for(unsigned i = 0; i < 4 && first + i < d->ap_count; ++i) {
                const FwAp* ap = &d->aps[first + i];
                snprintf(
                    v->lines[i], sizeof(v->lines[i]), "%s", ap->ssid[0] ? ap->ssid : "(hidden)");
                v->ap_channels[i] = ap->channel;
                v->ap_rssi[i] = ap->rssi;
            }
            v->ap_list = true;
            v->ap_rows = 15;
            v->highlight = (int)(m->ap % 4);
        }
        break;
    case FwMenuAp:
        strcpy(v->title, "AP details");
        if(d->aps_valid && m->ap < d->ap_count) {
            ap_view(&d->aps[m->ap], v);
        } else
            strcpy(v->lines[0], "List changed; go Back");
        break;
    case FwMenuBatchSelect: {
        snprintf(
            v->title, sizeof(v->title), "Select APs %u/%u", fw_menu_batch_count(m, d), d->ap_count);
        if(!batch_list_valid(m, d)) {
            strcpy(v->lines[0], "List changed; go Back");
            break;
        }
        unsigned first = (m->batch_row / 3) * 3;
        for(unsigned i = 0; i < 3 && first + i < d->ap_count + 2; ++i) {
            unsigned index = first + i;
            if(index < d->ap_count) {
                const FwAp* ap = &d->aps[index];
                strcpy(v->lines[i], ap->ssid[0] ? ap->ssid : "(hidden)");
                v->ap_channels[i] = ap->channel;
                v->ap_rssi[i] = ap->rssi;
                v->ap_rows |= 1u << i;
                v->checkbox_rows |= 1u << i;
                if(m->batch_selection & (1u << index)) v->checked_rows |= 1u << i;
            } else
                strcpy(v->lines[i], index == d->ap_count ? "Select all" : "Clear selection");
        }
        if(m->batch_row < d->ap_count) strcpy(v->lines[3], d->aps[m->batch_row].mac);
        v->ap_list = true;
        v->highlight = (int)(m->batch_row % 3);
        break;
    }
    case FwMenuBatchReview:
        snprintf(v->title, sizeof(v->title), "Batch Auto: %u APs", fw_menu_batch_count(m, d));
        strcpy(v->lines[0], "Capture + deauth");
        snprintf(
            v->lines[1],
            sizeof(v->lines[1]),
            "Per AP limit: %lu min",
            (unsigned long)(fw_menu_batch_ap_limit(m) / 60000));
        snprintf(
            v->lines[2],
            sizeof(v->lines[2]),
            "Batch limit: %lu min",
            (unsigned long)(fw_menu_batch_limit(m) / 60000));
        strcpy(
            v->lines[3],
            fw_menu_batch_count(m, d) ? "Start selected APs" : "List changed; go Back");
        v->highlight = (int)m->batch_option;
        break;
    case FwMenuSelected:
    case FwMenuWatchClients:
        strcpy(v->title, m->page == FwMenuSelected ? "Selected AP" : "Watch clients");
        if(d->target_valid) {
            ap_view(&d->selected, v);
            if(m->page == FwMenuWatchClients) strcpy(v->lines[3], "Observe for 30 seconds");
        } else {
            strcpy(v->lines[0], "Select an AP first");
        }
        break;
    case FwMenuClients:
        snprintf(
            v->title,
            sizeof(v->title),
            "Clients %u%s",
            d->clients_valid ? d->client_count : 0,
            d->clients_valid && d->client_overflow ? " (full)" : "");
        if(!client_list_valid(d)) {
            strcpy(
                v->lines[0],
                !d->target_valid ? "Select an AP first" :
                d->clients_valid ? "No clients observed" :
                                   "Observe clients first");
            strcpy(v->lines[1], "Clients must send data");
        } else {
            client_rows(m, d, v);
        }
        break;
    case FwMenuClient:
        strcpy(v->title, "Client details");
        if(detail_valid(m, d)) {
            const FwClient* c = &d->clients[m->client];
            strcpy(v->lines[0], c->mac);
            char rssi[8] = "?";
            if(c->have_rssi) snprintf(rssi, sizeof(rssi), "%d", c->rssi);
            uint64_t age = c->age_ms / 1000;
            snprintf(
                v->lines[1],
                sizeof(v->lines[1]),
                "%s dBm age %lus%s",
                rssi,
                (unsigned long)(age > 99999 ? 99999 : age),
                age > 99999 ? "+" : "");
            snprintf(v->lines[2], sizeof(v->lines[2]), "TX %lu", (unsigned long)c->tx);
            snprintf(v->lines[3], sizeof(v->lines[3]), "RX %lu", (unsigned long)c->rx);
        } else
            strcpy(v->lines[0], "List changed; go Back");
        break;
    case FwMenuBusy: {
        strcpy(
            v->title,
            d->action == FwDiscoverScan   ? "Scanning APs" :
            d->action == FwDiscoverSelect ? "Selecting AP" :
                                            "Watching clients");
        uint32_t elapsed_ms = now - d->started;
        unsigned step = (elapsed_ms / 125u) % 48u;
        v->activity_visible = d->action == FwDiscoverSelect;
        v->progress_visible = d->action == FwDiscoverClients ||
                              (d->action == FwDiscoverScan && d->scan_progress_valid);
        if(d->action == FwDiscoverScan && v->progress_visible && d->scan_total)
            v->progress_percent = (uint8_t)(100u * d->scan_completed / d->scan_total);
        else if(d->action == FwDiscoverClients && d->watch_progress_valid) {
            unsigned percent = 100u * d->watch_elapsed_ms / FW_CLIENT_WATCH_MS;
            v->progress_percent = d->clients_valid ? 100 : (uint8_t)(percent < 100 ? percent : 99);
        }
        v->activity_position = (uint8_t)(4u * (step <= 24 ? step : 48u - step));
        if(d->phase == FwDiscoverWatching) {
            strcpy(v->lines[0], d->selected.mac);
            strcpy(
                v->lines[1],
                !d->watch_progress_valid                  ? "Waiting for board..." :
                d->watch_elapsed_ms >= FW_CLIENT_WATCH_MS ? "Waiting for results..." :
                                                            "Use Wi-Fi on the client");
        } else if(d->phase == FwDiscoverScanning) {
            snprintf(
                v->lines[0],
                sizeof(v->lines[0]),
                "%s scan%s",
                d->scan_active ? "Active" : "Passive",
                d->scan_progress_valid ? "" : "...");
            if(d->scan_progress_valid) {
                snprintf(v->lines[1], sizeof(v->lines[1]), "Channel %u", d->scan_channel);
            } else {
                strcpy(v->lines[1], "Progress unavailable");
            }
        } else {
            strcpy(
                v->lines[0],
                d->phase == FwDiscoverDrain  ? "Cancelling..." :
                d->phase == FwDiscoverCancel ? "Stopping..." :
                d->phase == FwDiscoverAps    ? "Loading AP list..." :
                d->phase == FwDiscoverCheck  ? "Checking board..." :
                                               "Waiting for board...");
        }
        break;
    }
    case FwMenuMessage:
        strcpy(v->title, "Notice");
        notice_rows(m->message, v);
        break;
    case FwMenuTraffic:
        strcpy(v->title, "Traffic scan / deauth");
        strcpy(v->lines[0], m->traffic_deauth ? "Mode: with deauth" : "Mode: passive");
        snprintf(
            v->lines[1], sizeof(v->lines[1]), "Time: %lus", (unsigned long)fw_menu_seconds(m));
        if(m->traffic_deauth)
            snprintf(
                v->lines[2],
                sizeof(v->lines[2]),
                "%s",
                fw_menu_traffic_client_valid(m, d) ? m->traffic_client : "Client: choose...");
        else
            strcpy(v->lines[2], "Clients: any (passive)");
        strcpy(v->lines[3], "Capture to SD...");
        v->highlight = (int)m->traffic_option;
        break;
    case FwMenuTrafficClients: {
        strcpy(v->title, "Choose deauth client");
        if(!d->target_valid)
            strcpy(v->lines[0], "Select an AP first");
        else if(!d->clients_valid || !d->client_count) {
            strcpy(v->lines[0], "No client list yet");
        } else {
            client_rows(m, d, v);
        }
        break;
    }
    case FwMenuTrafficConfirm:
        strcpy(v->title, m->traffic_deauth ? "Capture + deauth" : "Passive capture");
        if(d->target_valid) {
            snprintf(
                v->lines[0],
                sizeof(v->lines[0]),
                "%.16s",
                d->selected.ssid[0] ? d->selected.ssid : "(hidden)");
            strcpy(v->lines[1], d->selected.mac);
        } else
            strcpy(v->lines[0], "Target no longer set");
        snprintf(
            v->lines[2],
            sizeof(v->lines[2]),
            "%s",
            !m->traffic_deauth                 ? "All observed clients" :
            fw_menu_traffic_client_valid(m, d) ? m->traffic_client :
                                                 "Choose a current client");
        snprintf(
            v->lines[3],
            sizeof(v->lines[3]),
            "%lus, max %u attempt%s",
            (unsigned long)fw_menu_seconds(m),
            m->traffic_deauth ? 3 : 1,
            m->traffic_deauth ? "s" : "");
        break;
    case FwMenuAutoConfirm:
        strcpy(v->title, "Auto capture + deauth");
        if(d->target_valid) {
            snprintf(v->lines[0], sizeof(v->lines[0]), "%.32s", d->selected.ssid);
            strcpy(v->lines[1], d->selected.mac);
            strcpy(v->lines[2], "Watch; try each client");
            strcpy(v->lines[3], "60s x3/client; stop on valid");
        } else {
            strcpy(v->lines[0], "Select an AP first");
        }
        break;
    case FwMenuAutoRun:
    case FwMenuBatchRun:
    case FwMenuBatchResults:
    case FwMenuBatchDetail:
    case FwMenuTrafficRun:
        break; /* Filled by fw_traffic_view, keeping all UART work off the GUI thread. */
    case FwMenuAbout:
        strcpy(v->title, "About");
        v->about_visible = m->about_page == 0;
        v->about_frame = (uint8_t)((now / 500u) % 4u);
        /* Runtime fills details from board-reported and compiled build data. */
        break;
    case FwMenuStatus:
        strcpy(v->title, "Terminal/SD status");
        break;
    case FwMenuStartupError:
        strcpy(v->title, "UART or USB busy");
        strcpy(v->lines[0], "Close bridge; retry app");
        break;
    case FwMenuExiting:
        strcpy(v->title, "Exiting...");
        strcpy(v->lines[0], "Finishing SD recording");
        break;
    }
    fw_menu_buttons(m, d, v);
}
