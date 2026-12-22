#pragma once
#include "menu.h"
#include "traffic.h"
void fw_traffic_view(const FwTraffic*, const char* filename, uint32_t now, FwMenuView*);

FwMenuOperation fw_traffic_menu_operation(const FwTraffic*);
