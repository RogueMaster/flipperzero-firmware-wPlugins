#include "profile_view.h"
#include <stdio.h>

static const char* protocol(uint8_t kind) {
    if(kind == WBLP_DIAG_HTTPS) return "HTTPS";
    if(kind == WBLP_DIAG_HTTP) return "HTTP";
    return "TCP";
}

static const char* status(uint8_t code) {
    switch(code) {
    case WBLP_DIAG_OK:
        return "OK";
    case WBLP_DIAG_TIMEOUT:
        return "Timeout";
    case WBLP_DIAG_REFUSED:
        return "Refused";
    case WBLP_DIAG_UNREACHABLE:
        return "Unreachable";
    case WBLP_DIAG_CERTIFICATE:
        return "Certificate error";
    case WBLP_DIAG_CLOCK:
        return "Clock error";
    default:
        return "Check failed";
    }
}

void profile_view_draw(Canvas* canvas, const ProfileView* view) {
    canvas_clear(canvas);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 2, 10, "Server Profiles");
    canvas_set_font(canvas, FontSecondary);
    if(view->pending == ProfileLoad) {
        canvas_draw_str(canvas, 2, 29, "Reading microSD...");
    } else if(view->store.count) {
        char line[40];
        const ServerProfile* profile = &view->store.entries[view->index];
        snprintf(
            line,
            sizeof(line),
            "%u/%u  %s port %u",
            view->index + 1u,
            (unsigned)view->store.count,
            protocol(profile->kind),
            (unsigned)wblp_u16(profile->endpoint + 4));
        canvas_draw_str(canvas, 2, 22, line);
        if(profile->host_length) {
            const int length = profile->host_length > 21 ? 20 : profile->host_length;
            snprintf(
                line,
                sizeof(line),
                "%.*s%s",
                length,
                (const char*)profile->host,
                profile->host_length > 21 ? "~" : "");
        } else {
            const uint8_t* a = profile->endpoint;
            snprintf(line, sizeof(line), "%u.%u.%u.%u", a[0], a[1], a[2], a[3]);
        }
        canvas_draw_str(canvas, 2, 34, line);
        if(profile->http_status) {
            snprintf(
                line, sizeof(line), "Last: %u  %u ms", profile->http_status, profile->elapsed_ms);
        } else if(profile->status == WBLP_DIAG_OK) {
            snprintf(line, sizeof(line), "Last: OK  %u ms", profile->elapsed_ms);
        } else {
            snprintf(line, sizeof(line), "Last: %s", status(profile->status));
        }
        canvas_draw_str(canvas, 2, 46, line);
    } else if(view->message == ProfileDamaged) {
        canvas_draw_str(canvas, 2, 30, "Profiles file damaged");
    } else if(view->message == ProfileIoError) {
        canvas_draw_str(canvas, 2, 30, "microSD unavailable");
    } else {
        canvas_draw_str(canvas, 2, 30, "No saved profiles");
    }
    const char* hint = view->store.count ? "OK: Run   Right: Delete" : "Back";
    if(view->confirm_delete) hint = "OK: Delete   Back: Cancel";
    if(view->message == ProfileIoError && view->store.count) hint = "microSD write failed";
    if(view->message == ProfileRemoved) hint = "Removed   OK: Run";
    canvas_draw_str(canvas, 2, 62, hint);
}
