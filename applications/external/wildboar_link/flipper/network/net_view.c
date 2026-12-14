#include "net_view.h"
#include <stdio.h>
#include <furi_hal_rtc.h>
#include <string.h>

static const char keyboard[][4][11] = {
    {"abcdefghij", "klmnopqrst", "uvwxyz0123", "456789-_. "},
    {"ABCDEFGHIJ", "KLMNOPQRST", "UVWXYZ0123", "456789-_. "},
    {"!\"#$%&'()*", "+,/:;<=>?@", "[\\]^`{|}~ ", "-_.0123456"}};
static const char numeric[][4] = {"123", "456", "789", ".0:"};
static const char* const tcp_controls[] = {"Clear", "Del", "Check"};
static const char* const controls[] = {"Page", "Del", "Join"};

void net_view_open(NetView* net, const uint8_t* ap) {
    net_view_close(net);
    net->screen = NetEdit;
    net->wifi_load = true;
    memcpy(net->address, ap + WBLP_WIFI_BSSID, sizeof(net->address));
    net->auth = net_view_join_auth(ap[WBLP_WIFI_AUTH]);
    net->ssid_len = ap[WBLP_WIFI_SSID_LENGTH];
    memcpy(net->ssid, ap + WBLP_WIFI_SSID, net->ssid_len);
    if(net->auth == WBLP_WIFI_AUTH_OPEN) {
        net->row = 4;
        net->col = 2;
    }
}

void net_view_close(NetView* net) {
    wblp_clear_secret(net->password, sizeof(net->password));
    wblp_clear_secret(net->wifi_match, sizeof(net->wifi_match));
    memset(net, 0, sizeof(*net));
}

static void diag_result(NetView* net, uint8_t kind) {
    memset(net->result, 0, sizeof(net->result));
    net->result[0] = kind;
    net->result[1] = WBLP_DIAG_RUNNING;
    net->diagnostics = DiagResult;
    net->get_result = false;
    net->custom_result = false;
    net->post_result = false;
    net->length_checked = net->length_present = false;
    net->preview_requested = net->preview_checked = false;
    net->preview_size = 0;
    wblp_clear_secret(net->preview, sizeof(net->preview));
}

static bool https_available(const NetView* net) {
    return net->https_supported && net->hostname_len && !memcmp(net->resolved, net->endpoint, 4);
}

static bool profile_result_ready(const NetView* net) {
    return !net->get_result && !net->custom_result && net->result[0] >= WBLP_DIAG_TCP &&
           net->result[0] <= WBLP_DIAG_HTTPS && net->result[1] >= WBLP_DIAG_OK &&
           net->result[1] != WBLP_DIAG_NO_ADDRESS &&
           wblp_diag_valid_endpoint(net->endpoint, sizeof(net->endpoint));
}

bool net_view_profile_save(const NetView* net, ServerProfile* entry) {
    if(!profile_result_ready(net)) return false;
    memset(entry, 0, sizeof(*entry));
    memcpy(entry->endpoint, net->endpoint, sizeof(entry->endpoint));
    if(net->hostname_len && !memcmp(net->resolved, net->endpoint, 4)) {
        entry->host_length = net->hostname_len;
        memcpy(entry->host, net->hostname, entry->host_length);
    }
    entry->kind = net->result[0];
    entry->status = net->result[1];
    entry->elapsed_ms = wblp_u16(net->result + 4);
    if(entry->kind != WBLP_DIAG_TCP) entry->http_status = wblp_u16(net->result + 10);
    entry->checked_at = furi_hal_rtc_get_timestamp();
    return profile_valid(entry);
}

static uint8_t start_profile(NetView* net) {
    ProfileView* view = &net->profiles;
    const ServerProfile* entry = &view->store.entries[view->index];
    view->selected = *entry;
    view->visible = false;
    view->return_to_list = true;
    memcpy(net->endpoint, entry->endpoint, sizeof(net->endpoint));
    net->hostname_len = 0;
    memset(net->resolved, 0, sizeof(net->resolved));
    if(entry->host_length) {
        memcpy(net->password, entry->host, entry->host_length);
        net->password_len = entry->host_length;
        view->run = ProfileRunDns;
        diag_result(net, WBLP_DIAG_DNS);
        return WBLP_NET_DNS_LOOKUP;
    }
    view->run = ProfileRunTcp;
    diag_result(net, WBLP_DIAG_TCP);
    return WBLP_NET_TCP_CHECK;
}

uint8_t net_view_profile_result(NetView* net) {
    ProfileView* view = &net->profiles;
    if(view->run == ProfileRunIdle || !view->return_to_list || net->diagnostics != DiagResult ||
       net->result[1] <= WBLP_DIAG_RUNNING)
        return 0;
    if(view->run == ProfileRunDns && net->result[0] == WBLP_DIAG_DNS &&
       net->result[1] == WBLP_DIAG_OK) {
        memcpy(net->endpoint, net->resolved, 4);
        if(wblp_diag_valid_endpoint(net->endpoint, sizeof(net->endpoint))) {
            diag_result(net, WBLP_DIAG_TCP);
            view->run = ProfileRunTcp;
            return WBLP_NET_TCP_CHECK;
        }
        net->result[1] = WBLP_DIAG_UNAVAILABLE;
    }
    if(view->run == ProfileRunTcp && net->result[0] == WBLP_DIAG_TCP &&
       net->result[1] == WBLP_DIAG_OK && view->selected.kind != WBLP_DIAG_TCP) {
        const bool https = view->selected.kind == WBLP_DIAG_HTTPS;
        diag_result(net, view->selected.kind);
        view->run = ProfileRunHttp;
        return https ? WBLP_NET_HTTPS_HEAD : WBLP_NET_HTTP_HEAD;
    }

    ServerProfile* entry = &view->selected;
    if(view->run != ProfileRunDns) memcpy(entry->endpoint, net->endpoint, sizeof(entry->endpoint));
    entry->status = net->result[1] == WBLP_DIAG_NO_ADDRESS ? WBLP_DIAG_FAILED : net->result[1];
    entry->elapsed_ms = wblp_u16(net->result + 4);
    entry->http_status = view->run == ProfileRunHttp ? wblp_u16(net->result + 10) : 0;
    entry->checked_at = furi_hal_rtc_get_timestamp();
    view->run = ProfileRunIdle;
    if(profile_valid(entry)) view->pending = ProfileUpdate;
    return 0;
}

static uint8_t profiles_input(NetView* net, InputKey key) {
    ProfileView* view = &net->profiles;
    if(key == InputKeyBack) {
        if(view->confirm_delete)
            view->confirm_delete = false;
        else
            view->visible = false;
        return 0;
    }
    if(!view->store.count || view->pending) return 0;
    if(view->confirm_delete) {
        if(key == InputKeyOk) {
            view->selected = view->store.entries[view->index];
            view->pending = ProfileDelete;
            view->confirm_delete = false;
        }
        return 0;
    }
    view->message = ProfileNoMessage;
    if(key == InputKeyUp && view->index) --view->index;
    if(key == InputKeyDown && view->index + 1 < view->store.count) ++view->index;
    if(key == InputKeyRight) view->confirm_delete = true;
    const uint8_t kind = view->store.entries[view->index].kind;
    const bool supported = kind == WBLP_DIAG_TCP ||
                           (kind == WBLP_DIAG_HTTP && net->http_supported) ||
                           (kind == WBLP_DIAG_HTTPS && net->https_supported);
    if(key == InputKeyOk && net->tcp_supported && supported &&
       net->status[0] == WBLP_NET_CONNECTED)
        return start_profile(net);
    return 0;
}

static void reset_range_result(NetView* net) {
    net->range_timed_out = false;
    net->range_cursor = 0;
    memset(net->range_result, 0, sizeof(net->range_result));
}

void net_view_open_range(NetView* net) {
    net->range_visible = true;
    if(net->range_stopping) return;
    net->range_block = net->status[WBLP_NET_IP_OFFSET + 3] / WBLP_RANGE_WIDTH;
    reset_range_result(net);
}

bool net_view_range_reply(NetView* net, uint8_t request, const WblpFrame* frame) {
    const uint8_t* data = frame->payload;
    if(frame->type != WBLP_RANGE_RESULT || !wblp_range_valid(data, frame->size)) return false;
    if(request == WBLP_RANGE_STOP) {
        if(data[WBLP_RANGE_STATE] != WBLP_RANGE_IDLE || data[WBLP_RANGE_PROGRESS] ||
           wblp_u32(data + WBLP_RANGE_FOUND))
            return false;
        net->range_stopping = false;
        if(!net->range_timed_out) reset_range_result(net);
        return true;
    }
    if(!net->range_visible || net->range_stopping) return true;
    if(data[WBLP_RANGE_STATE] == WBLP_RANGE_RUNNING ||
       data[WBLP_RANGE_STATE] == WBLP_RANGE_READY) {
        const uint8_t* ip = net->status + WBLP_NET_IP_OFFSET;
        const uint8_t* first = data + WBLP_RANGE_FIRST;
        if(memcmp(first, ip, 3) || first[3] != net->range_block * WBLP_RANGE_WIDTH) return false;
    }
    memcpy(net->range_result, data, sizeof(net->range_result));
    const unsigned found = __builtin_popcount(wblp_u32(data + WBLP_RANGE_FOUND));
    if(net->range_cursor >= found) net->range_cursor = found ? found - 1 : 0;
    return true;
}

uint8_t net_view_range_timeout(NetView* net, uint8_t request) {
    if(!net->range_stopping || request == WBLP_RANGE_STOP) {
        net->range_timed_out = true;
        net->range_result[WBLP_RANGE_STATE] = WBLP_RANGE_FAILED;
    }
    net->range_stopping = request != WBLP_RANGE_STOP;
    return net->range_stopping ? WBLP_RANGE_STOP : 0;
}

static uint8_t range_input(NetView* net, InputKey key) {
    const bool running = net->range_result[WBLP_RANGE_STATE] == WBLP_RANGE_RUNNING;
    if(key == InputKeyBack) net->range_visible = false;
    if(net->range_stopping) return 0;
    if(running && (key == InputKeyBack || key == InputKeyOk)) {
        net->range_stopping = true;
        return WBLP_RANGE_STOP;
    }
    if(key == InputKeyDown) {
        const uint32_t found = wblp_u32(net->range_result + WBLP_RANGE_FOUND);
        if(net->range_cursor + 1 < __builtin_popcount(found)) ++net->range_cursor;
    } else if(key == InputKeyUp && net->range_cursor) {
        --net->range_cursor;
    } else if(!running && (key == InputKeyLeft || key == InputKeyRight)) {
        const unsigned step = key == InputKeyRight ? 1 : WBLP_RANGE_BLOCKS - 1;
        net->range_block = (net->range_block + step) % WBLP_RANGE_BLOCKS;
        reset_range_result(net);
    } else if(!running && key == InputKeyOk) {
        reset_range_result(net);
        net->range_result[WBLP_RANGE_STATE] = WBLP_RANGE_RUNNING;
        return WBLP_RANGE_START;
    }
    return 0;
}

typedef enum {
    ToolPing,
    ToolRange,
    ToolDns,
    ToolTcp,
    ToolMdns,
    ToolProfiles,
    ToolCount
} NetworkTool;

static unsigned network_tools(const NetView* net, NetworkTool tools[ToolCount]) {
    unsigned count = 0;
    if(net->diagnostics_supported) {
        tools[count++] = ToolPing;
        tools[count++] = ToolRange;
        tools[count++] = ToolDns;
    }
    if(net->tcp_supported && net->diagnostics_supported) tools[count++] = ToolTcp;
    if(net->mdns_supported) tools[count++] = ToolMdns;
    if(net->tcp_supported) tools[count++] = ToolProfiles;
    return count;
}

static uint8_t network_tools_input(NetView* net, InputKey key) {
    NetworkTool tools[ToolCount];
    const unsigned count = network_tools(net, tools);
    if(key == InputKeyBack) net->tools_visible = false;
    if(key == InputKeyUp && net->tool_index) --net->tool_index;
    if(key == InputKeyDown && net->tool_index + 1u < count) ++net->tool_index;
    if(key != InputKeyOk || net->tool_index >= count) return 0;

    net->tools_visible = false;
    switch(tools[net->tool_index]) {
    case ToolPing:
        diag_result(net, WBLP_DIAG_PING);
        return WBLP_NET_PING_GATEWAY;
    case ToolRange:
        net_view_open_range(net);
        break;
    case ToolDns:
    case ToolTcp:
        net->diagnostics = tools[net->tool_index] == ToolDns ? DiagName : DiagEndpoint;
        net->hostname_len = 0;
        net->page = net->row = net->col = net->password_len = 0;
        break;
    case ToolMdns:
        net->mdns.visible = true;
        break;
    case ToolProfiles:
        net->profiles.visible = true;
        net->profiles.pending = ProfileLoad;
        break;
    case ToolCount:
        break;
    }
    return 0;
}

uint8_t net_view_input(NetView* net, InputKey key) {
    if(net->diagnostics == DiagPostConfirm) {
        if(key == InputKeyBack) {
            net->diagnostics = DiagPath;
        } else if(
            key == InputKeyRight && net->status[0] == WBLP_NET_CONNECTED && https_available(net) &&
            wblp_http_valid_post_path(net->password, net->password_len)) {
            memcpy(net->path, net->password, net->password_len);
            net->path_length = net->password_len;
            wblp_clear_secret(net->password, sizeof(net->password));
            net->password_len = 0;
            diag_result(net, WBLP_DIAG_HTTPS);
            net->custom_result = net->post_result = true;
            return WBLP_NET_HTTPS_POST;
        }
        return 0;
    }
    if(net->range_visible) return range_input(net, key);
    if(net->range_stopping && key != InputKeyBack) return 0;
    if(key == InputKeyUp && net->screen == NetStatus && net->diagnostics == DiagResult &&
       net->status[0] == WBLP_NET_CONNECTED && net->result[0] == WBLP_DIAG_PING &&
       net->result[1] > WBLP_DIAG_RUNNING) {
        net_view_open_range(net);
        return 0;
    }
    if(net->profiles.visible) return profiles_input(net, key);
    if(net->mdns.visible) return mdns_view_input(&net->mdns, key);
    if(net->tools_visible) return network_tools_input(net, key);
    if(key == InputKeyOk && net->screen == NetStatus && net->diagnostics == DiagClosed &&
       net->status[0] == WBLP_NET_CONNECTED) {
        net->tools_visible = true;
        return 0;
    }
    if(key == InputKeyUp && net->screen == NetStatus && net->diagnostics == DiagClosed &&
       net->status[0] == WBLP_NET_CONNECTED && net->tcp_supported) {
        net->profiles.visible = true;
        net->profiles.pending = ProfileLoad;
        return 0;
    }
    if(key == InputKeyDown && net->diagnostics == DiagResult && profile_result_ready(net)) {
        net->profiles.pending = ProfileSave;
        return 0;
    }
    if(key == InputKeyDown && net->screen == NetStatus && net->diagnostics == DiagClosed &&
       net->status[0] == WBLP_NET_CONNECTED && net->mdns_supported) {
        net->mdns.visible = true;
        return 0;
    }
    if(net->screen == NetForgetConfirm) {
        if(key == InputKeyBack) {
            net->screen = NetSaved;
        } else if(key == InputKeyOk) {
            wblp_clear_secret(net->password, sizeof(net->password));
            net->password_len = 0;
            net->screen = NetForgetPending;
        }
        return 0;
    }
    if(net->screen == NetForgetPending) return 0;
    if(net->screen == NetForgetError && key == InputKeyOk) {
        net->screen = NetForgetPending;
        return 0;
    }
    if(net->screen == NetForgetComplete && key == InputKeyOk) {
        net->screen = NetEdit;
        return 0;
    }
    if(key == InputKeyBack) {
        if(net->diagnostics != DiagClosed) {
            const bool cancel = net->diagnostics == DiagResult &&
                                net->result[1] == WBLP_DIAG_RUNNING;
            net->diagnostics = DiagClosed;
            net->path_length = 0;
            wblp_clear_secret(net->path, sizeof(net->path));
            net->preview_size = 0;
            wblp_clear_secret(net->preview, sizeof(net->preview));
            if(net->profiles.return_to_list) {
                net->profiles.visible = true;
                net->profiles.return_to_list = false;
                net->profiles.run = ProfileRunIdle;
            }
            net->password_len = 0;
            wblp_clear_secret(net->password, sizeof(net->password));
            return cancel ? WBLP_NET_DIAG_CANCEL : 0;
        }
        const bool connected = net->screen == NetStatus;
        net_view_close(net);
        return connected ? WBLP_NET_DISCONNECT : 0;
    }
    if(net->screen == NetSaved) {
        if(key == InputKeyRight) {
            net->screen = NetForgetConfirm;
        } else if(key == InputKeyUp) {
            wblp_clear_secret(net->password, sizeof(net->password));
            net->password_len = 0;
            net->screen = NetEdit;
        } else if(key == InputKeyOk) {
            net->screen = NetStatus;
            net->status[0] = WBLP_NET_CONNECTING;
            return WBLP_NET_CONNECT;
        }
        return 0;
    }
    const bool dns = net->diagnostics == DiagName;
    const bool tcp = net->diagnostics == DiagEndpoint;
    const bool path = net->diagnostics == DiagPath;
    if(!dns && !tcp && !path && net->screen == NetStatus) {
        if(key == InputKeyUp && net->path_supported && net->diagnostics == DiagResult &&
           net->result[1] >= WBLP_DIAG_OK &&
           (net->result[0] == WBLP_DIAG_HTTP || net->result[0] == WBLP_DIAG_HTTPS)) {
            net->path_kind = net->result[0];
            net->path_get = net->get_result;
            net->path_preview = net->preview_requested;
            net->path_post = false;
            net->preview_size = 0;
            wblp_clear_secret(net->preview, sizeof(net->preview));
            net->diagnostics = DiagPath;
            net->page = net->row = net->col = 0;
            net->password[0] = '/';
            net->password_len = 1;
            net->length_error = false;
            return 0;
        }
        if(key == InputKeyLeft && net->get_supported && net->diagnostics == DiagResult &&
           !net->get_result && !net->custom_result && net->result[1] == WBLP_DIAG_OK &&
           (net->result[0] == WBLP_DIAG_HTTP || net->result[0] == WBLP_DIAG_HTTPS)) {
            const uint8_t kind = net->result[0];
            if(kind == WBLP_DIAG_HTTPS && !https_available(net)) return 0;
            diag_result(net, kind);
            net->get_result = true;
            return kind == WBLP_DIAG_HTTPS ? WBLP_NET_HTTPS_GET : WBLP_NET_HTTP_GET;
        }
        if(key == InputKeyOk && net->diagnostics == DiagResult &&
           net->result[0] == WBLP_DIAG_TCP && net->result[1] == WBLP_DIAG_OK &&
           https_available(net)) {
            diag_result(net, WBLP_DIAG_HTTPS);
            return WBLP_NET_HTTPS_HEAD;
        }
        if(key == InputKeyRight && net->http_supported && net->diagnostics == DiagResult &&
           net->result[0] == WBLP_DIAG_TCP && net->result[1] == WBLP_DIAG_OK) {
            diag_result(net, WBLP_DIAG_HTTP);
            return WBLP_NET_HTTP_HEAD;
        }
        if(key == InputKeyOk && net->tcp_supported && net->diagnostics == DiagResult &&
           net->result[0] == WBLP_DIAG_DNS && net->result[1] == WBLP_DIAG_OK) {
            net->diagnostics = DiagEndpoint;
            net->row = net->col = 0;
            net->length_error = false;
            net->password_len = snprintf(
                (char*)net->password,
                sizeof(net->password),
                "%u.%u.%u.%u:",
                net->result[6],
                net->result[7],
                net->result[8],
                net->result[9]);
            return 0;
        }
        if(net->diagnostics == DiagClosed && net->diagnostics_supported &&
           net->status[0] == WBLP_NET_CONNECTED) {
            if(key == InputKeyLeft) {
                diag_result(net, WBLP_DIAG_PING);
                return WBLP_NET_PING_GATEWAY;
            }
            if(key == InputKeyRight) {
                net->diagnostics = DiagName;
                net->hostname_len = 0;
                net->page = net->row = net->col = net->password_len = 0;
                net->length_error = false;
            }
        }
        return 0;
    }
    if(net->screen != NetEdit && !dns && !tcp && !path) return 0;
    if(!dns && !tcp && !path && net->auth == WBLP_WIFI_AUTH_OPEN) {
        if(key != InputKeyOk) return 0;
        net->screen = NetStatus;
        net->status[0] = WBLP_NET_CONNECTING;
        return WBLP_NET_CONNECT;
    }
    net->length_error = false;
    const unsigned columns = net->row == 4 ? (path ? 4 : 3) : tcp ? 3 : 10;
    switch(key) {
    case InputKeyLeft:
        net->col = (net->col + columns - 1) % columns;
        break;
    case InputKeyRight:
        net->col = (net->col + 1) % columns;
        break;
    case InputKeyUp:
    case InputKeyDown:
        net->row = (net->row + (key == InputKeyUp ? 4 : 1)) % 5;
        if(net->row == 4 && net->col > (path ? 3 : 2)) net->col = path ? 3 : 2;
        break;
    case InputKeyOk:
        if(net->row < 4) {
            const uint8_t limit = path ? WBLP_HTTP_PATH_MAX :
                                  tcp  ? WBLP_DIAG_ENDPOINT_TEXT :
                                  dns  ? WBLP_DIAG_NAME_MAX :
                                         WBLP_NET_PASSWORD_MAX;
            if(net->password_len < limit) {
                net->password[net->password_len++] = tcp ? numeric[net->row][net->col] :
                                                           keyboard[net->page][net->row][net->col];
            }
        } else if(!net->col) {
            if(tcp)
                net->password_len = 0;
            else
                net->page = (net->page + 1) % (sizeof(keyboard) / sizeof(keyboard[0]));
        } else if(net->col == 1) {
            if(net->password_len) net->password[--net->password_len] = 0;
        } else if(path) {
            if(net->col == 2) {
                if(net->path_post) {
                    net->path_post = false;
                } else if(net->path_preview) {
                    net->path_preview = net->path_get = false;
                    net->path_post = net->path_kind == WBLP_DIAG_HTTPS;
                } else if(net->path_get) {
                    net->path_preview = true;
                } else if(net->get_supported) {
                    net->path_get = true;
                }
                break;
            }
            if(net->path_post) {
                if(https_available(net) &&
                   wblp_http_valid_post_path(net->password, net->password_len))
                    net->diagnostics = DiagPostConfirm;
                else
                    net->length_error = true;
                break;
            }
            if(wblp_http_valid_path(net->password, net->password_len) &&
               (net->path_kind == WBLP_DIAG_HTTP || https_available(net))) {
                memcpy(net->path, net->password, net->password_len);
                net->path_length = net->password_len;
                wblp_clear_secret(net->password, sizeof(net->password));
                net->password_len = 0;
                const bool tls = net->path_kind == WBLP_DIAG_HTTPS;
                diag_result(net, net->path_kind);
                net->get_result = net->path_get;
                net->custom_result = true;
                if(net->path_preview) {
                    net->preview_requested = true;
                    return WBLP_NET_HTTP_PREVIEW_START;
                }
                return tls ? (net->path_get ? WBLP_NET_HTTPS_GET : WBLP_NET_HTTPS_HEAD) :
                             (net->path_get ? WBLP_NET_HTTP_GET : WBLP_NET_HTTP_HEAD);
            }
            net->length_error = true;
        } else if(tcp) {
            if(wblp_diag_parse_endpoint(net->password, net->password_len, net->endpoint)) {
                diag_result(net, WBLP_DIAG_TCP);
                return WBLP_NET_TCP_CHECK;
            }
            net->length_error = true;
        } else if(dns) {
            if(wblp_diag_valid_name(net->password, net->password_len)) {
                diag_result(net, WBLP_DIAG_DNS);
                return WBLP_NET_DNS_LOOKUP;
            }
            net->length_error = true;
        } else if(net->password_len >= 8) {
            net->screen = NetStatus;
            net->status[0] = WBLP_NET_CONNECTING;
            return WBLP_NET_CONNECT;
        } else {
            net->length_error = true;
        }
        break;
    default:
        break;
    }
    return 0;
}

size_t net_view_request(NetView* net, uint8_t out[WBLP_NET_CONNECT_MAX]) {
    const size_t length = WBLP_NET_CONNECT_HEADER + net->ssid_len + net->password_len;
    memcpy(out, net->address, sizeof(net->address));
    out[6] = net->auth;
    out[WBLP_NET_SSID_LEN] = net->ssid_len;
    out[WBLP_NET_PASSWORD_LEN] = net->password_len;
    memcpy(out + WBLP_NET_CONNECT_HEADER, net->ssid, net->ssid_len);
    memcpy(out + WBLP_NET_CONNECT_HEADER + net->ssid_len, net->password, net->password_len);
    wblp_clear_secret(net->password, sizeof(net->password));
    net->password_len = 0;
    return length;
}

size_t net_view_dns_request(NetView* net, uint8_t out[WBLP_DIAG_NAME_MAX]) {
    const uint8_t length = net->password_len;
    memcpy(out, net->password, length);
    memcpy(net->hostname, net->password, length);
    net->hostname_len = length;
    memset(net->resolved, 0, sizeof(net->resolved));
    wblp_clear_secret(net->password, sizeof(net->password));
    net->password_len = 0;
    return length;
}

static void key_label(Canvas* canvas, const char* label, int x, int y, bool focused) {
    if(focused) {
        canvas_draw_box(canvas, x - 1, y - 7, canvas_string_width(canvas, label) + 2, 9);
        canvas_set_color(canvas, ColorWhite);
    }
    canvas_draw_str(canvas, x, y, label);
    canvas_set_color(canvas, ColorBlack);
}

static void draw_address(Canvas* canvas, const char* label, const uint8_t* ip, int y) {
    char line[30];
    if(ip[0] || ip[1] || ip[2] || ip[3]) {
        snprintf(line, sizeof(line), "%s %u.%u.%u.%u", label, ip[0], ip[1], ip[2], ip[3]);
    } else {
        snprintf(line, sizeof(line), "%s --", label);
    }
    canvas_draw_str(canvas, 2, y, line);
}

static void draw_diagnostic(Canvas* canvas, const NetView* net) {
    if(net->preview_size) {
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, 2, 8, "Text preview   Back");
        for(size_t i = 0; i < net->preview_size; i += 16) {
            char text[17];
            const size_t left = net->preview_size - i;
            const size_t size = left < 16 ? left : 16;
            memcpy(text, net->preview + i, size);
            text[size] = 0;
            canvas_draw_str(canvas, 2, 17 + (i / 16) * 9, text);
        }
        return;
    }
    const uint8_t* p = net->result;
    char line[32];
    const bool web = p[0] == WBLP_DIAG_HTTP || p[0] == WBLP_DIAG_HTTPS;
    if(web) {
        snprintf(
            line,
            sizeof(line),
            "%s %s %s",
            p[0] == WBLP_DIAG_HTTPS ? "HTTPS" : "HTTP",
            net->post_result ? "POST" :
            net->get_result  ? "GET" :
                               "HEAD",
            net->custom_result ? "path" : "/");
        canvas_draw_str(canvas, 2, 20, line);
    } else if(p[0] == WBLP_DIAG_TCP) {
        snprintf(
            line, sizeof(line), "%u.%u.%u.%u:%u", p[6], p[7], p[8], p[9], (unsigned)wblp_u16(p + 2));
        canvas_draw_str(canvas, 2, 20, wblp_u16(p + 2) ? line : "TCP check");
    } else {
        canvas_draw_str(
            canvas, 2, 20, p[0] == WBLP_DIAG_PING ? "Gateway ping" : "DNS IPv4 lookup");
    }
    switch(p[1]) {
    case WBLP_DIAG_RUNNING:
        canvas_draw_str(canvas, 2, 35, "Checking...");
        break;
    case WBLP_DIAG_OK:
        if(p[0] == WBLP_DIAG_PING) {
            snprintf(line, sizeof(line), "%u/%u replies", p[3], p[2]);
            canvas_draw_str(canvas, 2, 34, line);
            snprintf(line, sizeof(line), "Average %u ms", (unsigned)wblp_u16(p + 4));
            canvas_draw_str(canvas, 2, 46, line);
        } else if(p[0] == WBLP_DIAG_HTTP || p[0] == WBLP_DIAG_HTTPS) {
            snprintf(
                line,
                sizeof(line),
                "%s %u  %u ms",
                p[0] == WBLP_DIAG_HTTPS ? "HTTPS" : "HTTP",
                (unsigned)wblp_u16(p + 10),
                (unsigned)wblp_u16(p + 4));
            canvas_draw_str(canvas, 2, 37, line);
        } else if(p[0] == WBLP_DIAG_TCP) {
            snprintf(line, sizeof(line), "Connected in %u ms", (unsigned)wblp_u16(p + 4));
            canvas_draw_str(canvas, 2, 37, line);
        } else {
            snprintf(line, sizeof(line), "IPv4 %u.%u.%u.%u", p[6], p[7], p[8], p[9]);
            canvas_draw_str(canvas, 2, 37, line);
        }
        break;
    case WBLP_DIAG_TIMEOUT:
        if(p[0] == WBLP_DIAG_PING && p[2]) {
            snprintf(line, sizeof(line), "%u/%u replies", p[3], p[2]);
            canvas_draw_str(canvas, 2, 34, line);
        }
        canvas_draw_str(
            canvas, 2, 46, net->post_result ? "Delivery unknown" : "No reply before timeout");
        break;
    case WBLP_DIAG_NO_ADDRESS:
        canvas_draw_str(canvas, 2, 35, "No IPv4 answer");
        break;
    case WBLP_DIAG_UNAVAILABLE:
        canvas_draw_str(canvas, 2, 35, "Target unavailable");
        break;
    case WBLP_DIAG_REFUSED:
        canvas_draw_str(canvas, 2, 35, "Connection refused");
        break;
    case WBLP_DIAG_UNREACHABLE:
        canvas_draw_str(canvas, 2, 35, "Address unreachable");
        break;
    case WBLP_DIAG_TLS_FAILED:
        canvas_draw_str(canvas, 2, 35, "TLS connection failed");
        break;
    case WBLP_DIAG_CERTIFICATE:
        canvas_draw_str(canvas, 2, 35, "Certificate rejected");
        break;
    case WBLP_DIAG_CLOCK:
        canvas_draw_str(canvas, 2, 35, "Check Flipper clock");
        break;
    case WBLP_DIAG_FAILED:
        canvas_draw_str(canvas, 2, 35, "Check failed");
        break;
    default:
        canvas_draw_str(canvas, 2, 35, "Check ended");
        break;
    }
    if(web && p[1] == WBLP_DIAG_OK && net->preview_requested) {
        canvas_draw_str(
            canvas, 2, 46, net->preview_checked ? "No text preview" : "Loading text...");
    } else if(web && p[1] == WBLP_DIAG_OK && net->length_present) {
        snprintf(line, sizeof(line), "Length %lu B", (unsigned long)net->response_length);
        canvas_draw_str(canvas, 2, 46, line);
    }
    const char* footer = p[1] == WBLP_DIAG_RUNNING ? "Back: Cancel" : "Back: Network";
    if(net->tcp_supported && p[0] == WBLP_DIAG_DNS && p[1] == WBLP_DIAG_OK)
        footer = "OK: TCP   Back";
    if(net->http_supported && p[0] == WBLP_DIAG_TCP && p[1] == WBLP_DIAG_OK)
        footer = https_available(net) ? "OK: HTTPS  R: HTTP" : "Right: HTTP   Back";
    if(profile_result_ready(net)) {
        const char* save = "Down: Save profile";
        if(net->get_supported && web && p[1] == WBLP_DIAG_OK) save = "L: GET  Down: Save";
        if(net->profiles.message == ProfileSaved)
            save = "Profile saved";
        else if(net->profiles.message == ProfileFull)
            save = "Profiles full";
        else if(net->profiles.message == ProfileDamaged)
            save = "Profiles file damaged";
        else if(net->profiles.message == ProfileIoError)
            save = "microSD unavailable";
        canvas_draw_str(canvas, 2, 53, save);
    }
    if(p[0] == WBLP_DIAG_PING && p[1] > WBLP_DIAG_RUNNING) footer = "Up: IP Range  Back";
    if(net->path_supported && web && p[1] >= WBLP_DIAG_OK) footer = "Up: Path  Back";
    canvas_draw_str(canvas, 2, 62, footer);
}

static void draw_range(Canvas* canvas, const NetView* net) {
    const uint8_t* ip = net->status + WBLP_NET_IP_OFFSET;
    const uint8_t* p = net->range_result;
    const uint32_t found = wblp_u32(p + WBLP_RANGE_FOUND);
    const unsigned first = net->range_block * WBLP_RANGE_WIDTH;
    char line[40];
    canvas_clear(canvas);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 2, 10, "IP Range");
    canvas_set_font(canvas, FontSecondary);
    snprintf(
        line,
        sizeof(line),
        "%u.%u.%u.%u-%u",
        ip[0],
        ip[1],
        ip[2],
        first,
        first + WBLP_RANGE_WIDTH - 1);
    canvas_draw_str(canvas, 2, 22, line);
    const char* hint = "L/R: Range OK: Start";
    const unsigned replies = __builtin_popcount(found);
    if(net->range_timed_out) {
        canvas_draw_str(canvas, 2, 37, "No module reply");
        if(net->range_stopping) hint = "Stopping...  Back";
    } else if(net->range_stopping) {
        canvas_draw_str(canvas, 2, 37, "Stopping check...");
        hint = "Back";
    } else if(p[0] == WBLP_RANGE_RUNNING || (p[0] == WBLP_RANGE_READY && found)) {
        const bool running = p[0] == WBLP_RANGE_RUNNING;
        if(running)
            snprintf(line, sizeof(line), "%u/32  %u replied", p[1], replies);
        else
            snprintf(line, sizeof(line), "%u/%u replies", net->range_cursor + 1, replies);
        canvas_draw_str(canvas, 2, 35, line);
        unsigned index = net->range_cursor;
        for(unsigned bit = 0; bit < WBLP_RANGE_WIDTH; ++bit) {
            if(!(found & (UINT32_C(1) << bit))) continue;
            if(index--) continue;
            snprintf(line, sizeof(line), "%u.%u.%u.%u", ip[0], ip[1], ip[2], first + bit);
            canvas_draw_str(canvas, 2, 48, line);
            break;
        }
        hint = running ? (replies > 1 ? "OK: Stop  Up/D: List" : "OK: Stop  Back") :
                         "Up/D: List L/R: Range";
    } else if(p[0] == WBLP_RANGE_READY) {
        canvas_draw_str(canvas, 2, 37, "No ping replies");
    } else if(p[0] == WBLP_RANGE_FAILED) {
        canvas_draw_str(canvas, 2, 37, "Range check failed");
    } else {
        canvas_draw_str(canvas, 2, 37, "Local subnet only");
    }
    canvas_draw_str(canvas, 2, 62, hint);
}

static void draw_network_tools(Canvas* canvas, const NetView* net) {
    static const char* const labels[ToolCount] = {
        "Ping gateway",
        "Find IPs (ping range)",
        "DNS lookup",
        "Check TCP port",
        "Local services (mDNS)",
        "Saved server profiles",
    };
    NetworkTool tools[ToolCount];
    const unsigned count = network_tools(net, tools);
    const unsigned first = net->tool_index > 3 ? net->tool_index - 3 : 0;
    canvas_clear(canvas);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 3, 10, "Network Tools");
    canvas_set_font(canvas, FontSecondary);
    if(!count) canvas_draw_str(canvas, 3, 30, "No tools on this module");
    for(unsigned index = first; index < count && index < first + 4; ++index) {
        const unsigned y = 21 + (index - first) * 11;
        if(index == net->tool_index) {
            canvas_draw_box(canvas, 1, y - 8, 121, 10);
            canvas_set_color(canvas, ColorWhite);
        }
        canvas_draw_str(canvas, 6, y, labels[tools[index]]);
        canvas_set_color(canvas, ColorBlack);
    }
    if(first) canvas_draw_str(canvas, 123, 22, "^");
    if(first + 4 < count) canvas_draw_str(canvas, 123, 54, "v");
    canvas_draw_str(canvas, 3, 63, "OK: Open   Back: Status");
}

void net_view_draw(Canvas* canvas, const NetView* net, bool online) {
    if(net->range_visible && online) {
        draw_range(canvas, net);
        return;
    }
    char line[40];
    canvas_clear(canvas);
    canvas_set_font(canvas, FontPrimary);
    if(net->diagnostics != DiagPostConfirm) canvas_draw_str(canvas, 2, 10, "Network Lab");
    canvas_set_font(canvas, FontSecondary);
    if(!online) {
        canvas_draw_str(canvas, 2, 30, "UART link lost");
        canvas_draw_str(canvas, 2, 62, "Back");
        return;
    }
    if(net->tools_visible) {
        draw_network_tools(canvas, net);
        return;
    }
    if(net->profiles.visible) {
        profile_view_draw(canvas, &net->profiles);
        return;
    }
    if(net->mdns.visible) {
        mdns_view_draw(canvas, &net->mdns);
        return;
    }
    if(net->diagnostics == DiagResult) {
        draw_diagnostic(canvas, net);
        return;
    }
    if(net->diagnostics == DiagEndpoint) {
        snprintf(line, sizeof(line), "%.*s", (int)net->password_len, net->password);
        canvas_draw_str(
            canvas,
            2,
            20,
            net->length_error ? "Use IPv4:port" :
            net->password_len ? line :
                                "Enter IPv4:port");
        for(unsigned row = 0; row < 4; ++row) {
            for(unsigned col = 0; col < 3; ++col) {
                const char key[] = {numeric[row][col], 0};
                key_label(
                    canvas, key, 13 + col * 42, 29 + row * 8, net->row == row && net->col == col);
            }
        }
        for(unsigned col = 0; col < 3; ++col) {
            key_label(
                canvas, tcp_controls[col], 3 + col * 42, 62, net->row == 4 && net->col == col);
        }
        return;
    }
    const bool dns = net->diagnostics == DiagName;
    if(net->screen == NetSaved) {
        canvas_draw_str(canvas, 2, 29, "Password saved on SD");
        canvas_draw_str(canvas, 2, 43, "OK: Join  Up: Edit");
        canvas_draw_str(canvas, 2, 62, "Right: Forget  Back");
        return;
    }
    if(net->screen == NetForgetConfirm || net->screen == NetForgetPending ||
       net->screen == NetForgetComplete || net->screen == NetForgetError) {
        const char* message;
        const char* controls;
        switch(net->screen) {
        case NetForgetConfirm:
            message = "Forget this Wi-Fi?";
            controls = "OK: Forget  Back: Cancel";
            break;
        case NetForgetPending:
            message = "Removing from microSD...";
            controls = NULL;
            break;
        case NetForgetComplete:
            message = "Saved Wi-Fi forgotten";
            controls = "OK: Enter password  Back";
            break;
        default:
            message = "Could not forget Wi-Fi";
            controls = "OK: Retry  Back";
            break;
        }
        canvas_draw_str(canvas, 2, 29, message);
        if(net->screen == NetForgetConfirm) {
            const uint8_t count = net->ssid_len < 20 ? net->ssid_len : 20;
            for(uint8_t i = 0; i < count; ++i)
                line[i] = net->ssid[i] >= 32 && net->ssid[i] <= 126 ? (char)net->ssid[i] : '.';
            line[count] = '\0';
            canvas_draw_str(canvas, 2, 43, line);
        }
        if(controls) canvas_draw_str(canvas, 2, 62, controls);
        return;
    }
    if(net->diagnostics == DiagPostConfirm) {
        snprintf(
            line,
            sizeof(line),
            "POST %u.%u.%u.%u:%u",
            net->endpoint[0],
            net->endpoint[1],
            net->endpoint[2],
            net->endpoint[3],
            (unsigned)wblp_u16(net->endpoint + 4));
        canvas_draw_str(canvas, 2, 8, line);
        canvas_draw_str(canvas, 2, 17, "Body: " WBLP_HTTP_POST_BODY);
        for(size_t i = 0; i < net->password_len; i += 16) {
            const size_t remaining = net->password_len - i;
            snprintf(
                line,
                sizeof(line),
                "%.*s",
                (int)(remaining < 16 ? remaining : 16),
                net->password + i);
            canvas_draw_str(canvas, 2, 26 + (i / 16) * 9, line);
        }
        canvas_draw_str(canvas, 2, 62, "Own host? Right: Send");
        return;
    }
    const bool path = net->diagnostics == DiagPath;
    if(dns || path || (net->screen == NetEdit && net->auth != WBLP_WIFI_AUTH_OPEN)) {
        if(net->length_error) {
            canvas_draw_str(
                canvas,
                2,
                19,
                path ? "Invalid path" :
                dns  ? "Enter a valid hostname" :
                       "Use at least 8 characters");
        } else if(dns || path) {
            const unsigned first = net->password_len > 17 ? net->password_len - 17 : 0;
            snprintf(
                line,
                sizeof(line),
                "%s: %.*s",
                path ? "Path" : "DNS",
                (int)(net->password_len - first),
                net->password + first);
            canvas_draw_str(canvas, 2, 19, line);
        } else {
            snprintf(line, sizeof(line), "Password (%u)", (unsigned)net->password_len);
            canvas_draw_str(canvas, 2, 19, line);
        }
        for(unsigned row = 0; row < 4; ++row) {
            for(unsigned column = 0; column < 10; ++column) {
                const char ch = keyboard[net->page][row][column];
                const char label[] = {ch, 0};
                key_label(
                    canvas,
                    ch == ' ' ? "SP" : label,
                    3 + column * 12,
                    28 + row * 8,
                    row == net->row && column == net->col);
            }
        }
        if(path) {
            const char* const buttons[] = {
                "Page",
                "Del",
                net->path_post    ? "POST" :
                net->path_preview ? "Text" :
                net->path_get     ? "GET" :
                                    "HEAD",
                "Go"};
            for(unsigned col = 0; col < 4; ++col)
                key_label(
                    canvas, buttons[col], 3 + col * 32, 62, net->row == 4 && col == net->col);
        } else {
            for(unsigned col = 0; col < 3; ++col)
                key_label(
                    canvas,
                    dns && col == 2 ? "Query" : controls[col],
                    3 + col * 42,
                    62,
                    net->row == 4 && col == net->col);
        }
        return;
    }
    if(net->screen == NetEdit) {
        canvas_draw_str(canvas, 2, 28, "Open Wi-Fi (no encryption)");
        canvas_draw_str(canvas, 2, 62, "OK: Join   Back: Cancel");
        return;
    }
    switch(net->status[0]) {
    case WBLP_NET_CONNECTED:
        draw_address(canvas, "IP", net->status + WBLP_NET_IP_OFFSET, 21);
        draw_address(canvas, "GW", net->status + WBLP_NET_GATEWAY_OFFSET, 32);
        draw_address(canvas, "DNS", net->status + WBLP_NET_DNS_OFFSET, 43);
        if(net->wifi_notice == 2) canvas_draw_str(canvas, 2, 53, "microSD save failed");
        break;
    case WBLP_NET_CONNECTING:
        canvas_draw_str(canvas, 2, 30, "Joining and waiting for IP");
        break;
    case WBLP_NET_BAD_REQUEST:
        canvas_draw_str(canvas, 2, 30, "Unsupported Wi-Fi settings");
        break;
    case WBLP_NET_RADIO_BUSY:
        canvas_draw_str(canvas, 2, 30, "Radio is busy");
        break;
    case WBLP_NET_LINK_LOST:
        canvas_draw_str(canvas, 2, 30, "Wi-Fi connection lost");
        break;
    default:
        canvas_draw_str(canvas, 2, 30, "Connection failed");
        break;
    }
    const char* footer = net->status[0] == WBLP_NET_CONNECTED ? "OK: Tools  Back: Disc." :
                                                                "Back: Wi-Fi results";
    canvas_draw_str(canvas, 2, 62, footer);
}
