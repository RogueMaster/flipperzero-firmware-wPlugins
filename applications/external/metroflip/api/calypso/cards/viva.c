#include "../calypso_structure.h"

/* Lisbon, from Metrodroid (GPLv3+), Copyright 2018 Google */

// clang-format off

const CalypsoNode viva_contract_structure[] = {
    CONTAINER(Root, 9),
        FINAL(ContractProvider, 7),
        FINAL(ContractTariff, 16),
        FINAL(Unknown, 2),
        FINAL(ContractValidityStartDate, 14),
        FINAL(ContractValiditySaleAgent, 5),
        FINAL(Unknown, 19),
        FINAL(ContractPeriodUnits, 16),
        FINAL(ContractValidityEndDate, 14),
        FINAL(ContractValidityDuration, 7),
};

const CalypsoNode viva_event_structure[] = {
    CONTAINER(Root, 12),
        FINAL(EventTime, 30), // seconds
        FINAL(Unknown, 3),
        FINAL(EventFirstTime, 30), // seconds
        FINAL(Unknown, 38),
        FINAL(EventType, 3),
        FINAL(EventServiceProvider, 5),
        FINAL(EventVehicleId, 16),
        FINAL(Unknown, 4),
        FINAL(EventDevice, 16),
        FINAL(EventRouteNumber, 16),
        FINAL(EventLocationId, 8),
        FINAL(Unknown, 63),
};

// clang-format on
