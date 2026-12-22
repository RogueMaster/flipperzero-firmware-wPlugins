#pragma once
#include "batch.h"
#include "menu.h"
FwMenuOperation fw_batch_menu_operation(const FwBatch*);
void fw_batch_view(const FwBatch*, const FwMenu*, uint32_t now, FwMenuView*);
