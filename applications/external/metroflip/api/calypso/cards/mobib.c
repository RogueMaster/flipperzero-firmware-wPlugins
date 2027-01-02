#include "../calypso_structure.h"

/* Belgium, from Metrodroid (GPLv3+), Copyright 2018 Google. Each record starts with its version */

// clang-format off

const CalypsoNode mobib_contract_structure_3[] = { // up to version 3
    CONTAINER(Root, 6),
        FINAL(ContractVersion, 6),
        FINAL(Unknown, 21),
        FINAL(ContractTariff, 14),
        FINAL(ContractValiditySaleDate, 14),
        FINAL(Unknown, 48),
        FINAL(ContractPriceAmount, 16),
};

const CalypsoNode mobib_contract_structure_4[] = {
    CONTAINER(Root, 7),
        FINAL(ContractVersion, 6),
        FINAL(Unknown, 19),
        FINAL(ContractTariff, 14),
        FINAL(Unknown, 50),
        FINAL(ContractPriceAmount, 16),
        FINAL(Unknown, 6),
        BITMAP(ContractData, 5),
            FINAL(Unknown, 5),
            FINAL(Unknown, 5),
            FINAL(ContractValiditySaleDate, 14),
            FINAL(ContractValidityDuration, 10), // the first two bits are its unit
            FINAL(Unknown, 8),
};

const CalypsoNode mobib_event_structure_2[] = { // up to version 2
    CONTAINER(Root, 16),
        FINAL(EventVersion, 6),
        FINAL(EventDateStamp, 14),
        FINAL(EventTimeStamp, 11),
        FINAL(Unknown, 21),
        FINAL(EventPassengers, 5),
        FINAL(Unknown, 14),
        FINAL(EventLocationIdBus, 12),
        FINAL(EventRouteNumber, 16),
        FINAL(EventServiceProvider, 5),
        FINAL(EventLocationId, 17),
        FINAL(Unknown, 17),
        FINAL(EventSerialNumber, 24),
        FINAL(Unknown, 24),
        FINAL(EventDataDateFirstStamp, 14),
        FINAL(EventDataTimeFirstStamp, 11),
        FINAL(Unknown, 21),
};

const CalypsoNode mobib_event_structure_3[] = {
    CONTAINER(Root, 6),
        FINAL(EventVersion, 6),
        FINAL(EventDateStamp, 14),
        FINAL(EventTimeStamp, 11),
        FINAL(Unknown, 31),
        BITMAP(EventBitmap, 5),
            CONTAINER(Unknown, 2),
                FINAL(Unknown, 4),
                FINAL(EventLocationIdBus, 12),
            FINAL(EventRouteNumber, 16),
            FINAL(Unknown, 16),
            FINAL(Unknown, 16),
            CONTAINER(Unknown, 3),
                FINAL(EventServiceProvider, 5),
                FINAL(EventLocationId, 17),
                FINAL(Unknown, 10),
        BITMAP(EventData, 6),
            FINAL(EventSerialNumber, 24),
            FINAL(Unknown, 16),
            FINAL(Unknown, 8),
            FINAL(Unknown, 16),
            CONTAINER(Unknown, 2),
                FINAL(EventDataDateFirstStamp, 14),
                FINAL(EventDataTimeFirstStamp, 11),
            FINAL(Unknown, 16),
};

// clang-format on
