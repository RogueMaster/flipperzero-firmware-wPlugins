#pragma once

#include <furi.h>
#include <gui/gui.h>
#include <gui/scene_manager.h>
#include <gui/view_dispatcher.h>
#include <gui/modules/popup.h>
#include <gui/modules/submenu.h>
#include <gui/modules/widget.h>
#include <notification/notification_messages.h>

#include "card/campus_card.h"
#include "nfc/card_scanner.h"
#include "scenes/uulm_card_zero_scene.h"

#include "uulm_card_zero_icons.h"

#define TAG "UUlmCardZero"

/** Views registered with the ViewDispatcher; scenes pick one on enter. */
typedef enum {
    UUlmCardZeroViewSubmenu,
    UUlmCardZeroViewPopup,
    UUlmCardZeroViewWidget,
} UUlmCardZeroView;

/** Custom events exchanged between views, the scanner and scenes. */
typedef enum {
    UUlmCardZeroCustomEventMenuRead,
    UUlmCardZeroCustomEventMenuAbout,
    UUlmCardZeroCustomEventCardRead,
    UUlmCardZeroCustomEventRetry,
    UUlmCardZeroCustomEventDetails,
} UUlmCardZeroCustomEvent;

typedef struct {
    Gui* gui;
    NotificationApp* notifications;
    ViewDispatcher* view_dispatcher;
    SceneManager* scene_manager;

    Submenu* submenu;
    Popup* popup;
    Widget* widget;

    CardScanner* scanner;
    CampusCard card;
    /** Written by the scanner before it sends UUlmCardZeroCustomEventCardRead. */
    CampusCardReadResult read_result;
} UUlmCardZeroApp;
