#include "keymap.h"

#include <stdlib.h>
#include <string.h>

struct Keymap {
    const Layout* layout;

    OptionChoice* option_choice;

    Mode mode;
    Overlay overlay;
    Button voice_button;
    Link link;
    bool legend;

    bool pressed[ButtonMAX];

    KeymapWait wait;
    const LayoutCell* action_cell;
};

/* The firmware's fast advertising lasts 60 s (gap.c:430-435), and stopping sooner than the 30 s
 * Bluetooth gives pairing, plus the walk to the computer's settings, cuts the link just paired. */
static const uint32_t keymap_link_wait_ms = 60000;

static const LayoutCell keymap_no_cell = {.action = ActionNone};

static const Button keymap_no_voice_button = ButtonMAX;

static const Button keymap_notice_button = ButtonOk;

static const Link keymap_other_links[LinkMAX] = {
    [LinkBluetooth] = LinkUsb,
    [LinkUsb] = LinkBluetooth,
};

static uint32_t keymap_mode_wait_ms(Mode mode) {
    switch(mode) {
    case ModeNoLink:
    case ModeVoiceCut:
        return keymap_link_wait_ms;
    case ModeMain:
    case ModeVoice:
    case ModeStopped:
        break;
    }

    return 0;
}

static KeymapWait keymap_wait_entering(const Keymap* keymap, Mode mode, Link link) {
    bool waited = keymap_mode_wait_ms(keymap->mode) > 0;
    bool waits = keymap_mode_wait_ms(mode) > 0;

    if(waits && (!waited || link != keymap->link)) {
        return KeymapWaitStart;
    }

    if(waited && !waits) {
        return KeymapWaitStop;
    }

    return KeymapWaitKeep;
}

static void keymap_forget_presses(Keymap* keymap) {
    memset(keymap->pressed, 0, sizeof(keymap->pressed));
}

static void keymap_set_screen(Keymap* keymap, Mode mode, Link link) {
    if(mode != keymap->mode || link != keymap->link) {
        keymap->wait = keymap_wait_entering(keymap, mode, link);
        keymap->mode = mode;
        keymap->link = link;
        keymap_forget_presses(keymap);
    }
}

static void keymap_set_mode(Keymap* keymap, Mode mode) {
    keymap_set_screen(keymap, mode, keymap->link);
}

static void keymap_set_overlay(Keymap* keymap, Overlay overlay) {
    if(overlay != keymap->overlay) {
        keymap->overlay = overlay;
        keymap_forget_presses(keymap);
    }
}

static const LayoutCell*
    keymap_layout_cell(const Keymap* keymap, Button button, KeymapEvent event) {
    if(event == KeymapEventTap) {
        return &keymap->layout->cells[button][LayoutGestureTap];
    }

    if(event == KeymapEventHold) {
        return &keymap->layout->cells[button][LayoutGestureHold];
    }

    return &keymap_no_cell;
}

static void keymap_forget_answer(Keymap* keymap) {
    keymap->wait = KeymapWaitKeep;
    keymap->action_cell = &keymap_no_cell;
}

static Action keymap_tap_options(Keymap* keymap, Button button) {
    if(button == ButtonBack) {
        keymap_set_overlay(keymap, OverlayNone);

        return ActionNone;
    }

    return option_choice_tap(keymap->option_choice, button);
}

static bool keymap_exits(Button button, KeymapEvent event) {
    return button == ButtonBack && event == KeymapEventHold;
}

static Action keymap_exit_action(Button button, KeymapEvent event) {
    return keymap_exits(button, event) ? ActionExit : ActionNone;
}

static bool keymap_ends_notice(Button button, KeymapEvent event) {
    return button == keymap_notice_button && event == KeymapEventTap;
}

static Action keymap_handle_overlay(Keymap* keymap, Button button, KeymapEvent event) {
    switch(keymap->overlay) {
    case OverlayNone:
        break;
    case OverlayOptions:
        if(event == KeymapEventTap) {
            return keymap_tap_options(keymap, button);
        }

        break;
    case OverlayNotice:
        if(keymap_ends_notice(button, event)) {
            keymap_set_overlay(keymap, OverlayNone);
        }

        break;
    }

    return keymap_exit_action(button, event);
}

static Action keymap_handle_main(Keymap* keymap, Button button, KeymapEvent event) {
    if(event == KeymapEventPress) {
        keymap->legend = false;
    }

    if(button == ButtonBack) {
        if(event == KeymapEventTap) {
            keymap_set_overlay(keymap, OverlayOptions);
        }

        return keymap_exit_action(button, event);
    }

    const LayoutCell* cell = keymap_layout_cell(keymap, button, event);

    if(cell->action == ActionVoiceStart) {
        keymap->voice_button = button;
        keymap_set_mode(keymap, ModeVoice);
    }

    keymap->action_cell = cell;

    return cell->action;
}

static Action keymap_handle_mode(Keymap* keymap, Button button, KeymapEvent event) {
    bool voice_button_released = button == keymap->voice_button && event == KeymapEventRelease;

    switch(keymap->mode) {
    case ModeMain:
        return keymap_handle_main(keymap, button, event);
    case ModeVoice:
        if(!voice_button_released) {
            return ActionNone;
        }

        keymap_set_mode(keymap, ModeMain);

        return ActionVoiceStop;
    case ModeVoiceCut:
        if(voice_button_released) {
            keymap_set_mode(keymap, ModeNoLink);
        }

        break;
    case ModeNoLink:
        if(button == ButtonRight && event == KeymapEventHold) {
            keymap_set_screen(keymap, ModeNoLink, keymap_other_link(keymap));
        }

        break;
    case ModeStopped:
        if(event != KeymapEventPress) {
            break;
        }

        if(button == ButtonBack) {
            return ActionExit;
        }

        keymap_set_mode(keymap, ModeNoLink);

        return ActionStartOver;
    }

    return keymap_exit_action(button, event);
}

Keymap* keymap_alloc(const Layout* layout, bool notice, OptionChoice* option_choice) {
    Keymap* keymap = malloc(sizeof(Keymap));
    keymap->layout = layout;
    keymap->option_choice = option_choice;
    keymap->mode = ModeNoLink;
    keymap->overlay = notice ? OverlayNotice : OverlayNone;
    keymap->voice_button = keymap_no_voice_button;
    keymap->link = LinkBluetooth;
    keymap->legend = true;
    keymap_forget_presses(keymap);
    keymap->wait = KeymapWaitStart;
    keymap->action_cell = &keymap_no_cell;

    return keymap;
}

void keymap_free(Keymap* keymap) {
    free(keymap);
}

Action keymap_handle(Keymap* keymap, Button button, KeymapEvent event) {
    keymap_forget_answer(keymap);

    bool gesture = event == KeymapEventTap || event == KeymapEventHold;

    if(event == KeymapEventPress) {
        keymap->pressed[button] = true;
    } else if(event == KeymapEventRelease) {
        keymap->pressed[button] = false;
    }

    /* The long press fires 300 ms after the press and the tap comes with the release, so a gesture
     * begun on another screen would act here on a press meant for that one: starting over, then
     * Enter or voice on the main screen. Back's hold only exits, which every screen but voice
     * allows. */
    if(gesture && !keymap->pressed[button] && !keymap_exits(button, event)) {
        return ActionNone;
    }

    if(keymap->overlay != OverlayNone) {
        return keymap_handle_overlay(keymap, button, event);
    }

    return keymap_handle_mode(keymap, button, event);
}

/* ModeStopped stays: stopping waits for the radio to go idle (furi_hal_bt.c:261-267), and stopping
 * reports a link down itself (bt.c:312), so a report read there is stale. */
Action keymap_set_connected(Keymap* keymap, bool connected) {
    keymap_forget_answer(keymap);

    switch(keymap->mode) {
    case ModeMain:
        if(!connected) {
            keymap_set_mode(keymap, ModeNoLink);
        }

        break;
    case ModeVoice:
        if(!connected) {
            keymap_set_mode(keymap, ModeVoiceCut);

            return ActionVoiceStop;
        }

        break;
    case ModeNoLink:
    case ModeVoiceCut:
        if(connected) {
            keymap_set_mode(keymap, ModeMain);
        }

        break;
    case ModeStopped:
        break;
    }

    return ActionNone;
}

Action keymap_time_out(Keymap* keymap) {
    keymap_forget_answer(keymap);

    if(keymap_wait_ms(keymap) == 0) {
        return ActionNone;
    }

    keymap_set_overlay(keymap, OverlayNone);
    keymap_set_mode(keymap, ModeStopped);

    return ActionGiveUp;
}

void keymap_set_layout(Keymap* keymap, const Layout* layout) {
    keymap->layout = layout;
    keymap->action_cell = &keymap_no_cell;
    keymap_forget_presses(keymap);
}

const LayoutCell* keymap_action_cell(const Keymap* keymap) {
    return keymap->action_cell;
}

KeymapWait keymap_wait(const Keymap* keymap) {
    return keymap->wait;
}

uint32_t keymap_wait_ms(const Keymap* keymap) {
    return keymap_mode_wait_ms(keymap->mode);
}

const Layout* keymap_layout(const Keymap* keymap) {
    return keymap->layout;
}

Mode keymap_mode(const Keymap* keymap) {
    return keymap->mode;
}

Overlay keymap_overlay(const Keymap* keymap) {
    return keymap->overlay;
}

Button keymap_voice_button(const Keymap* keymap) {
    return keymap->voice_button;
}

Link keymap_link(const Keymap* keymap) {
    return keymap->link;
}

Link keymap_other_link(const Keymap* keymap) {
    return keymap_other_links[keymap->link];
}

bool keymap_legend(const Keymap* keymap) {
    return keymap->legend;
}
