#pragma once

#include "include/app/dwi_view_generate.h"
#include "include/domain/dwi_corpus.h"
#include "include/persistence/dwi_settings.h"

#include <gui/gui.h>
#include <gui/modules/submenu.h>
#include <gui/modules/variable_item_list.h>
#include <gui/modules/widget.h>
#include <gui/scene_manager.h>
#include <gui/view_dispatcher.h>
#include <notification/notification.h>

typedef enum {
    DwiSceneMenu,
    DwiSceneGenerate,
    DwiSceneSettings,
    DwiSceneAbout,
    DwiSceneError,
    DwiSceneCount
} DwiScene;

typedef enum {
    DwiViewIdMenu,
    DwiViewIdGenerate,
    DwiViewIdSettings,
    DwiViewIdMessage
} DwiViewId;

typedef enum {
    DwiEventMenuGenerate,
    DwiEventMenuSettings,
    DwiEventMenuAbout,
    DwiEventTick,
    DwiEventOk,
    DwiEventAgain,
    DwiEventOpenSettings
} DwiEvent;

typedef enum {
    DwiErrorNoCorpus,
    DwiErrorCorpus,
    DwiErrorRadio
} DwiErrorKind;

typedef struct DwiSession DwiSession;

typedef struct {
    Gui* gui;
    ViewDispatcher* view_dispatcher;
    SceneManager* scene_manager;
    NotificationApp* notification;
    Submenu* submenu;
    VariableItemList* settings_list;
    Widget* message;
    DwiViewGenerate* generate;
    DwiSettings settings;
    DwiErrorKind error;
    DwiCorpusResult corpus_result;
    DwiSession* session;
} DwiApp;
