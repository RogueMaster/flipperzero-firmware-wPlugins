#include "mfc_write_plan.h"

#include "../magic/protocols/gen2/gen2.h"

#include <furi.h>

MfcBlockPlan mfc_write_plan_get_block(
    const MfClassicData* target,
    const MfClassicData* source,
    uint16_t block_num) {
    furi_assert(target);

    if(source && !mf_classic_is_block_read(source, block_num)) return MfcBlockNotInFile;
    if(block_num >= mf_classic_get_total_block_num(target->type)) return MfcBlockNotOnCard;

    switch(gen2_check_block(target, block_num)) {
    case Gen2BlockAccessNoKey:
        return MfcBlockNoKey;
    case Gen2BlockAccessLocked:
        return MfcBlockLocked;
    case Gen2BlockAccessOk:
        break;
    }
    return MfcBlockOk;
}

MfcWritePlan mfc_write_plan_make(const MfClassicData* target, const MfClassicData* source) {
    furi_assert(target);

    const MfClassicType type = source ? source->type : target->type;
    MfcWritePlan plan = {.blocks_total = mf_classic_get_total_block_num(type)};
    int32_t last_sector_no_key = -1;
    for(uint16_t i = 0; i < plan.blocks_total; i++) {
        switch(mfc_write_plan_get_block(target, source, i)) {
        case MfcBlockOk:
            break;
        case MfcBlockNoKey: {
            plan.blocks_no_key++;
            const uint8_t sector = mf_classic_get_sector_by_block(i);
            if(sector != last_sector_no_key) plan.sectors_no_key++;
            last_sector_no_key = sector;
            break;
        }
        case MfcBlockLocked:
            plan.blocks_locked++;
            break;
        case MfcBlockNotInFile:
            plan.blocks_not_in_file++;
            break;
        case MfcBlockNotOnCard:
            plan.blocks_not_on_card++;
            break;
        }
    }
    return plan;
}

uint16_t mfc_write_plan_get_kept(const MfcWritePlan* plan) {
    furi_assert(plan);

    return plan->blocks_no_key + plan->blocks_locked + plan->blocks_not_in_file +
           plan->blocks_not_on_card;
}
