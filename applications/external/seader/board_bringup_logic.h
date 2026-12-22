#pragma once

#include <stdbool.h>
#include <stdint.h>

/* Board bring-up decisions, with no hardware in them: the caller supplies the pins, the
   charger and the clock through SeaderBoardBringupOps. docs/engineering/BOARD_BRINGUP.md
   walks through each board and the reason for every wait. */

typedef enum {
    SeaderBoardPinPa4,
    SeaderBoardPinPc1,
    SeaderBoardPinPc0,
    SeaderBoardPinPc3,
} SeaderBoardPin;

/* PC3, which on a UHF carrier reaches the module's enable pin and nothing else. */
typedef enum {
    SeaderBoardEnableRelease,
    SeaderBoardEnableLow,
    SeaderBoardEnableHigh,
} SeaderBoardEnable;

typedef enum {
    SeaderBoardRailUnknown = 0,
    SeaderBoardRailBoard, /* the board makes its own supply from 3.3 V: no 5 V is asked for */
    SeaderBoardRailUsb, /* the 5 V pin is fed by the USB cable */
    SeaderBoardRailBoost, /* the 5 V pin is fed by the Flipper's boost converter */
} SeaderBoardRail;

typedef struct {
    bool valid; /* the charger answered */
    bool external; /* a cable is feeding the 5 V pin */
    bool boosting; /* the charger reports that it is making 5 V from the battery */
    bool requested; /* the power service holds a 5 V request (ours or another app's) */
    uint16_t vbus_mv; /* charger ADC, up to a second old; 0 below its 2.6 V floor */
} SeaderBoardPowerSample;

typedef enum {
    SeaderBoardBringupStepRailDropped,
    SeaderBoardBringupStepColdStraps,
    SeaderBoardBringupStepRailUp,
    SeaderBoardBringupStepRailWaited,
    SeaderBoardBringupStepWarmStraps,
} SeaderBoardBringupStep;

typedef struct {
    void* context;
    /* Reads a pin through a pull-down and leaves it floating. */
    bool (*read_strap)(void* context, SeaderBoardPin pin);
    void (*set_enable)(void* context, SeaderBoardEnable level);
    /* Connects or floats the two SAM bridge UART lines. */
    void (*set_sam_lines)(void* context, bool attached);
    void (*request_5v)(void* context, bool on);
    void (*read_power)(void* context, SeaderBoardPowerSample* sample);
    void (*delay_ms)(void* context, uint32_t ms);
    /* Optional diagnostics sink: `detail` is strap bits (PA4, PC1, PC0, PC3 from bit 0) for
       the strap steps and elapsed milliseconds for the rail steps. */
    void (*note)(
        void* context,
        SeaderBoardBringupStep step,
        uint16_t detail,
        const SeaderBoardPowerSample* sample);
} SeaderBoardBringupOps;

/* Kept by the app between runs: the next run reads what the last one learned. */
typedef struct {
    uint8_t board_class; /* SeaderBoardClass */
    uint8_t rail; /* SeaderBoardRail */
    uint8_t status; /* SeaderBoardStatus */
    bool owns_5v; /* the app made the 5 V request and takes it back on exit */
    bool enable_low_allowed; /* PC3 is not strapped to 3.3 V: it may be driven low */
    bool rail_cycled; /* this run really took the rail away first */
} SeaderBoardBringupResult;

enum {
    /* after the charger reports its boost running: bridge and card detection start */
    SeaderBoardBringupBoostSettleMs = 250U,
    /* with no word from the charger */
    SeaderBoardBringupColdSettleMs = 1000U,
    SeaderBoardBringupWarmSettleMs = 50U,
    SeaderBoardBringupOffFloorMs = 1500U,
    SeaderBoardBringupOffCeilingMs = 3000U,
};

/* Charger registers 0x0B and 0x11, read raw: the firmware's own helper reports 0 V while
   boosting. */
void seader_board_power_decode(
    uint8_t reg0b,
    uint8_t reg11,
    bool requested,
    SeaderBoardPowerSample* sample);

/* Powers and classifies the board. With `recover` the rail is taken away first when the app
   is the one holding it up. Returns whether the SAM bridge is worth asking: false only when
   the Flipper could not provide 5 V at all. */
bool seader_board_bringup_run(
    const SeaderBoardBringupOps* ops,
    bool recover,
    SeaderBoardBringupResult* result);

/* Whether a recovery can take the rail away, or can only restart the cards. */
bool seader_board_bringup_can_cycle_rail(const SeaderBoardBringupResult* result, bool external);
