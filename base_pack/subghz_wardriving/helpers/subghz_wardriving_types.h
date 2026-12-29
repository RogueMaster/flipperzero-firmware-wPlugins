#pragma once

#include <furi.h>
#include <furi_hal.h>

/** SubGhzNotification state */
typedef enum {
    SubGhzNotificationStateIDLE,
    SubGhzNotificationStateTx,
    SubGhzNotificationStateRx,
    SubGhzNotificationStateRxDone,
} SubGhzNotificationState;

/** SubGhzTxRx state */
typedef enum {
    SubGhzTxRxStateIDLE,
    SubGhzTxRxStateRx,
    SubGhzTxRxStateTx,
    SubGhzTxRxStateSleep,
} SubGhzTxRxState;

/** SubGhzHopperState state */
typedef enum {
    SubGhzHopperStateOFF,
    SubGhzHopperStateRunning,
    SubGhzHopperStateRSSITimeOut,
} SubGhzHopperState;

/** SubGhzSpeakerState state */
typedef enum {
    SubGhzSpeakerStateDisable,
    SubGhzSpeakerStateShutdown,
    SubGhzSpeakerStateEnable,
} SubGhzSpeakerState;

/** SubGhzRadioDeviceType */
typedef enum {
    SubGhzRadioDeviceTypeInternal,
    SubGhzRadioDeviceTypeExternalCC1101,
} SubGhzRadioDeviceType;

/** SubGhzRxKeyState state */
typedef enum {
    SubGhzRxKeyStateIDLE, // the next Read starts anew
    SubGhzRxKeyStateStart,
    SubGhzRxKeyStateTX, // the repeater sends
} SubGhzRxKeyState;

#define SUBGHZ_TX_POWER_COUNT 9 // 0 reads "Preset", but sets full power

typedef enum {
    SubGhzViewIdReceiver,
    SubGhzViewIdPanel,
    SubGhzViewIdPopup,
    SubGhzViewIdTextInput,
    SubGhzViewIdVariableItemList,
} SubGhzViewId;

/** SubGhz Repeater */
typedef enum {
    SubGhzRepeaterStateOff,
    SubGhzRepeaterStateOn,
    SubGhzRepeaterStateOnLong,
    SubGhzRepeaterStateOnShort,
    SubGhzRepeaterStateCount,
} SubGhzRepeaterState;
