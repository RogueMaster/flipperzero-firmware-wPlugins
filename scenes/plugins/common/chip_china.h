#pragma once

#include "chip_card.h"

// Chinese cards, which all follow the same banking standard. A card can have more than one of them
extern const ChipApplication tunion_application; // China T-Union, in most cities
extern const ChipApplication tunion_cash_application; // its other purse
extern const ChipApplication city_union_application; // before it: Shanghai and others
extern const ChipApplication lingnan_application; // Guangdong
extern const ChipApplication lingnan_purse;
extern const ChipApplication macau_start; // some of these cards only have it after this one
extern const ChipApplication macau_application;
extern const ChipApplication shenzhen_application;
extern const ChipApplication suzhou_application;
extern const ChipApplication tianfu_application; // Chengdu
extern const ChipApplication wuhan_application;
extern const ChipApplication beijing_application;
