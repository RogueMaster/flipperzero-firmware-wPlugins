#include "view.h"

#include <f0_claude_remote_icons.h>

#include "view_main.h"
#include "view_no_link.h"
#include "view_notice.h"
#include "view_options.h"
#include "view_status_row.h"
#include "view_stopped.h"
#include "view_voice.h"

typedef struct {
    const Icon* mark;
    const Icon* no_link_mark;
} ViewLink;

static const char* const view_no_link_text = "No link";

static const ViewLink view_links[LinkMAX] = {
    [LinkBluetooth] =
        {
            .mark = &I_bluetooth,
            .no_link_mark = &I_bluetooth_off,
        },
    [LinkUsb] =
        {
            .mark = &I_usb,
            .no_link_mark = &I_usb_off,
        },
};

static void view_draw_main_status_row(Canvas* canvas, const Icon* mark, const ViewState* state) {
    if(state->no_next_layout) {
        view_status_row_draw_wide(canvas, mark, "No next layout");
    } else if(state->sent != NULL) {
        view_status_row_draw(canvas, mark, "Sent:");
    } else {
        view_status_row_draw(canvas, mark, state->layout->name);
    }
}

static const Icon* view_link_mark(Mode mode, Link link) {
    switch(mode) {
    case ModeMain:
    case ModeVoice:
        return view_links[link].mark;
    case ModeNoLink:
    case ModeVoiceCut:
    case ModeStopped:
        break;
    }

    return view_links[link].no_link_mark;
}

static void view_draw_mode(Canvas* canvas, const Icon* mark, const ViewState* state) {
    switch(state->mode) {
    case ModeMain:
        view_draw_main_status_row(canvas, mark, state);
        view_main_draw(canvas, state);
        break;
    case ModeVoice:
        view_voice_draw(canvas, mark, state->layout->name, state->voice_button);
        break;
    case ModeNoLink:
        view_status_row_draw(canvas, mark, view_no_link_text);
        view_no_link_draw(canvas, state->link, view_links[state->other_link].mark);
        break;
    case ModeVoiceCut:
        view_status_row_draw(canvas, mark, view_no_link_text);
        view_no_link_draw_voice_cut(canvas, state->link, state->voice_button);
        break;
    case ModeStopped:
        view_status_row_draw(canvas, mark, view_no_link_text);
        view_stopped_draw(canvas);
        break;
    }
}

void view_draw(Canvas* canvas, const ViewState* state) {
    const Icon* mark = view_link_mark(state->mode, state->link);

    switch(state->overlay) {
    case OverlayNone:
        view_draw_mode(canvas, mark, state);
        break;
    case OverlayOptions:
        view_status_row_draw(canvas, mark, "Options");
        view_options_draw(canvas, state);
        break;
    case OverlayNotice:
        view_status_row_draw(canvas, mark, state->layout->name);
        view_notice_draw(canvas, state->notice);
        break;
    }
}
