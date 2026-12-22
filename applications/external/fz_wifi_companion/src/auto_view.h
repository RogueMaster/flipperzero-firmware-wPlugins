#pragma once
#include "automation.h"
#include "menu.h"
void fw_auto_view(const FwAuto*, uint32_t now, FwMenuView*);

FwMenuOperation fw_auto_menu_operation(const FwAuto*);
