#pragma once
#include "../backend/fp_backend.h"
#include "../fp_config.h"
#include "fp_dolphin.h"
#include "fp_import_protocol.h"
#include <furi_hal_usb.h>
#include <gui/gui.h>
#include <gui/view_port.h>
#include <input/input.h>

typedef enum {
    FpSceneUnlock = 0,
    FpSceneSetupMaster,
    FpSceneConfirmMaster,
    FpSceneTransferKey,
    FpSceneTransferCheck,
    FpSceneVerifiedCode,
    FpSceneSecurity,
    FpSceneRecoveryShow,
    FpSceneRecoveryConfirm,
    FpSceneCheckShow,
    FpSceneMenu,
    FpSceneLibrary,
    FpSceneDetails,
    FpSceneAdd,
    FpSceneDialog,
    FpSceneReauth,
    FpSceneChangeCurrent,
    FpSceneChangeNew,
    FpSceneChangeConfirm,
    FpSceneBackupMaster,
    FpSceneBackupConfirm,
    FpSceneHid,
    FpSceneUnlockBusy,
    FpSceneUsbEntry,
    FpSceneWelcome,
    FpSceneInputMethod,
    FpSceneAccessOptions,
    FpSceneResetConfirm,
    FpSceneResetDone,
    FpSceneHelp,
} FpScene;

typedef enum {
    FpDialogNone = 0,
    FpDialogHid,
    FpDialogReveal,
    FpDialogDelete,
    FpDialogMode,
} FpDialogKind;

typedef enum {
    FpAuthNone,
    FpAuthStandard,
    FpAuthRecovery,
    FpAuthAllowUsb,
} FpAuthAction;

typedef struct {
    Gui* gui;
    ViewPort* viewport;
    FuriMessageQueue* queue;
    FpBackend* backend;
    FuriMutex* mutex;
    FpStatus status;
    FpDolphin dolphin;
    FuriThread* unlock_thread;
    bool unlock_discard;
    uint8_t unlock_frame;
    bool pad_entry;
    FpScene start_scene;
    FpScene method_target;
    FpScene help_return;
    uint8_t help_page;
    uint8_t method;
    uint8_t access_option;
    bool reset_holding;
    uint32_t reset_started_at;
    FuriHalUsbInterface* usb_previous;
    FpScene usb_return;
    FpImportSession usb_import;
    uint32_t usb_started_at;
    uint32_t usb_hidden_at;
    bool usb_armed;
    bool usb_hidden_drawn;
    bool usb_link_active;
    bool usb_hello;
    bool usb_ready;
    uint8_t keyboard_page;
    FpScene scene;
    FpScene return_scene;
    FpDialogKind dialog;
    uint8_t menu_sel;
    size_t list_sel;
    size_t list_top;
    bool running;
    char revealed[FP_PASSWORD_MAX + 1];
    uint32_t reveal_at;
    uint32_t hid_seconds;
    FpAuthAction auth;
    FpBackupView backup;
    uint8_t entry_cursor;
    char entry[FP_MASTER_MAX + 1];
    char old_master[FP_MASTER_MAX + 1];
    char master[FP_MASTER_MAX + 1];
    char recovery[FP_CODE_LEN + 1];
    char check_code[FP_CODE_LEN + 1];
    bool transfer;
    uint8_t security_sel;
    FpRecordDetails active;
    uint8_t add_field;
    uint8_t add_cursor;
    FpRecordView draft;
    uint32_t last_activity;
} FpApp;
