/*
 * volt_logic.c — pure logic for Volt Probe. No Flipper includes.
 * See volt_logic.h for the design notes.
 */
#include "volt_logic.h"

float volt_range_ratio(VoltRange range) {
    switch(range) {
    case VoltRangeDirect:
        return 1.0f;
    case VoltRangeDiv6:
        return 6.0f;
    case VoltRangeDiv11:
        return 11.0f;
    default:
        return 1.0f;
    }
}

float volt_range_full_scale_v(VoltRange range) {
    return (VOLT_ADC_FULL_SCALE_MV / 1000.0f) * volt_range_ratio(range);
}

const char* volt_range_label(VoltRange range) {
    switch(range) {
    case VoltRangeDirect:
        return "x1";
    case VoltRangeDiv6:
        return "x6";
    case VoltRangeDiv11:
        return "x11";
    default:
        return "x1";
    }
}

float volt_scale_mv_to_v(float raw_mv, VoltRange range) {
    if(raw_mv < 0.0f) raw_mv = 0.0f;
    return (raw_mv / 1000.0f) * volt_range_ratio(range);
}

VoltFuseVerdict volt_fuse_verdict(float sense_mv) {
    if(sense_mv >= VOLT_FUSE_GOOD_MV) return VoltFuseGood;
    if(sense_mv <= VOLT_FUSE_BLOWN_MV) return VoltFuseBlown;
    return VoltFuseSuspect;
}

const char* volt_fuse_label(VoltFuseVerdict verdict) {
    switch(verdict) {
    case VoltFuseGood:
        return "GOOD";
    case VoltFuseSuspect:
        return "SUSPECT";
    case VoltFuseBlown:
        return "BLOWN";
    default:
        return "?";
    }
}

void volt_minmax_reset(VoltMinMax* mm) {
    mm->min_v = 0.0f;
    mm->max_v = 0.0f;
    mm->have = false;
}

void volt_minmax_update(VoltMinMax* mm, float volts) {
    if(!mm->have) {
        mm->min_v = volts;
        mm->max_v = volts;
        mm->have = true;
        return;
    }
    if(volts < mm->min_v) mm->min_v = volts;
    if(volts > mm->max_v) mm->max_v = volts;
}
