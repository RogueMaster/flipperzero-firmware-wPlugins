#pragma once

#include <furi.h>
#include <infrared.h>

typedef enum {
    ScreenMain,
    ScreenNav,
    ScreenMenu,
    ScreenAbout,
    ScreenLearn,
} SweetIrScreen;

typedef enum {
    MainBtnPower = 0,
    MainBtnMute,
    MainBtnChNext,
    MainBtnVolUp,
    MainBtnChPrev,
    MainBtnVolDn,
    MainBtnMenu,
    MainBtnNav,
    MainBtnCount,
} MainButton;

typedef enum {
    NavBtnUp = 0,
    NavBtnLeft,
    NavBtnOk,
    NavBtnRight,
    NavBtnDown,
    NavBtnMenu,
    NavBtnBack,
    NavBtnSource,
    NavBtnCount,
} NavButton;

typedef enum {
    MenuBtnNew = 0,
    MenuBtnLoad,
    MenuBtnEdit,
    MenuBtnAbout,
    MenuBtnExit,
    MenuBtnCount,
} MenuButton;

typedef enum {
    MenuActionNone = 0,
    MenuActionNew,
    MenuActionLoad,
    MenuActionExit,
} MenuAction;

typedef struct {
    FuriMutex* mutex;
    SweetIrScreen screen;
    SweetIrScreen return_screen;
    MainButton main_selected;
    NavButton nav_selected;
    MenuButton menu_selected;
    bool ok_pressed;
    bool edit_mode;

    const char* pending_ir_button;
    bool pending_ir_force_learn;
    MenuAction pending_menu_action;

    const char* learn_button_name;
    bool capture_ready;
    bool capture_is_decoded;
    InfraredMessage capture_message;
    uint32_t* capture_raw_timings;
    size_t capture_raw_cnt;
} SweetIrState;
