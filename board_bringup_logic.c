#include "board_bringup_logic.h"

#include "board_identity.h"
#include "board_power_lifecycle.h"

#define BRINGUP_POLL_MS 25U

void seader_board_power_decode(
    uint8_t reg0b,
    uint8_t reg11,
    bool requested,
    SeaderBoardPowerSample* sample) {
    const uint8_t vbus_stat = reg0b >> 5U;
    const uint8_t vbus_raw = reg11 & 0x7FU;
    sample->valid = true;
    sample->boosting = vbus_stat == 7U;
    sample->external = vbus_stat != 0U && vbus_stat != 7U;
    sample->requested = requested;
    sample->vbus_mv = vbus_raw ? (uint16_t)(2600U + 100U * vbus_raw) : 0U;
}

bool seader_board_bringup_can_cycle_rail(const SeaderBoardBringupResult* result, bool external) {
    // Decided on the cable as it is now: a launch on USB that has since been unplugged is
    // running from the boost, whatever the last run recorded.
    return result->owns_5v && result->rail != SeaderBoardRailBoard && !external;
}

static void bringup_note(
    const SeaderBoardBringupOps* ops,
    SeaderBoardBringupStep step,
    uint16_t detail,
    const SeaderBoardPowerSample* sample) {
    if(ops->note) ops->note(ops->context, step, detail, sample);
}

static SeaderBoardClass bringup_straps(const SeaderBoardBringupOps* ops, uint8_t* bits) {
    const bool pa4 = ops->read_strap(ops->context, SeaderBoardPinPa4);
    const bool pc1 = ops->read_strap(ops->context, SeaderBoardPinPc1);
    const bool pc0 = ops->read_strap(ops->context, SeaderBoardPinPc0);
    *bits = (uint8_t)(pa4 | (pc1 << 1U) | (pc0 << 2U));
    return seader_board_classify(pa4, pc1, pc0);
}

bool seader_board_bringup_run(
    const SeaderBoardBringupOps* ops,
    bool recover,
    SeaderBoardBringupResult* result) {
    SeaderBoardPowerSample sample = {0};
    uint16_t elapsed = 0U;

    // Floating lines cannot feed a bridge whose supply is off, and leave its straps readable.
    ops->set_sam_lines(ops->context, false);
    ops->read_power(ops->context, &sample);
    result->rail_cycled = false;
    result->status = SeaderBoardStatusUnknown;

    // The bridge resets only when its own supply falls to about 0.1 V, so a rail the app
    // holds up is taken away for long enough to get there. A rail fed by a cable, by the
    // board or by another app's request cannot be taken away from here.
    if(recover && seader_board_bringup_can_cycle_rail(result, sample.valid && sample.external)) {
        ops->set_enable(
            ops->context,
            result->enable_low_allowed ? SeaderBoardEnableLow : SeaderBoardEnableRelease);
        ops->request_5v(ops->context, false);
        result->owns_5v = false;
        do {
            ops->delay_ms(ops->context, 2U * BRINGUP_POLL_MS);
            elapsed += 2U * BRINGUP_POLL_MS;
            ops->read_power(ops->context, &sample);
        } while(elapsed < SeaderBoardBringupOffFloorMs ||
                (elapsed < SeaderBoardBringupOffCeilingMs && sample.valid && sample.vbus_mv));
        result->rail_cycled = true;
        bringup_note(ops, SeaderBoardBringupStepRailDropped, elapsed, &sample);
    }

    // Straps before any 5 V is asked for. A UHF carrier pulls PA4 to the Flipper's 3.3 V and
    // a board with its own supply already idles its UART high; a board fed from the 5 V pin
    // shows nothing yet, so "nothing" never ends the run here.
    uint8_t strap_bits = 0U;
    const SeaderBoardClass cold_class = bringup_straps(ops, &strap_bits);
    const bool enable_high = ops->read_strap(ops->context, SeaderBoardPinPc3);
    const bool rail_live = sample.valid && (sample.external || sample.boosting);
    // 3.3 V is always there, so a low PC3 is never strapped to it. A high PC3 is the strap,
    // unless the rail is up and an earlier look with the rail down already cleared it: a
    // running module pulls its own enable pin up.
    if(!enable_high) {
        result->enable_low_allowed = true;
    } else if(!rail_live) {
        result->enable_low_allowed = false;
    }
    bringup_note(
        ops,
        SeaderBoardBringupStepColdStraps,
        (uint16_t)(strap_bits | (enable_high << 3U)),
        &sample);

    const bool self_powered = cold_class == SeaderBoardClassSamOnly && sample.valid && !rail_live;
    if(self_powered) {
        result->rail = SeaderBoardRailBoard;
        ops->set_enable(ops->context, SeaderBoardEnableRelease);
        ops->delay_ms(ops->context, SeaderBoardBringupWarmSettleMs);
    } else {
        // The module stays disabled through SAM detection wherever PC3 can do that.
        ops->set_enable(
            ops->context,
            result->enable_low_allowed ? SeaderBoardEnableLow : SeaderBoardEnableRelease);
        // The request is made even with a cable in: the power service turns the boost on
        // when the cable is pulled.
        if(!sample.requested) result->owns_5v = true;
        ops->request_5v(ops->context, true);
        if(rail_live) {
            ops->delay_ms(ops->context, SeaderBoardBringupWarmSettleMs);
        } else {
            bool seen = false;
            uint16_t limit = SeaderBoardBringupColdSettleMs;
            elapsed = 0U;
            do {
                ops->delay_ms(ops->context, BRINGUP_POLL_MS);
                elapsed += BRINGUP_POLL_MS;
                ops->read_power(ops->context, &sample);
                if(!seen && sample.valid && (sample.boosting || sample.external)) {
                    seen = true;
                    bringup_note(ops, SeaderBoardBringupStepRailUp, elapsed, &sample);
                    // The charger's status is the only sight of the rail: its voltage
                    // reading stays at zero while it boosts.
                    if(elapsed + SeaderBoardBringupBoostSettleMs < limit)
                        limit = elapsed + SeaderBoardBringupBoostSettleMs;
                }
                // The power service takes its request back on a boost fault.
            } while(sample.requested && elapsed < limit);
            bringup_note(ops, SeaderBoardBringupStepRailWaited, elapsed, &sample);
            if(!sample.requested) {
                ops->set_enable(ops->context, SeaderBoardEnableRelease);
                result->owns_5v = false;
                result->rail = SeaderBoardRailUnknown;
                result->status = SeaderBoardStatusFaultPreEnable;
                return false;
            }
            // A charger that answers and reports no 5 V is believed for the status text
            // only: the SAM bridge is still asked, and its reply is the proof either way.
            if(sample.valid && !sample.boosting && !sample.external)
                result->status = SeaderBoardStatusRailDown;
        }
        result->rail = sample.valid && sample.external ? SeaderBoardRailUsb : SeaderBoardRailBoost;
    }

    const SeaderBoardClass warm_class = bringup_straps(ops, &strap_bits);
    bringup_note(ops, SeaderBoardBringupStepWarmStraps, strap_bits, &sample);
    result->board_class =
        (uint8_t)(cold_class == SeaderBoardClassUhfCarrier || warm_class == SeaderBoardClassNone ?
                      cold_class :
                      warm_class);
    ops->set_sam_lines(ops->context, true);
    if(result->status == SeaderBoardStatusUnknown)
        result->status = SeaderBoardStatusPowerReadyPendingValidation;
    return true;
}
