#pragma once
#include <gui/canvas.h>
#include <input/input.h>
#include "../../protocol/shared/wblp_diagnostics.h"
#include "mdns_view.h"
#include "../../protocol/shared/wblp_range.h"
#include "../profiles/profile_view.h"

typedef enum {
    NetClosed,
    NetEdit,
    NetSaved,
    NetStatus,
    NetForgetConfirm,
    NetForgetPending,
    NetForgetComplete,
    NetForgetError,
} NetScreen;
typedef enum {
    DiagClosed,
    DiagName,
    DiagEndpoint,
    DiagPath,
    DiagPostConfirm,
    DiagResult
} NetDiagScreen;

typedef struct {
    NetScreen screen;
    ProfileView profiles;
    MdnsView mdns;
    bool mdns_supported;
    NetDiagScreen diagnostics;
    bool tools_visible;
    uint8_t tool_index;
    bool range_visible, range_stopping, range_timed_out;
    uint8_t range_block, range_cursor;
    uint8_t range_result[WBLP_RANGE_SIZE];
    bool diagnostics_supported, tcp_supported, http_supported, https_supported, get_supported,
        get_result;
    bool path_supported, path_get, custom_result;
    uint8_t path_kind, path_length, path[WBLP_HTTP_PATH_MAX];
    uint8_t endpoint[WBLP_DIAG_ENDPOINT_LEN];
    uint8_t result[WBLP_DIAG_HTTP_RESULT_LEN];
    bool length_checked, length_present;
    bool path_preview, preview_requested, preview_checked, path_post, post_result;
    uint8_t preview_size, preview[WBLP_HTTP_PREVIEW_MAX];
    uint32_t response_length;
    uint8_t hostname[WBLP_DIAG_NAME_MAX], hostname_len, resolved[4];
    uint8_t status[WBLP_NET_STATE_LEN];
    uint8_t address[6], auth, ssid_len;
    uint8_t ssid[WBLP_WIFI_SSID_MAX];
    uint8_t password[WBLP_NET_PASSWORD_MAX];
    uint8_t password_len, page, row, col;
    bool length_error, wifi_load, wifi_commit;
    uint8_t wifi_notice, wifi_match_len;
    uint8_t wifi_match[WBLP_NET_CONNECT_MAX];
} NetView;

// A mixed WPA/WPA2 access point can be joined using the WPA2 minimum.
static inline uint8_t net_view_join_auth(uint8_t advertised) {
    return advertised == WBLP_WIFI_AUTH_WPA_MIXED ? WBLP_WIFI_AUTH_WPA2 : advertised;
}

void net_view_open(NetView* net, const uint8_t* ap);
void net_view_close(NetView* net);
void net_view_open_range(NetView* net);
bool net_view_range_reply(NetView* net, uint8_t request, const WblpFrame* frame);
uint8_t net_view_range_timeout(NetView* net, uint8_t request);
uint8_t net_view_input(NetView* net, InputKey key);
uint8_t net_view_profile_result(NetView* net);
bool net_view_profile_save(const NetView* net, ServerProfile* entry);
size_t net_view_request(NetView* net, uint8_t out[WBLP_NET_CONNECT_MAX]);
size_t net_view_dns_request(NetView* net, uint8_t out[WBLP_DIAG_NAME_MAX]);
void net_view_draw(Canvas* canvas, const NetView* net, bool online);
